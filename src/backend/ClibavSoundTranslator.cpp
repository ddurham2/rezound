/* 
 * Copyright (C) 2026 - David W. Durham
 * 
 * This file is part of ReZound, an audio editing application.
 * 
 * ReZound is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published
 * by the Free Software Foundation; either version 2 of the License,
 * or (at your option) any later version.
 * 
 * ReZound is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 * 
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA
 */

#include "ClibavSoundTranslator.h"

#include <stdio.h>
#include <string.h>
#include <unistd.h>	// for unlink

#include <algorithm>
#include <map>
#include <memory>
#include <stdexcept>
#include <vector>

#include <istring>
#include <CPath.h>

#include "CSound.h"
#include "AStatusComm.h"
#include "AFrontendHooks.h"

extern "C" {
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libavutil/audio_fifo.h>
#include <libavutil/channel_layout.h>
#include <libavutil/dict.h>
#include <libavutil/opt.h>
#include <libavutil/samplefmt.h>
#include <libswresample/swresample.h>
}

#if defined(SAMPLE_TYPE_S16)
	static const AVSampleFormat nativeSampleFormat=AV_SAMPLE_FMT_S16P;
#elif defined(SAMPLE_TYPE_FLOAT)
	static const AVSampleFormat nativeSampleFormat=AV_SAMPLE_FMT_FLTP;
#else
	#error unhandled SAMPLE_TYPE_xxx define
#endif

// name of the general data pool remembering the sample format of the loaded
// file: its bit depth, negative for floating point (e.g. -32)
static const char * const sampleBitsPoolName="libav sample bits";

static const string avError(int e)
{
	char buf[AV_ERROR_MAX_STRING_SIZE]={0};
	av_strerror(e,buf,sizeof(buf));
	return buf;
}

static const string lowercase(string s)
{
	for(size_t t=0;t<s.size();t++)
		s[t]=tolower(s[t]);
	return s;
}

// --- the formats ------------------------------------------------------

namespace {

// how a format stores cues
enum CueMethods
{
	cmNone,
	cmComments,	// CUE= vorbis comments
	cmChapters,	// chapters
	cmChaptersFromZero, // chapters, but the muxer moves the first one to 0, so a placeholder titled " " is put there
	cmWavChunks	// 'cue ' and 'LIST adtl' chunks appended after FFmpeg writes the file
};

// one choice of encoding (an encoder and a sample format) for a saveable format
struct Encoding
{
	string label;
	string encoder;
	int bits;	// bits per sample; negative for floating point; 0 means the encoder decides (lossy codecs)
};

struct SaveFormatDef
{
	string id;
	string name;
	vector<string> extensions;
	string muxer;
	string demuxer;
	vector<Encoding> encodings;	// the first available one is the default (unless the loaded file's bit depth matches another)
	CueMethods cueMethod;
	bool notes;
	bool vorbisComments;		// the container stores tags as vorbis comments
	bool tagsInStream;		// tags go in the stream's metadata, not the file's (Ogg)

	bool isAvailable() const;	// the muxer and at least one encoder are in this FFmpeg
};

static vector<Encoding> pcmEncodings(const char *endian /* "le" or "be" */,bool unsigned8)
{
	const string e=endian;
	vector<Encoding> v;
	v.push_back(Encoding{"16 bit integer","pcm_s16"+e,16});
	v.push_back(Encoding{"24 bit integer","pcm_s24"+e,24});
	v.push_back(Encoding{"32 bit integer","pcm_s32"+e,32});
	v.push_back(Encoding{unsigned8 ? "8 bit unsigned integer" : "8 bit integer",unsigned8 ? "pcm_u8" : "pcm_s8",8});
	v.push_back(Encoding{"32 bit float","pcm_f32"+e,-32});
	v.push_back(Encoding{"64 bit float","pcm_f64"+e,-64});
	v.push_back(Encoding{"u-Law","pcm_mulaw",0});
	v.push_back(Encoding{"A-Law","pcm_alaw",0});
	return v;
}

static const vector<SaveFormatDef> &getSaveFormatDefs()
{
	static vector<SaveFormatDef> defs;
	if(defs.empty())
	{
		//            id      name                      extensions          muxer       demuxer     encodings                cues                 notes  vorbis tagsInStream
		defs.push_back({"wav", "Wave/RIFF",             {"wav"},            "wav",      "wav",       pcmEncodings("le",true), cmWavChunks,         true,  false, false});
		defs.push_back({"aiff","AIFF",                  {"aiff","aif"},     "aiff",     "aiff",      pcmEncodings("be",false),cmNone,              true,  false, false});
		defs.push_back({"au",  "NeXT/Sun",              {"au","snd"},       "au",       "au",        pcmEncodings("be",false),cmNone,              false,  false, false});
		defs.push_back({"flac","FLAC",                  {"flac"},           "flac",     "flac",      {{"16 bit","flac",16},{"24 bit","flac",24}},
		                                                                                                          cmComments,          true,  true,  false});
		defs.push_back({"ogg", "Ogg Vorbis",            {"ogg","oga"},      "ogg",      "ogg",       {{"Vorbis","libvorbis",0}},
		                                                                                                          cmComments,          true,  true,  true});
		defs.push_back({"opus","Ogg Opus",              {"opus"},           "opus",     "ogg",       {{"Opus","libopus",0}},
		                                                                                                          cmComments,          true,  true,  true});
		defs.push_back({"mp3", "MPEG Layer-3",          {"mp3"},            "mp3",      "mp3",       {{"MP3","libmp3lame",0}},
		                                                                                                          cmChapters,          true,  false, false});
		defs.push_back({"m4a", "MPEG-4 Audio",          {"m4a"},            "ipod",     "mov",       {{"AAC (lossy)","aac",0},{"ALAC 16 bit (lossless)","alac",16},{"ALAC 24 bit (lossless)","alac",24}},
		                                                                                                          cmChaptersFromZero,  true,  false, false});
		defs.push_back({"mka", "Matroska Audio",        {"mka"},            "matroska", "matroska",  {{"FLAC 16 bit","flac",16},{"FLAC 24 bit","flac",24},{"Opus","libopus",0},{"Vorbis","libvorbis",0}},
		                                                                                                          cmChapters,          true,  false, false});
		defs.push_back({"wv",  "WavPack",               {"wv"},             "wv",       "wv",        {{"16 bit integer","wavpack",16},{"24 bit integer","wavpack",24},{"32 bit float","wavpack",-32}},
		                                                                                                          cmNone,              true,  false, false});
		defs.push_back({"sf",  "Berkeley/IRCAM/CARL",   {"sf"},             "ircam",    "ircam",     {{"16 bit integer","pcm_s16le",16},{"32 bit integer","pcm_s32le",32},{"32 bit float","pcm_f32le",-32},{"64 bit float","pcm_f64le",-64}},
		                                                                                                          cmNone,              false, false, false});
	}
	return defs;
}

bool SaveFormatDef::isAvailable() const
{
	if(!av_guess_format(muxer.c_str(),nullptr,nullptr))
		return false;
	for(size_t t=0;t<encodings.size();t++)
	{
		if(avcodec_find_encoder_by_name(encodings[t].encoder.c_str()))
			return true;
	}
	return false;
}

// formats that are only loaded (anything FFmpeg recognizes can be loaded; these only add patterns to the file dialogs)
struct LoadFormatDef
{
	string name;
	vector<string> extensions;
	string demuxer;
};

static const vector<LoadFormatDef> &getLoadOnlyFormatDefs()
{
	static const vector<LoadFormatDef> defs={
		{"MPEG Layer-1/2",		{"mp2","mp1","mpa"},	"mp3"},
		{"AAC (ADTS)",			{"aac"},		"aac"},
		{"AC-3",			{"ac3"},		"ac3"},
		{"MPEG-4",			{"mp4","m4b"},		"mov"},
		{"Sony Wave64",			{"w64"},		"w64"},
		{"Core Audio Format",		{"caf"},		"caf"},
		{"Monkey's Audio",		{"ape"},		"ape"},
		{"True Audio",			{"tta"},		"tta"},
		{"Musepack",			{"mpc"},		"mpc"},
		{"Ogg Speex",			{"spx"},		"ogg"},
		{"Windows Media Audio",		{"wma"},		"asf"},
		{"AMR",				{"amr"},		"amr"},
		{"WebM",			{"webm"},		"matroska"},
		{"Video Files (audio only)",	{"mkv","avi","mov","mpg","mpeg","flv"},	"matroska"},
	};
	return defs;
}

static const SaveFormatDef *findSaveFormatDef(const string &extension)
{
	const vector<SaveFormatDef> &defs=getSaveFormatDefs();
	for(size_t t=0;t<defs.size();t++)
	{
		if(find(defs[t].extensions.begin(),defs[t].extensions.end(),extension)!=defs[t].extensions.end())
			return &defs[t];
	}
	return nullptr;
}

static const SoundFormat toSoundFormat(const SaveFormatDef &def)
{
	const bool available=def.isAvailable();
	SoundFormat::CueSupport cueSupport=SoundFormat::csNone;
	switch(def.cueMethod)
	{
	case cmNone: cueSupport=SoundFormat::csNone; break;
	case cmComments: case cmWavChunks: cueSupport=SoundFormat::csExact; break;
	case cmChapters: case cmChaptersFromZero: cueSupport=SoundFormat::csApproximate; break;
	}
	if(def.id=="mka")
		cueSupport=SoundFormat::csExact; // Matroska chapter times are in nanoseconds
	return SoundFormat(def.id,def.name,def.extensions,av_find_input_format(def.demuxer.c_str())!=nullptr,available,cueSupport,def.notes);
}

// RAII holders for the FFmpeg objects
struct FormatInput { AVFormatContext *p=nullptr; ~FormatInput() { avformat_close_input(&p); } };
struct FormatOutput { AVFormatContext *p=nullptr; ~FormatOutput() { if(p) { if(p->pb) avio_closep(&p->pb); avformat_free_context(p); } } };
struct CodecContext { AVCodecContext *p=nullptr; ~CodecContext() { avcodec_free_context(&p); } };
struct Resampler { SwrContext *p=nullptr; ~Resampler() { swr_free(&p); } };
struct Packet { AVPacket *p=av_packet_alloc(); ~Packet() { av_packet_free(&p); } };
struct Frame { AVFrame *p=av_frame_alloc(); ~Frame() { av_frame_free(&p); } };
struct Fifo { AVAudioFifo *p=nullptr; ~Fifo() { if(p) av_audio_fifo_free(p); } };
struct Samples { uint8_t **p=nullptr; ~Samples() { if(p) av_freep(&p[0]); av_freep(&p); } };

struct Accessers
{
	CRezPoolAccesser *a[MAX_CHANNELS]={nullptr};
	~Accessers() { for(unsigned t=0;t<MAX_CHANNELS;t++) delete a[t]; }
};

} // namespace

// --- ClibavSoundTranslator --------------------------------------------

ClibavSoundTranslator::ClibavSoundTranslator()
{
	av_log_set_level(AV_LOG_ERROR);
}

ClibavSoundTranslator::~ClibavSoundTranslator()
{
}

const vector<SoundFormat> ClibavSoundTranslator::getFormats() const
{
	vector<SoundFormat> formats;

	const vector<SaveFormatDef> &saveDefs=getSaveFormatDefs();
	for(size_t t=0;t<saveDefs.size();t++)
	{
		const SoundFormat f=toSoundFormat(saveDefs[t]);
		if(f.canLoad || f.canSave)
			formats.push_back(f);
	}

	const vector<LoadFormatDef> &loadDefs=getLoadOnlyFormatDefs();
	for(size_t t=0;t<loadDefs.size();t++)
	{
		if(av_find_input_format(loadDefs[t].demuxer.c_str()))
			formats.push_back(SoundFormat(loadDefs[t].extensions[0],loadDefs[t].name,loadDefs[t].extensions,true,false,SoundFormat::csNone,false));
	}

	return formats;
}

const vector<string> ClibavSoundTranslator::getFormatNames() const
{
	const vector<SoundFormat> formats=getFormats();
	vector<string> names;
	for(size_t t=0;t<formats.size();t++)
		names.push_back(formats[t].name);
	return names;
}

const vector<vector<string> > ClibavSoundTranslator::getFormatFileMasks() const
{
	const vector<SoundFormat> formats=getFormats();
	vector<vector<string> > masks;
	for(size_t t=0;t<formats.size();t++)
	{
		vector<string> m;
		for(size_t i=0;i<formats[t].extensions.size();i++)
			m.push_back("*."+formats[t].extensions[i]);
		masks.push_back(m);
	}
	return masks;
}

bool ClibavSoundTranslator::handlesExtension(const string extension,const string filename) const
{
	const vector<SoundFormat> formats=getFormats();
	for(size_t t=0;t<formats.size();t++)
	{
		if(find(formats[t].extensions.begin(),formats[t].extensions.end(),extension)!=formats[t].extensions.end())
			return true;
	}
	return false;
}

bool ClibavSoundTranslator::supportsFormat(const string filename) const
{
	FormatInput in;
	if(avformat_open_input(&in.p,filename.c_str(),nullptr,nullptr)<0)
		return false;

	// these are left for the translators that handle them
	const string name=in.p->iformat->name;
	if(name=="tty" || name=="image2" || name=="vobsub")
		return false;

	if(av_find_best_stream(in.p,AVMEDIA_TYPE_AUDIO,-1,-1,nullptr,0)>=0)
		return true;

	// some formats only create their streams while reading
	if(avformat_find_stream_info(in.p,nullptr)<0)
		return false;
	return av_find_best_stream(in.p,AVMEDIA_TYPE_AUDIO,-1,-1,nullptr,0)>=0;
}

// --- cues and notes ---------------------------------------------------

void ClibavSoundTranslator::parseCueComment(const string &value,vector<Cue> &cues)
{
	// "<digits><+|-><name>", possibly several joined with ';' (FFmpeg joins
	// repeated comments that way when reading).  A name may itself contain a
	// ';', so only split where a ';' is followed by "<digits><+|->".
	const auto specStartsAt=[&value](size_t p) -> size_t // returns the position after the sign, or 0
	{
		size_t q=p;
		while(q<value.size() && isdigit((unsigned char)value[q]))
			q++;
		if(q==p || q>=value.size() || (value[q]!='+' && value[q]!='-'))
			return 0;
		return q+1;
	};

	size_t pos=0;
	while(pos<value.size())
	{
		const size_t nameStart=specStartsAt(pos);
		if(nameStart==0)
			return; // not a cue
		size_t nameEnd=nameStart;
		for(;;)
		{
			nameEnd=value.find(';',nameEnd);
			if(nameEnd==string::npos || specStartsAt(nameEnd+1)!=0)
				break;
			nameEnd++;
		}
		if(nameEnd==string::npos)
			nameEnd=value.size();

		Cue cue;
		cue.time=(sample_pos_t)strtoull(value.substr(pos,nameStart-1-pos).c_str(),nullptr,10);
		cue.isAnchored=value[nameStart-1]=='+';
		cue.name=value.substr(nameStart,nameEnd-nameStart);
		cues.push_back(cue);

		pos=nameEnd+1;
	}
}

const string ClibavSoundTranslator::formatCueComment(const Cue &cue)
{
	return istring(cue.time)+(cue.isAnchored ? "+" : "-")+cue.name;
}

void ClibavSoundTranslator::parseCueLabel(const string &label,string &name,bool &isAnchored)
{
	// "name|+" if anchored, or "name|-" or "name" if not
	name=label;
	isAnchored=false;
	const size_t delimPos=label.rfind('|');
	if(delimPos!=string::npos && delimPos+2==label.size() && (label[delimPos+1]=='+' || label[delimPos+1]=='-'))
	{
		isAnchored=label[delimPos+1]=='+';
		name.erase(delimPos);
	}
}

const string ClibavSoundTranslator::formatCueLabel(const Cue &cue)
{
	return cue.name+"|"+(cue.isAnchored ? "+" : "-");
}

static void putLE32(string &s,uint32_t v)
{
	for(int t=0;t<4;t++)
		s.push_back((char)((v>>(8*t))&0xff));
}

/*
 * FFmpeg reads WAV cues (as chapters) but its muxer doesn't write them (checked
 * through FFmpeg 9.1), so they are appended here after FFmpeg has written the
 * file.  See docs/code/SoundFileFormats for how to tell when this can go.
 */
bool ClibavSoundTranslator::appendWavCueChunks(const string &filename,const vector<Cue> &cues)
{
	if(cues.empty())
		return true;

	FILE *f=fopen(filename.c_str(),"r+b");
	if(!f)
		return false;
	unique_ptr<FILE,int(*)(FILE *)> closer(f,fclose);

	char header[12];
	if(fread(header,1,12,f)!=12 || memcmp(header,"RIFF",4)!=0 || memcmp(header+8,"WAVE",4)!=0)
		return false; // not plain RIFF (e.g. RF64)

	if(fseeko(f,0,SEEK_END)!=0)
		return false;
	off_t size=ftello(f);

	string chunks;
	if(size&1)
		chunks.push_back(0); // pad to an even offset

	// 'cue ' chunk: dwName, dwPosition, fccChunk, dwChunkStart, dwBlockStart, dwSampleOffset
	chunks+="cue ";
	putLE32(chunks,4+24*cues.size());
	putLE32(chunks,cues.size());
	for(size_t t=0;t<cues.size();t++)
	{
		putLE32(chunks,t+1);
		putLE32(chunks,(uint32_t)cues[t].time);
		chunks+="data";
		putLE32(chunks,0);
		putLE32(chunks,0);
		putLE32(chunks,(uint32_t)cues[t].time);
	}

	// 'LIST' 'adtl' chunk of 'labl' sub-chunks: dwName, NUL terminated text
	string labels="adtl";
	for(size_t t=0;t<cues.size();t++)
	{
		const string text=formatCueLabel(cues[t]);
		labels+="labl";
		putLE32(labels,4+text.size()+1);
		putLE32(labels,t+1);
		labels+=text;
		labels.push_back(0);
		if(labels.size()&1)
			labels.push_back(0);
	}
	chunks+="LIST";
	putLE32(chunks,labels.size());
	chunks+=labels;

	const uint64_t riffSize=(uint64_t)size+chunks.size()-8;
	if(riffSize>0xffffffffULL)
		return false;

	if(fwrite(chunks.data(),1,chunks.size(),f)!=chunks.size())
		return false;

	string sizeField;
	putLE32(sizeField,(uint32_t)riffSize);
	if(fseeko(f,4,SEEK_SET)!=0 || fwrite(sizeField.data(),1,4,f)!=4)
		return false;

	return fflush(f)==0;
}

static uint32_t getLE32(const uint8_t *p)
{
	return p[0] | (p[1]<<8) | (p[2]<<16) | ((uint32_t)p[3]<<24);
}

/*
 * FFmpeg reads the 'cue ' chunk only when it comes after the 'fmt ' chunk,
 * but libaudiofile (which ReZound used before) writes it before, so the WAV
 * cues are read here.  See docs/code/SoundFileFormats.
 */
bool ClibavSoundTranslator::readWavCueChunks(const string &filename,vector<Cue> &cues)
{
	FILE *f=fopen(filename.c_str(),"rb");
	if(!f)
		return false;
	unique_ptr<FILE,int(*)(FILE *)> closer(f,fclose);

	uint8_t header[12];
	if(fread(header,1,12,f)!=12 || memcmp(header,"RIFF",4)!=0 || memcmp(header+8,"WAVE",4)!=0)
		return false;

	vector<pair<uint32_t,sample_pos_t> > positions; // cue id -> position
	map<uint32_t,string> labels; // cue id -> label

	uint8_t chunkHeader[8];
	while(fread(chunkHeader,1,8,f)==8)
	{
		const uint32_t size=getLE32(chunkHeader+4);
		const off_t next=ftello(f)+size+(size&1);
		const bool isCue=memcmp(chunkHeader,"cue ",4)==0;
		const bool isList=memcmp(chunkHeader,"LIST",4)==0;
		if((isCue || isList) && size<16*1024*1024)
		{
			vector<uint8_t> data(size);
			if(fread(data.data(),1,size,f)!=size)
				break;
			if(isCue && size>=4)
			{
				const uint32_t count=getLE32(data.data());
				for(uint32_t t=0;t<count && 4+24*(t+1)<=size;t++)
				{
					const uint8_t *e=data.data()+4+24*t;
					positions.push_back(make_pair(getLE32(e),(sample_pos_t)getLE32(e+20))); // dwName, dwSampleOffset
				}
			}
			else if(isList && size>=4 && memcmp(data.data(),"adtl",4)==0)
			{
				size_t p=4;
				while(p+8<=size)
				{
					const uint32_t subSize=getLE32(data.data()+p+4);
					if(p+8+subSize>size)
						break;
					if(memcmp(data.data()+p,"labl",4)==0 && subSize>=4)
					{
						const char *text=(const char *)data.data()+p+12;
						labels[getLE32(data.data()+p+8)]=string(text,strnlen(text,subSize-4));
					}
					p+=8+subSize+(subSize&1);
				}
			}
		}
		if(fseeko(f,next,SEEK_SET)!=0)
			break;
	}

	for(size_t t=0;t<positions.size();t++)
	{
		Cue cue;
		parseCueLabel(labels[positions[t].first],cue.name,cue.isAnchored);
		cue.time=positions[t].second;
		cues.push_back(cue);
	}
	return true;
}

/*
 * Returns the comments of the first Vorbis stream in an Ogg file, read from
 * the file itself.  FFmpeg drops comments without a '=', which ReZound used
 * to write for each line of the user notes, and it doesn't leave the comment
 * packet in the extradata, so old files are read this way.
 */
static bool readOggVorbisComments(const string &filename,vector<string> &comments)
{
	FILE *f=fopen(filename.c_str(),"rb");
	if(!f)
		return false;
	unique_ptr<FILE,int(*)(FILE *)> closer(f,fclose);

	// assemble the first two packets of the first logical stream from the pages
	vector<string> packets(1);
	uint32_t serial=0;
	bool first=true;
	size_t bytesRead=0;
	while(packets.size()<3 && bytesRead<4*1024*1024)
	{
		uint8_t header[27];
		if(fread(header,1,27,f)!=27 || memcmp(header,"OggS",4)!=0)
			return false;
		const uint32_t pageSerial=getLE32(header+14);
		if(first)
		{
			serial=pageSerial;
			first=false;
		}
		uint8_t segments[255];
		const unsigned segmentCount=header[26];
		if(fread(segments,1,segmentCount,f)!=segmentCount)
			return false;
		size_t bodySize=0;
		for(unsigned t=0;t<segmentCount;t++)
			bodySize+=segments[t];
		string body(bodySize,0);
		if(fread(&body[0],1,bodySize,f)!=bodySize)
			return false;
		bytesRead+=27+segmentCount+bodySize;
		if(pageSerial!=serial)
			continue;

		size_t pos=0;
		for(unsigned t=0;t<segmentCount && packets.size()<3;t++)
		{
			packets.back().append(body,pos,segments[t]);
			pos+=segments[t];
			if(segments[t]<255)
				packets.push_back(""); // a segment shorter than 255 ends the packet
		}
	}
	if(packets.size()<3)
		return false;

	const string &id=packets[0];
	const string &c=packets[1];
	if(id.size()<7 || id[0]!=1 || id.compare(1,6,"vorbis")!=0)
		return false;
	if(c.size()<7+8 || c[0]!=3 || c.compare(1,6,"vorbis")!=0)
		return false;

	size_t p=7;
	const auto readLE32=[&c,&p](uint32_t &v) -> bool
	{
		if(c.size()-p<4)
			return false;
		v=getLE32((const uint8_t *)c.data()+p);
		p+=4;
		return true;
	};
	uint32_t len,count;
	if(!readLE32(len) || c.size()-p<len)
		return false;
	p+=len; // vendor
	if(!readLE32(count))
		return false;
	for(uint32_t t=0;t<count;t++)
	{
		if(!readLE32(len) || c.size()-p<len)
			return false;
		comments.push_back(c.substr(p,len));
		p+=len;
	}
	return true;
}

static bool isTagLine(const string &line,string &key,string &value)
{
	const size_t eq=line.find('=');
	if(eq==string::npos || eq==0)
		return false;
	for(size_t t=0;t<eq;t++)
	{
		const char c=line[t];
		if(!isalnum((unsigned char)c) && c!='_')
			return false;
	}
	key=line.substr(0,eq);
	value=line.substr(eq+1);
	return true;
}

// the tags that are not part of the user notes
static bool isIgnoredTag(const string &key)
{
	const string k=lowercase(key);
	return k=="cue" || k=="encoder" || k=="comment";
}

static void addCues(CSound *sound,const vector<ClibavSoundTranslator::Cue> &cues,const string &filename)
{
	for(size_t t=0;t<cues.size();t++)
	{
		const string name=cues[t].name.empty() ? sound->getUnusedCueName("cue") : cues[t].name;
		try
		{
			sound->addCue(name,cues[t].time,cues[t].isAnchored);
		}
		catch(exception &e)
		{ // don't let a bad cue keep the file from loading
			Warning("file: '"+filename+"' -- "+e.what());
		}
	}
}

static void loadCuesAndNotes(const string &filename,CSound *sound,AVFormatContext *fc,AVStream *st,unsigned sampleRate)
{
	sound->clearCues();

	vector<ClibavSoundTranslator::Cue> cues;
	string notes;

	vector<string> vorbisComments;
	if(st->codecpar->codec_id==AV_CODEC_ID_VORBIS && strcmp(fc->iformat->name,"ogg")==0 && readOggVorbisComments(filename,vorbisComments))
	{ // exactly as ReZound has always read Ogg Vorbis
		string tagLines;
		for(size_t t=0;t<vorbisComments.size();t++)
		{
			const string &c=vorbisComments[t];
			string key,value;
			if(isTagLine(c,key,value) && lowercase(key)=="cue")
				ClibavSoundTranslator::parseCueComment(value,cues);
			else if(isTagLine(c,key,value) && (lowercase(key)=="comment" || lowercase(key)=="description")) // FFmpeg writes the comment tag as DESCRIPTION
				notes+=(notes.empty() ? "" : "\n")+value;
			else if(isTagLine(c,key,value) && lowercase(key)=="encoder")
				;
			else
				tagLines+=c+"\n";
		}
		if(!tagLines.empty())
			notes+=(notes.empty() ? "" : "\n")+tagLines;
	}
	else
	{
		// the tags (Ogg keeps them in the stream, other containers in the file)
		AVDictionary *tags=nullptr;
		av_dict_copy(&tags,fc->metadata,0);
		av_dict_copy(&tags,st->metadata,AV_DICT_DONT_OVERWRITE);
		unique_ptr<AVDictionary *,void(*)(AVDictionary **)> freer(&tags,av_dict_free);

		const AVDictionaryEntry *e;
		if((e=av_dict_get(tags,"comment",nullptr,0)))
			notes=e->value;

		const string demuxer=fc->iformat->name;
		const bool vorbisCommentContainer=demuxer=="ogg" || demuxer=="flac";
		if(vorbisCommentContainer)
		{
			string tagLines;
			for(e=nullptr;(e=av_dict_iterate(tags,e));)
			{
				if(lowercase(e->key)=="cue")
					ClibavSoundTranslator::parseCueComment(e->value,cues);
				else if(!isIgnoredTag(e->key))
					tagLines+=string(e->key)+"="+e->value+"\n";
			}
			if(!tagLines.empty())
				notes+=(notes.empty() ? "" : "\n")+tagLines;
		}
	}

	if(strcmp(fc->iformat->name,"wav")==0)
		ClibavSoundTranslator::readWavCueChunks(filename,cues);
	else if(cues.empty())
	{ // chapters are cues when there were no CUE comments
		const bool isMP4=strstr(fc->iformat->name,"mp4")!=nullptr;
		for(unsigned t=0;t<fc->nb_chapters;t++)
		{
			const AVChapter *ch=fc->chapters[t];
			const AVDictionaryEntry *title=av_dict_get(ch->metadata,"title",nullptr,0);
			const string label=title ? title->value : "";
			if(isMP4 && label==" " && ch->start==0)
				continue; // the placeholder written because MP4 chapters must start at 0
			const int64_t time=av_rescale_q(ch->start,ch->time_base,AVRational{1,(int)sampleRate});
			if(time<0)
				continue;

			ClibavSoundTranslator::Cue cue;
			ClibavSoundTranslator::parseCueLabel(label,cue.name,cue.isAnchored);
			cue.time=(sample_pos_t)time;
			cues.push_back(cue);
		}
	}

	while(!notes.empty() && notes[notes.size()-1]=='\n')
		notes.erase(notes.size()-1);

	addCues(sound,cues,filename);
	sound->setUserNotes(notes);
}

// --- loading ----------------------------------------------------------

bool ClibavSoundTranslator::onLoadSound(const string filename,CSound *sound) const
{
	int e;
	FormatInput in;
	if((e=avformat_open_input(&in.p,filename.c_str(),nullptr,nullptr))<0)
		throw runtime_error(string(__func__)+" -- error opening '"+filename+"' -- "+avError(e));
	if((e=avformat_find_stream_info(in.p,nullptr))<0)
		throw runtime_error(string(__func__)+" -- error reading '"+filename+"' -- "+avError(e));

	const AVCodec *decoder=nullptr;
	const int streamIndex=av_find_best_stream(in.p,AVMEDIA_TYPE_AUDIO,-1,-1,&decoder,0);
	if(streamIndex<0 || !decoder)
		throw runtime_error(string(__func__)+" -- no audio that can be decoded in '"+filename+"' -- "+avError(streamIndex));
	AVStream *st=in.p->streams[streamIndex];
	for(unsigned t=0;t<in.p->nb_streams;t++)
	{
		if((int)t!=streamIndex)
			in.p->streams[t]->discard=AVDISCARD_ALL;
	}

	CodecContext dec;
	dec.p=avcodec_alloc_context3(decoder);
	if(!dec.p)
		throw runtime_error(string(__func__)+" -- out of memory");
	if((e=avcodec_parameters_to_context(dec.p,st->codecpar))<0)
		throw runtime_error(string(__func__)+" -- error opening the decoder for '"+filename+"' -- "+avError(e));
	dec.p->pkt_timebase=st->time_base;
	if((e=avcodec_open2(dec.p,decoder,nullptr))<0)
		throw runtime_error(string(__func__)+" -- error opening the decoder for '"+filename+"' -- "+avError(e));

	const unsigned channelCount=dec.p->ch_layout.nb_channels;
	if(channelCount<=0 || channelCount>MAX_CHANNELS)
		throw runtime_error(string(__func__)+" -- invalid number of channels in audio file: "+istring(channelCount)+" -- you could simply increase MAX_CHANNELS in CSound.h");
	const unsigned sampleRate=dec.p->sample_rate;
	if(sampleRate<=0)
		throw runtime_error(string(__func__)+" -- invalid sample rate in audio file: "+istring(sampleRate));

	sound->createWorkingPoolFile(filename,sampleRate,channelCount,10*sampleRate); // start out with 10 seconds of space

	// remember the bit depth so saving can default to it
	{
		int bits=dec.p->bits_per_raw_sample>0 ? dec.p->bits_per_raw_sample : av_get_bytes_per_sample(dec.p->sample_fmt)*8;
		if(dec.p->codec_descriptor && !(dec.p->codec_descriptor->props&(AV_CODEC_PROP_LOSSLESS)))
			bits=0; // lossy
		else if(dec.p->sample_fmt==AV_SAMPLE_FMT_FLT || dec.p->sample_fmt==AV_SAMPLE_FMT_FLTP || dec.p->sample_fmt==AV_SAMPLE_FMT_DBL || dec.p->sample_fmt==AV_SAMPLE_FMT_DBLP)
			bits=-bits;
		sound->getGeneralDataAccesser<int>(sampleBitsPoolName).write(&bits,1);
	}

	loadCuesAndNotes(filename,sound,in.p,st,sampleRate);

	// load the audio
	Accessers accessers;
	for(unsigned t=0;t<channelCount;t++)
		accessers.a[t]=new CRezPoolAccesser(sound->getAudio(t));

	Resampler resampler;
	AVChannelLayout resamplerLayout={};
	AVSampleFormat resamplerFormat=AV_SAMPLE_FMT_NONE;
	int resamplerRate=0;
	vector<vector<sample_t> > buffers(channelCount);

	sample_pos_t pos=0;
	const auto store=[&](const AVFrame *frame) -> void
	{
		// (re)create the resampler when the decoded format changes (rare)
		if(!resampler.p || frame->format!=resamplerFormat || frame->sample_rate!=resamplerRate || av_channel_layout_compare(&frame->ch_layout,&resamplerLayout)!=0)
		{
			if((unsigned)frame->ch_layout.nb_channels!=channelCount)
				throw runtime_error(string(__func__)+" -- the number of channels changes partway through '"+filename+"'");
			swr_free(&resampler.p);
			int e;
			if((e=swr_alloc_set_opts2(&resampler.p,&frame->ch_layout,nativeSampleFormat,frame->sample_rate,&frame->ch_layout,(AVSampleFormat)frame->format,frame->sample_rate,0,nullptr))<0 || (e=swr_init(resampler.p))<0)
				throw runtime_error(string(__func__)+" -- error converting the samples of '"+filename+"' -- "+avError(e));
			av_channel_layout_uninit(&resamplerLayout);
			av_channel_layout_copy(&resamplerLayout,&frame->ch_layout);
			resamplerFormat=(AVSampleFormat)frame->format;
			resamplerRate=frame->sample_rate;
		}

		const int capacity=swr_get_out_samples(resampler.p,frame->nb_samples);
		uint8_t *out[MAX_CHANNELS];
		for(unsigned c=0;c<channelCount;c++)
		{
			if(buffers[c].size()<(size_t)capacity)
				buffers[c].resize(capacity);
			out[c]=(uint8_t *)buffers[c].data();
		}
		const int count=swr_convert(resampler.p,out,capacity,(const uint8_t **)frame->extended_data,frame->nb_samples);
		if(count<0)
			throw runtime_error(string(__func__)+" -- error converting the samples of '"+filename+"' -- "+avError(count));

		if(pos+count>sound->getLength())
			sound->addSpace(sound->getLength(),max((sample_pos_t)count,(sample_pos_t)(10*sampleRate)));
		for(unsigned c=0;c<channelCount;c++)
		{
			CRezPoolAccesser &a=*accessers.a[c];
			const sample_t *b=buffers[c].data();
			for(int i=0;i<count;i++)
				a[pos+i]=b[i];
		}
		pos+=count;
	};

	Packet packet;
	Frame frame;
	const auto receive=[&]() -> void
	{
		int e;
		while((e=avcodec_receive_frame(dec.p,frame.p))>=0)
		{
			store(frame.p);
			av_frame_unref(frame.p);
		}
		if(e!=AVERROR(EAGAIN) && e!=AVERROR_EOF)
			throw runtime_error(string(__func__)+" -- error decoding '"+filename+"' -- "+avError(e));
	};

	bool ret=true;
	const int64_t fileSize=max((int64_t)1,avio_size(in.p->pb));
	CStatusBar statusBar(_("Loading Sound"),0,fileSize,true);
	try
	{
		for(;;)
		{
			e=av_read_frame(in.p,packet.p);
			if(e==AVERROR_EOF)
				break;
			if(e<0)
			{
				Warning(_("Error reading")+string(" '")+filename+"' -- "+avError(e)+"\n"+_("Only the audio before the error was loaded."));
				break;
			}
			if(packet.p->stream_index==streamIndex)
			{
				e=avcodec_send_packet(dec.p,packet.p);
				if(e<0 && e!=AVERROR(EAGAIN) && e!=AVERROR_INVALIDDATA)
					throw runtime_error(string(__func__)+" -- error decoding '"+filename+"' -- "+avError(e));
				receive();
			}
			av_packet_unref(packet.p);

			if(statusBar.update(avio_tell(in.p->pb)))
			{ // cancelled
				ret=false;
				break;
			}
		}
		if(ret)
		{ // drain the decoder
			avcodec_send_packet(dec.p,nullptr);
			receive();
		}
	}
	catch(...)
	{
		av_channel_layout_uninit(&resamplerLayout);
		throw;
	}
	av_channel_layout_uninit(&resamplerLayout);

	/*
	 * FFmpeg removes the encoder delay at the start, but some demuxers
	 * (e.g. MP4/M4A with AAC) leave the padding of the last frame at the
	 * end.  When the container's header gives the stream's duration (not
	 * an estimate from the bit rate) and the decoded audio is a little
	 * longer, drop the excess.  The limit keeps a wrong header from
	 * cutting off real audio.
	 */
	if(ret && st->duration>0 && in.p->duration_estimation_method==AVFMT_DURATION_FROM_STREAM)
	{
		const sample_pos_t declared=(sample_pos_t)av_rescale_q(st->duration,st->time_base,AVRational{1,(int)sampleRate});
		if(declared>0 && declared<pos && pos-declared<=8192)
			pos=declared;
	}

	// remove the unused space
	if(sound->getLength()>pos)
		sound->removeSpace(pos,sound->getLength()-pos);

	return ret;
}

// --- saving -----------------------------------------------------------

// picks the encoder's sample format for the wanted bit depth (0: the encoder's preference)
static AVSampleFormat pickSampleFormat(const AVCodec *encoder,int bits)
{
	const AVSampleFormat *formats=nullptr;
	int count=0;
	if(avcodec_get_supported_config(nullptr,encoder,AV_CODEC_CONFIG_SAMPLE_FORMAT,0,(const void **)&formats,&count)<0 || !formats || count<=0)
		return nativeSampleFormat;

	const auto has=[&](AVSampleFormat f) -> bool { return find(formats,formats+count,f)!=formats+count; };
	const auto either=[&](AVSampleFormat packed,AVSampleFormat planar) -> AVSampleFormat
	{
		if(has(planar)) return planar;
		if(has(packed)) return packed;
		return AV_SAMPLE_FMT_NONE;
	};

	AVSampleFormat f=AV_SAMPLE_FMT_NONE;
	if(bits==16)
		f=either(AV_SAMPLE_FMT_S16,AV_SAMPLE_FMT_S16P);
	else if(bits==24 || bits==32)
		f=either(AV_SAMPLE_FMT_S32,AV_SAMPLE_FMT_S32P);
	else if(bits==8)
		f=either(AV_SAMPLE_FMT_U8,AV_SAMPLE_FMT_U8P);
	else if(bits==-32)
		f=either(AV_SAMPLE_FMT_FLT,AV_SAMPLE_FMT_FLTP);
	else if(bits==-64)
		f=either(AV_SAMPLE_FMT_DBL,AV_SAMPLE_FMT_DBLP);
	else
	{ // the encoder decides; prefer float since that loses nothing
		f=either(AV_SAMPLE_FMT_FLT,AV_SAMPLE_FMT_FLTP);
		if(f==AV_SAMPLE_FMT_NONE)
			f=either(AV_SAMPLE_FMT_S32,AV_SAMPLE_FMT_S32P);
		if(f==AV_SAMPLE_FMT_NONE)
			f=either(AV_SAMPLE_FMT_S16,AV_SAMPLE_FMT_S16P);
	}
	return f!=AV_SAMPLE_FMT_NONE ? f : formats[0];
}

// picks the sample rate closest to the sound's that the encoder supports
static int pickSampleRate(const AVCodec *encoder,int rate)
{
	const int *rates=nullptr;
	int count=0;
	if(avcodec_get_supported_config(nullptr,encoder,AV_CODEC_CONFIG_SAMPLE_RATE,0,(const void **)&rates,&count)<0 || !rates || count<=0)
		return rate;
	if(find(rates,rates+count,rate)!=rates+count)
		return rate;
	// the lowest rate above it, or else the highest
	int best=0;
	for(int t=0;t<count;t++)
	{
		if(rates[t]>rate && (best==0 || rates[t]<best))
			best=rates[t];
	}
	if(best==0)
		best=*max_element(rates,rates+count);
	return best;
}

static const vector<Encoding> availableEncodings(const SaveFormatDef &def)
{
	vector<Encoding> v;
	for(size_t t=0;t<def.encodings.size();t++)
	{
		if(avcodec_find_encoder_by_name(def.encodings[t].encoder.c_str()))
			v.push_back(def.encodings[t]);
	}
	return v;
}

static const SaveOptions buildSaveOptions(const SaveFormatDef &def,const vector<Encoding> &encodings,const CSound *sound)
{
	SaveOptions options;

	if(encodings.size()>1)
	{
		vector<string> labels;
		for(size_t t=0;t<encodings.size();t++)
			labels.push_back(encodings[t].label);

		// default to the loaded file's bit depth if it is one of the choices
		int defaultIndex=0;
		bool fromSound=false;
		if(sound->containsGeneralDataPool(sampleBitsPoolName))
		{
			const int bits=sound->getGeneralDataAccesser<int>(sampleBitsPoolName)[0];
			for(size_t t=0;t<encodings.size();t++)
			{
				if(bits!=0 && encodings[t].bits==bits)
				{
					defaultIndex=t;
					fromSound=true;
					break;
				}
			}
		}
		const bool isCodecChoice=def.id=="m4a" || def.id=="mka";
		SaveOption o=SaveOption::choice("encoding",isCodecChoice ? N_("Codec") : N_("Sample Format"),labels,defaultIndex);
		o.fromSound=fromSound;
		options.push_back(o);
	}

	if(def.id=="flac")
		options.push_back(SaveOption::integer("compression_level",N_("Compression Level"),0,12,5,"",_("Higher levels make smaller files but take longer to save")));
	else if(def.id=="ogg")
	{
		options.push_back(SaveOption::choice("bit_rate_mode",N_("Bit Rate Mode"),{N_("Quality (variable bit rate)"),N_("Average bit rate")},0));
		options.push_back(SaveOption::integer("quality",N_("Quality"),0,10,5,"",_("Used with 'Quality' bit rate mode; 10 is the best")));
		options.push_back(SaveOption::integer("bit_rate",N_("Bit Rate"),32,500,160,"kbps",_("Used with 'Average bit rate' mode")));
	}
	else if(def.id=="opus")
		options.push_back(SaveOption::integer("bit_rate",N_("Bit Rate"),6,510,128,"kbps"));
	else if(def.id=="mp3")
	{
		options.push_back(SaveOption::choice("bit_rate_mode",N_("Bit Rate Mode"),{N_("Constant bit rate"),N_("Quality (variable bit rate)")},0));
		options.push_back(SaveOption::integer("bit_rate",N_("Bit Rate"),32,320,192,"kbps",_("Used with 'Constant bit rate' mode")));
		options.push_back(SaveOption::integer("quality",N_("Quality"),0,9,2,"",_("Used with 'Quality' bit rate mode; 0 is the best")));
	}
	else if(def.id=="m4a")
		options.push_back(SaveOption::integer("bit_rate",N_("Bit Rate"),32,512,192,"kbps",_("Used with the AAC codec")));
	else if(def.id=="mka")
		options.push_back(SaveOption::integer("bit_rate",N_("Bit Rate"),6,510,160,"kbps",_("Used with the Opus and Vorbis codecs")));

	if(def.cueMethod!=cmNone)
		options.push_back(SaveOption::boolean("save_cues",N_("Save Cues"),true,_("Enable or Disable the saving of cues to the file")));
	if(def.notes)
		options.push_back(SaveOption::boolean("save_notes",N_("Save User Notes"),true,_("Enable or Disable the saving of user notes to the file")));

	return options;
}

static int optionValue(const SaveOptions &options,const string key,int ifMissing)
{
	for(size_t t=0;t<options.size();t++)
	{
		if(options[t].key==key)
			return options[t].value;
	}
	return ifMissing;
}

bool ClibavSoundTranslator::onSaveSound(const string filename,const CSound *sound,const sample_pos_t saveStart,const sample_pos_t saveLength,bool useLastUserPrefs) const
{
	const string extension=lowercase(CPath(filename).extension());
	const SaveFormatDef *def=findSaveFormatDef(extension);
	if(!def)
		throw runtime_error(string(__func__)+" -- "+_("saving is not supported for the extension")+" '"+extension+"'");
	const vector<Encoding> encodings=availableEncodings(*def);
	if(encodings.empty() || !av_guess_format(def->muxer.c_str(),nullptr,nullptr))
		throw runtime_error(string(__func__)+" -- "+_("this FFmpeg can't save")+" "+def->name+" -- "+_("it lacks the muxer or encoder"));

	const SoundFormat format=toSoundFormat(*def);
	SaveOptions options=buildSaveOptions(*def,encodings,sound);
	if(!getSaveOptions(format,options,useLastUserPrefs))
		return false; // cancelled

	const Encoding &encoding=encodings[min((size_t)max(optionValue(options,"encoding",0),0),encodings.size()-1)];
	const bool saveCues=optionValue(options,"save_cues",0)!=0;
	const bool saveNotes=optionValue(options,"save_notes",0)!=0;

	const unsigned channelCount=sound->getChannelCount();
	const int soundRate=sound->getSampleRate();

	int e;
	FormatOutput out;
	if((e=avformat_alloc_output_context2(&out.p,nullptr,def->muxer.c_str(),filename.c_str()))<0)
		throw runtime_error(string(__func__)+" -- error creating the "+def->name+" muxer -- "+avError(e));

	const AVCodec *encoder=avcodec_find_encoder_by_name(encoding.encoder.c_str());
	CodecContext enc;
	enc.p=avcodec_alloc_context3(encoder);
	if(!enc.p)
		throw runtime_error(string(__func__)+" -- out of memory");
	av_channel_layout_default(&enc.p->ch_layout,channelCount);
	enc.p->sample_rate=pickSampleRate(encoder,soundRate);
	enc.p->sample_fmt=pickSampleFormat(encoder,encoding.bits);
	if(encoding.bits==24)
		enc.p->bits_per_raw_sample=24;
	enc.p->time_base=AVRational{1,enc.p->sample_rate};
	if(out.p->oformat->flags&AVFMT_GLOBALHEADER)
		enc.p->flags|=AV_CODEC_FLAG_GLOBAL_HEADER;

	// the user's encoding parameters
	const int bitRateMode=optionValue(options,"bit_rate_mode",-1);
	const int bitRate=optionValue(options,"bit_rate",-1);
	const int quality=optionValue(options,"quality",-1);
	if(def->id=="flac")
		enc.p->compression_level=optionValue(options,"compression_level",5);
	else if(def->id=="ogg" && bitRateMode==0)
	{
		enc.p->flags|=AV_CODEC_FLAG_QSCALE;
		enc.p->global_quality=quality*FF_QP2LAMBDA;
	}
	else if(def->id=="mp3" && bitRateMode==1)
	{
		enc.p->flags|=AV_CODEC_FLAG_QSCALE;
		enc.p->global_quality=quality*FF_QP2LAMBDA;
	}
	else if(bitRate>0 && encoding.bits==0)
		enc.p->bit_rate=(int64_t)bitRate*1000;

	if((e=avcodec_open2(enc.p,encoder,nullptr))<0)
		throw runtime_error(string(__func__)+" -- error starting the "+encoding.encoder+" encoder for "+istring(channelCount)+" channels at "+istring(enc.p->sample_rate)+"Hz -- "+avError(e));

	AVStream *st=avformat_new_stream(out.p,nullptr);
	if(!st)
		throw runtime_error(string(__func__)+" -- out of memory");
	if((e=avcodec_parameters_from_context(st->codecpar,enc.p))<0)
		throw runtime_error(string(__func__)+" -- error setting up the stream -- "+avError(e));
	st->time_base=enc.p->time_base;

	// cues within the saved range, in samples of the saved file
	vector<Cue> cues;
	if(saveCues)
	{
		for(size_t t=0;t<sound->getCueCount();t++)
		{
			const sample_pos_t time=sound->getCueTime(t);
			if(time>=saveStart && time<saveStart+saveLength)
				cues.push_back(Cue(sound->getCueName(t),(sample_pos_t)av_rescale(time-saveStart,enc.p->sample_rate,soundRate),sound->isCueAnchored(t)));
		}
	}
	const sample_pos_t savedLength=(sample_pos_t)av_rescale(saveLength,enc.p->sample_rate,soundRate);

	// tags
	AVDictionary **tags=def->tagsInStream ? &st->metadata : &out.p->metadata;
	if(saveNotes)
	{
		const string notes=sound->getUserNotes();
		if(def->vorbisComments)
		{ // lines like "KEY=value" are separate tags
			string comment;
			size_t start=0;
			while(start<notes.size())
			{
				size_t end=notes.find('\n',start);
				if(end==string::npos)
					end=notes.size();
				const string line=notes.substr(start,end-start);
				string key,value;
				if(isTagLine(line,key,value) && !isIgnoredTag(key))
					av_dict_set(tags,key.c_str(),value.c_str(),AV_DICT_MULTIKEY);
				else
					comment+=(comment.empty() ? "" : "\n")+line;
				start=end+1;
			}
			while(!comment.empty() && comment[comment.size()-1]=='\n')
				comment.erase(comment.size()-1);
			if(!comment.empty())
				av_dict_set(tags,"comment",comment.c_str(),0);
		}
		else if(!notes.empty())
			av_dict_set(tags,"comment",notes.c_str(),0);
	}

	if(def->cueMethod==cmComments && !cues.empty())
	{
		/*
		 * FFmpeg before 8.0 (libavformat 62) writes only the last of
		 * several comments with the same key, so there they are joined
		 * with ';' into one CUE comment, which parseCueComment() splits.
		 * Remove this when FFmpeg 8.0 becomes the minimum.
		 */
		if((avformat_version()>>16)>=62)
		{
			for(size_t t=0;t<cues.size();t++)
				av_dict_set(tags,"CUE",formatCueComment(cues[t]).c_str(),AV_DICT_MULTIKEY);
		}
		else
		{
			string joined;
			for(size_t t=0;t<cues.size();t++)
				joined+=(t>0 ? ";" : "")+formatCueComment(cues[t]);
			av_dict_set(tags,"CUE",joined.c_str(),0);
		}
	}
	else if((def->cueMethod==cmChapters || def->cueMethod==cmChaptersFromZero) && !cues.empty())
	{
		vector<Cue> chapterCues=cues;
		bool placeholder=false;
		if(def->cueMethod==cmChaptersFromZero && chapterCues[0].time!=0)
		{
			chapterCues.insert(chapterCues.begin(),Cue("",0,false));
			placeholder=true;
		}
		sort(chapterCues.begin()+(placeholder ? 1 : 0),chapterCues.end(),[](const Cue &a,const Cue &b) { return a.time<b.time; });

		out.p->chapters=(AVChapter **)av_calloc(chapterCues.size(),sizeof(AVChapter *));
		if(!out.p->chapters)
			throw runtime_error(string(__func__)+" -- out of memory");
		for(size_t t=0;t<chapterCues.size();t++)
		{
			AVChapter *ch=(AVChapter *)av_mallocz(sizeof(AVChapter));
			if(!ch)
				throw runtime_error(string(__func__)+" -- out of memory");
			out.p->chapters[out.p->nb_chapters++]=ch;
			ch->id=t+1;
			ch->time_base=AVRational{1,enc.p->sample_rate};
			ch->start=chapterCues[t].time;
			ch->end=(t+1<chapterCues.size()) ? chapterCues[t+1].time : savedLength;
			if(ch->end<ch->start)
				ch->end=ch->start;
			// (the MP4 muxer skips chapters without a title, so the placeholder is titled " ")
			av_dict_set(&ch->metadata,"title",(placeholder && t==0) ? " " : formatCueLabel(chapterCues[t]).c_str(),0);
		}
	}

	unlink(filename.c_str());
	if((e=avio_open(&out.p->pb,filename.c_str(),AVIO_FLAG_WRITE))<0)
		throw runtime_error(string(__func__)+" -- error opening '"+filename+"' for writing -- "+avError(e));
	if((e=avformat_write_header(out.p,nullptr))<0)
		throw runtime_error(string(__func__)+" -- error writing the header of '"+filename+"' -- "+avError(e));

	// convert from the native format to the encoder's (and resample if the encoder requires it)
	Resampler resampler;
	{
		AVChannelLayout inLayout;
		av_channel_layout_default(&inLayout,channelCount);
		e=swr_alloc_set_opts2(&resampler.p,&enc.p->ch_layout,enc.p->sample_fmt,enc.p->sample_rate,&inLayout,nativeSampleFormat,soundRate,0,nullptr);
		av_channel_layout_uninit(&inLayout);
		if(e<0 || (e=swr_init(resampler.p))<0)
			throw runtime_error(string(__func__)+" -- error setting up the sample conversion -- "+avError(e));
	}

	Fifo fifo;
	fifo.p=av_audio_fifo_alloc(enc.p->sample_fmt,channelCount,4096);
	if(!fifo.p)
		throw runtime_error(string(__func__)+" -- out of memory");

	const bool variableFrameSize=enc.p->frame_size<=0 || (encoder->capabilities&AV_CODEC_CAP_VARIABLE_FRAME_SIZE);
	const int frameSize=variableFrameSize ? 4096 : enc.p->frame_size;

	Packet packet;
	const auto writePackets=[&]() -> void
	{
		int e;
		while((e=avcodec_receive_packet(enc.p,packet.p))>=0)
		{
			av_packet_rescale_ts(packet.p,enc.p->time_base,st->time_base);
			packet.p->stream_index=st->index;
			if((e=av_interleaved_write_frame(out.p,packet.p))<0)
				throw runtime_error(string(__func__)+" -- error writing to '"+filename+"' -- "+avError(e));
		}
		if(e!=AVERROR(EAGAIN) && e!=AVERROR_EOF)
			throw runtime_error(string(__func__)+" -- error encoding -- "+avError(e));
	};

	int64_t pts=0;
	const auto encodeFromFifo=[&](bool flush) -> void
	{
		while(av_audio_fifo_size(fifo.p)>=frameSize || (flush && av_audio_fifo_size(fifo.p)>0))
		{
			const int available=av_audio_fifo_size(fifo.p);
			int count=min(available,frameSize);
			// a short last frame is padded with silence unless the encoder allows it
			const bool pad=count<frameSize && !variableFrameSize && !(encoder->capabilities&AV_CODEC_CAP_SMALL_LAST_FRAME);

			Frame frame;
			frame.p->nb_samples=pad ? frameSize : count;
			frame.p->format=enc.p->sample_fmt;
			frame.p->sample_rate=enc.p->sample_rate;
			av_channel_layout_copy(&frame.p->ch_layout,&enc.p->ch_layout);
			int e;
			if((e=av_frame_get_buffer(frame.p,0))<0)
				throw runtime_error(string(__func__)+" -- out of memory -- "+avError(e));
			if(pad)
				av_samples_set_silence(frame.p->extended_data,0,frameSize,channelCount,enc.p->sample_fmt);
			if(av_audio_fifo_read(fifo.p,(void **)frame.p->extended_data,count)!=count)
				throw runtime_error(string(__func__)+" -- internal error reading the sample FIFO");
			frame.p->pts=pts;
			pts+=frame.p->nb_samples;

			if((e=avcodec_send_frame(enc.p,frame.p))<0)
				throw runtime_error(string(__func__)+" -- error encoding -- "+avError(e));
			writePackets();
		}
	};

	Samples converted;
	int convertedCapacity=0;
	const auto convert=[&](const uint8_t **in,int count) -> void
	{
		const int needed=swr_get_out_samples(resampler.p,count);
		if(needed>convertedCapacity)
		{
			if(converted.p)
				av_freep(&converted.p[0]);
			av_freep(&converted.p);
			int e;
			if((e=av_samples_alloc_array_and_samples(&converted.p,nullptr,channelCount,needed,enc.p->sample_fmt,0))<0)
				throw runtime_error(string(__func__)+" -- out of memory -- "+avError(e));
			convertedCapacity=needed;
		}
		const int got=swr_convert(resampler.p,converted.p,convertedCapacity,in,count);
		if(got<0)
			throw runtime_error(string(__func__)+" -- error converting samples -- "+avError(got));
		if(got>0 && av_audio_fifo_write(fifo.p,(void **)converted.p,got)!=got)
			throw runtime_error(string(__func__)+" -- out of memory writing the sample FIFO");
	};

	bool ret=true;
	{
		Accessers accessers;
		for(unsigned t=0;t<channelCount;t++)
			accessers.a[t]=new CRezPoolAccesser(sound->getAudio(t));

		const sample_pos_t chunkSize=4096;
		vector<vector<sample_t> > buffers(channelCount,vector<sample_t>(chunkSize));
		const uint8_t *in[MAX_CHANNELS];
		for(unsigned c=0;c<channelCount;c++)
			in[c]=(const uint8_t *)buffers[c].data();

		CStatusBar statusBar(_("Saving Sound"),0,saveLength,true);
		for(sample_pos_t pos=0;pos<saveLength;pos+=chunkSize)
		{
			const sample_pos_t count=min(chunkSize,saveLength-pos);
			for(unsigned c=0;c<channelCount;c++)
			{
				const CRezPoolAccesser &a=*accessers.a[c];
				sample_t *b=buffers[c].data();
				for(sample_pos_t i=0;i<count;i++)
					b[i]=a[saveStart+pos+i];
			}
			convert(in,(int)count);
			encodeFromFifo(false);

			if(statusBar.update(pos+count))
			{ // cancelled
				ret=false;
				break;
			}
		}
	}

	if(!ret)
	{
		avio_closep(&out.p->pb);
		unlink(filename.c_str());
		return false;
	}

	convert(nullptr,0); // flush the resampler
	encodeFromFifo(true);
	if((e=avcodec_send_frame(enc.p,nullptr))<0)
		throw runtime_error(string(__func__)+" -- error encoding -- "+avError(e));
	writePackets();

	if((e=av_write_trailer(out.p))<0)
		throw runtime_error(string(__func__)+" -- error finishing '"+filename+"' -- "+avError(e));
	avio_closep(&out.p->pb);

	if(def->cueMethod==cmWavChunks && !cues.empty())
	{
		sort(cues.begin(),cues.end(),[](const Cue &a,const Cue &b) { return a.time<b.time; });
		if(!appendWavCueChunks(filename,cues))
			Warning(_("The cues could not be saved to")+string(" '")+filename+"'");
	}

	return true;
}

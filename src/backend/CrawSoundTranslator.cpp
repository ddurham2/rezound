/* 
 * Copyright (C) 2002 - David W. Durham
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

#include "CrawSoundTranslator.h"

#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>	// for unlink
#include <math.h>

#include <memory>
#include <stdexcept>
#include <vector>

#include <istring>
#include <CPath.h>

#include "CSound.h"
#include "AStatusComm.h"

typedef AFrontendHooks::RawParameters RawParameters;

CrawSoundTranslator::CrawSoundTranslator()
{
}

CrawSoundTranslator::~CrawSoundTranslator()
{
}

namespace {

struct SampleLayout
{
	unsigned bytes;	// per sample
	bool isFloat;
	bool isSigned;	// integer formats only
};

static SampleLayout getLayout(RawParameters::SampleFormats f)
{
	switch(f)
	{
	case RawParameters::f8BitSignedPCM:	return SampleLayout{1,false,true};
	case RawParameters::f8BitUnsignedPCM:	return SampleLayout{1,false,false};
	case RawParameters::f16BitSignedPCM:	return SampleLayout{2,false,true};
	case RawParameters::f16BitUnsignedPCM:	return SampleLayout{2,false,false};
	case RawParameters::f24BitSignedPCM:	return SampleLayout{3,false,true};
	case RawParameters::f24BitUnsignedPCM:	return SampleLayout{3,false,false};
	case RawParameters::f32BitSignedPCM:	return SampleLayout{4,false,true};
	case RawParameters::f32BitUnsignedPCM:	return SampleLayout{4,false,false};
	case RawParameters::f32BitFloatPCM:	return SampleLayout{4,true,true};
	case RawParameters::f64BitFloatPCM:	return SampleLayout{8,true,true};
	}
	throw runtime_error(string(__func__)+" -- unhandled raw sample format: "+istring((int)f));
}

// integer samples are scaled so that full scale is [-1,1)
static double decodeSample(const uint8_t *p,const SampleLayout &l,bool bigEndian)
{
	uint64_t v=0;
	for(unsigned t=0;t<l.bytes;t++)
		v|=(uint64_t)p[bigEndian ? t : l.bytes-1-t]<<(8*(l.bytes-1-t));

	if(l.isFloat)
	{
		if(l.bytes==4)
		{
			const uint32_t u=(uint32_t)v;
			float f;
			memcpy(&f,&u,4);
			return f;
		}
		double d;
		memcpy(&d,&v,8);
		return d;
	}

	const unsigned bits=8*l.bytes;
	const int64_t half=(int64_t)1<<(bits-1);
	int64_t i;
	if(l.isSigned)
		i=(v&(uint64_t)half) ? (int64_t)v-2*half : (int64_t)v; // sign extend
	else
		i=(int64_t)v-half;
	return (double)i/(double)half;
}

static void encodeSample(double d,uint8_t *p,const SampleLayout &l,bool bigEndian)
{
	uint64_t v;
	if(l.isFloat)
	{
		if(l.bytes==4)
		{
			const float f=(float)d;
			uint32_t u;
			memcpy(&u,&f,4);
			v=u;
		}
		else
			memcpy(&v,&d,8);
	}
	else
	{
		const unsigned bits=8*l.bytes;
		const int64_t half=(int64_t)1<<(bits-1);
		int64_t i=llround(d*(double)half);
		if(i>half-1) i=half-1;
		if(i<-half) i=-half;
		if(!l.isSigned)
			i+=half;
		v=(uint64_t)i;
	}

	for(unsigned t=0;t<l.bytes;t++)
		p[bigEndian ? t : l.bytes-1-t]=(uint8_t)(v>>(8*(l.bytes-1-t)));
}

static inline sample_t toSample(double d)
{
#if defined(SAMPLE_TYPE_FLOAT)
	return (sample_t)d;
#elif defined(SAMPLE_TYPE_S16)
	const long i=lround(d*32768.0);
	return (sample_t)(i>MAX_SAMPLE ? MAX_SAMPLE : (i<MIN_SAMPLE ? MIN_SAMPLE : i));
#else
	#error unhandled SAMPLE_TYPE_xxx define
#endif
}

static inline double fromSample(sample_t s)
{
#if defined(SAMPLE_TYPE_FLOAT)
	return s;
#elif defined(SAMPLE_TYPE_S16)
	return s/32768.0;
#else
	#error unhandled SAMPLE_TYPE_xxx define
#endif
}

} // namespace

bool CrawSoundTranslator::onLoadSound(const string filename,CSound *sound) const
{
	RawParameters parameters;
	if(!gFrontendHooks->promptForRawParameters(parameters,true))
		return false;
	return loadRaw(filename,sound,parameters);
}

bool CrawSoundTranslator::loadRaw(const string filename,CSound *sound,const RawParameters &parameters)
{
	const SampleLayout layout=getLayout(parameters.sampleFormat);
	const bool bigEndian=parameters.endian==RawParameters::eBigEndian;
	const unsigned channelCount=parameters.channelCount;
	if(channelCount<=0 || channelCount>MAX_CHANNELS)
		throw runtime_error(string(__func__)+" -- invalid number of channels: "+istring(channelCount));
	if(parameters.sampleRate<=0)
		throw runtime_error(string(__func__)+" -- invalid sample rate: "+istring(parameters.sampleRate));

	FILE *f=fopen(filename.c_str(),"rb");
	if(!f)
	{
		const int err=errno;
		throw runtime_error(string(__func__)+" -- error opening '"+filename+"' -- "+strerror(err));
	}
	unique_ptr<FILE,int(*)(FILE *)> closer(f,fclose);

	const size_t frameBytes=layout.bytes*channelCount;
	const uint64_t fileSize=CPath(filename).getSize();
	sample_pos_t length=fileSize>parameters.dataOffset ? (sample_pos_t)((fileSize-parameters.dataOffset)/frameBytes) : 0;
	if(parameters.dataLength>0 && parameters.dataLength<length)
		length=parameters.dataLength;
	if(fseeko(f,parameters.dataOffset,SEEK_SET)!=0)
		throw runtime_error(string(__func__)+" -- error seeking in '"+filename+"'");

	sound->createWorkingPoolFile(filename,parameters.sampleRate,channelCount,length);

	vector<CRezPoolAccesser *> accessers;
	struct Deleter { vector<CRezPoolAccesser *> &v; ~Deleter() { for(size_t t=0;t<v.size();t++) delete v[t]; } } deleter{accessers};
	for(unsigned t=0;t<channelCount;t++)
		accessers.push_back(new CRezPoolAccesser(sound->getAudio(t)));

	const sample_pos_t chunk=4096;
	vector<uint8_t> buffer(chunk*frameBytes);
	CStatusBar statusBar(_("Loading Sound"),0,length,true);
	for(sample_pos_t pos=0;pos<length;pos+=chunk)
	{
		const sample_pos_t count=min(chunk,length-pos);
		if(fread(buffer.data(),frameBytes,count,f)!=(size_t)count)
			throw runtime_error(string(__func__)+" -- error reading '"+filename+"'");
		for(unsigned c=0;c<channelCount;c++)
		{
			CRezPoolAccesser &a=*accessers[c];
			const uint8_t *p=buffer.data()+c*layout.bytes;
			for(sample_pos_t i=0;i<count;i++,p+=frameBytes)
				a[pos+i]=toSample(decodeSample(p,layout,bigEndian));
		}
		if(statusBar.update(pos+count))
			return false; // cancelled
	}
	return true;
}

bool CrawSoundTranslator::onSaveSound(const string filename,const CSound *sound,const sample_pos_t saveStart,const sample_pos_t saveLength,bool useLastUserPrefs) const
{
	static bool parametersGotten=false;
	static RawParameters parameters;
	// these cannot be changed on the dialog when saving
	parameters.channelCount=sound->getChannelCount();
	parameters.sampleRate=sound->getSampleRate();
	parameters.dataLength=saveLength;
	parameters.dataOffset=0;

	useLastUserPrefs&=parametersGotten;
	if(!useLastUserPrefs)
	{
		if(!gFrontendHooks->promptForRawParameters(parameters,false))
			return false;
		parametersGotten=true;
	}

	return saveRaw(filename,sound,saveStart,saveLength,parameters);
}

bool CrawSoundTranslator::saveRaw(const string filename,const CSound *sound,const sample_pos_t saveStart,const sample_pos_t saveLength,const RawParameters &parameters)
{
	const SampleLayout layout=getLayout(parameters.sampleFormat);
	const bool bigEndian=parameters.endian==RawParameters::eBigEndian;
	const unsigned channelCount=sound->getChannelCount();

	FILE *f=fopen(filename.c_str(),"wb");
	if(!f)
	{
		const int err=errno;
		throw runtime_error(string(__func__)+" -- error opening '"+filename+"' for writing -- "+strerror(err));
	}
	unique_ptr<FILE,int(*)(FILE *)> closer(f,fclose);

	vector<const CRezPoolAccesser *> accessers;
	struct Deleter { vector<const CRezPoolAccesser *> &v; ~Deleter() { for(size_t t=0;t<v.size();t++) delete v[t]; } } deleter{accessers};
	for(unsigned t=0;t<channelCount;t++)
		accessers.push_back(new CRezPoolAccesser(sound->getAudio(t)));

	const size_t frameBytes=layout.bytes*channelCount;
	const sample_pos_t chunk=4096;
	vector<uint8_t> buffer(chunk*frameBytes);
	CStatusBar statusBar(_("Saving Sound"),0,saveLength,true);
	for(sample_pos_t pos=0;pos<saveLength;pos+=chunk)
	{
		const sample_pos_t count=min(chunk,saveLength-pos);
		for(unsigned c=0;c<channelCount;c++)
		{
			const CRezPoolAccesser &a=*accessers[c];
			uint8_t *p=buffer.data()+c*layout.bytes;
			for(sample_pos_t i=0;i<count;i++,p+=frameBytes)
				encodeSample(fromSample(a[saveStart+pos+i]),p,layout,bigEndian);
		}
		if(fwrite(buffer.data(),frameBytes,count,f)!=(size_t)count)
			throw runtime_error(string(__func__)+" -- error writing '"+filename+"'");
		if(statusBar.update(pos+count))
		{ // cancelled
			closer.reset();
			unlink(filename.c_str());
			return false;
		}
	}
	if(fflush(f)!=0)
		throw runtime_error(string(__func__)+" -- error writing '"+filename+"'");
	return true;
}

bool CrawSoundTranslator::handlesExtension(const string extension,const string filename) const
{
	return extension=="raw";
}

bool CrawSoundTranslator::supportsFormat(const string filename) const
{
	return false; // to keep it from catching all formats
}

const vector<string> CrawSoundTranslator::getFormatNames() const
{
	vector<string> names;
	names.push_back("Raw PCM Data");
	return names;
}

const vector<vector<string> > CrawSoundTranslator::getFormatFileMasks() const
{
	vector<vector<string> > list;
	vector<string> fileMasks;
	fileMasks.push_back("*.raw");
	list.push_back(fileMasks);
	return list;
}

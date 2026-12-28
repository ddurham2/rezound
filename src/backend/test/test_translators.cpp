// Tests for the sound translators: loading and saving each format through
// FFmpeg (ClibavSoundTranslator), cues and user notes, files saved by older
// ReZound versions, and raw PCM (CrawSoundTranslator).

#include "gtest/gtest.h"

#include <numbers>
#include <filesystem>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

#include <istring>

#include "../CSound.h"
#include "../ASoundTranslator.h"
#include "../AFrontendHooks.h"
#include "../ClibavSoundTranslator.h"
#include "../CrawSoundTranslator.h"
#include "../AStatusComm.h"
#include "../settings.h"

#ifndef TEST_DATA_DIR
	#error TEST_DATA_DIR must be defined
#endif

namespace {

class QuietStatusComm : public AStatusComm
{
public:
	void error(const string &message,VSeverity,bool) override { fprintf(stderr,"error: %s\n",message.c_str()); }
	void warning(const string &message,bool) override { fprintf(stderr,"warning: %s\n",message.c_str()); }
	void message(const string &,bool) override {}
	VAnswer question(const string &,int,bool) override { return defaultAns; }
	void beep() override {}
	int beginProgressBar(const string &,bool) override { return 0; }
	bool updateProgressBar(int,int,const string,const string) override { return false; }
	void endProgressBar(int) override {}
	void endAllProgressBars() override {}
} quietStatusComm;

using Cue = ClibavSoundTranslator::Cue;

const unsigned rate=44100;
const sample_pos_t length=rate; // 1 second

// a 441Hz sine on the left and a quieter 882Hz one on the right, quantized
// to 16 bits so that 16 bit formats reproduce it exactly
double signal(unsigned channel,sample_pos_t t)
{
	const double v=channel==0 ? 0.5*sin(2*std::numbers::pi*441*t/rate) : 0.25*sin(2*std::numbers::pi*882*t/rate);
	return round(v*32768.0)/32768.0;
}

sample_t toSample(double v)
{
#if defined(SAMPLE_TYPE_FLOAT)
	return (sample_t)v;
#else
	return (sample_t)lround(v*32768.0);
#endif
}

double fromSample(sample_t s)
{
#if defined(SAMPLE_TYPE_FLOAT)
	return s;
#else
	return s/32768.0;
#endif
}

class TranslatorTest : public ::testing::Test
{
protected:
	void SetUp() override
	{
		char tmpl[]="/tmp/rezound-translator-test-XXXXXX";
		ASSERT_NE(mkdtemp(tmpl),nullptr);
		dir=tmpl;
		gFallbackWorkDir=dir;
		gPrimaryWorkDir="";
		gStatusComm=&quietStatusComm;
	}

	void TearDown() override
	{
		std::error_code ec; std::filesystem::remove_all(dir,ec);
	}

	std::unique_ptr<CSound> makeSound()
	{
		std::unique_ptr<CSound> sound(new CSound(dir+"/source.wav",rate,2,length));
		CSoundLocker sl(sound.get(),true);
		for(unsigned c=0;c<2;c++)
		{
			CRezPoolAccesser a=sound->getAudio(c);
			for(sample_pos_t t=0;t<length;t++)
				a[t]=toSample(signal(c,t));
		}
		sound->addCue("verse",11025,true);
		sound->addCue("chorus; part 2",33075,false); // a ';' must survive CUE= comments
		sound->setUserNotes("these are the user notes\nsecond line");
		return sound;
	}

	static void save(const CSound *sound,const string &filename)
	{
		const ASoundTranslator *translator=ASoundTranslator::findTranslator(filename,true,false);
		ASSERT_NE(translator,nullptr);
		ASSERT_TRUE(translator->saveSound(filename,sound,true));
	}

	static std::unique_ptr<CSound> load(const string &filename)
	{
		const ASoundTranslator *translator=ASoundTranslator::findTranslator(filename,false,false);
		std::unique_ptr<CSound> sound(new CSound);
		EXPECT_TRUE(translator->loadSound(filename,sound.get()));
		return sound;
	}

	static std::vector<Cue> cuesOf(const CSound *sound)
	{
		std::vector<Cue> cues;
		for(size_t t=0;t<sound->getCueCount();t++)
			cues.push_back(Cue(sound->getCueName(t),sound->getCueTime(t),sound->isCueAnchored(t)));
		std::sort(cues.begin(),cues.end(),[](const Cue &a,const Cue &b){ return a.time<b.time; });
		return cues;
	}

	static const SoundFormat formatFor(const string &extension)
	{
		const vector<const ASoundTranslator *> translators=ASoundTranslator::getTranslators();
		for(auto translator : translators)
		{
			const vector<SoundFormat> formats=translator->getFormats();
			for(const auto &format : formats)
			{
				if(format.canSave && std::find(format.extensions.begin(),format.extensions.end(),extension)!=format.extensions.end())
					return format;
			}
		}
		SoundFormat none;
		none.canSave=false;
		return none;
	}

	// copies a file from the test data directory into the temporary one, since
	// loading creates a working file beside the loaded one
	string copyFixture(const string &name)
	{
		const string to=dir+"/"+name;
		EXPECT_EQ(system(("cp '"+string(TEST_DATA_DIR)+"/"+name+"' '"+to+"'").c_str()),0);
		return to;
	}

	// relative RMS of the difference between the loaded audio and the signal
	static double relativeError(CSound *sound,unsigned channel)
	{
		CSoundLocker sl(sound,false);
		const CRezPoolAccesser a=sound->getAudio(channel);
		double err=0,sig=0;
		const sample_pos_t n=min(a.getSize(),length);
		for(sample_pos_t t=0;t<n;t++)
		{
			const double d=fromSample(a[t])-signal(channel,t);
			err+=d*d;
			sig+=signal(channel,t)*signal(channel,t);
		}
		return sqrt(err/sig);
	}

	string dir;
};

// --- parsing -------------------------------------------------------------

TEST(CueComments, ParsesOneOrSeveralJoinedBySemicolons)
{
	std::vector<Cue> cues;
	ClibavSoundTranslator::parseCueComment("11025+verse",cues);
	ClibavSoundTranslator::parseCueComment("100-a;b;200+c;;300-",cues); // "a;b" and "c;" are names
	ASSERT_EQ(cues.size(),4u);
	EXPECT_EQ(cues[0].time,11025); EXPECT_TRUE(cues[0].isAnchored); EXPECT_EQ(cues[0].name,"verse");
	EXPECT_EQ(cues[1].time,100); EXPECT_FALSE(cues[1].isAnchored); EXPECT_EQ(cues[1].name,"a;b");
	EXPECT_EQ(cues[2].time,200); EXPECT_TRUE(cues[2].isAnchored); EXPECT_EQ(cues[2].name,"c;");
	EXPECT_EQ(cues[3].time,300); EXPECT_EQ(cues[3].name,"");

	cues.clear();
	ClibavSoundTranslator::parseCueComment("not a cue",cues);
	ClibavSoundTranslator::parseCueComment("12x",cues);
	EXPECT_TRUE(cues.empty());

	EXPECT_EQ(ClibavSoundTranslator::formatCueComment(Cue("x",5,true)),"5+x");
}

TEST(CueLabels, AnchoredSuffix)
{
	string name; bool anchored;
	ClibavSoundTranslator::parseCueLabel("verse|+",name,anchored); EXPECT_EQ(name,"verse"); EXPECT_TRUE(anchored);
	ClibavSoundTranslator::parseCueLabel("verse|-",name,anchored); EXPECT_EQ(name,"verse"); EXPECT_FALSE(anchored);
	ClibavSoundTranslator::parseCueLabel("a|b",name,anchored); EXPECT_EQ(name,"a|b"); EXPECT_FALSE(anchored);
	ClibavSoundTranslator::parseCueLabel("plain",name,anchored); EXPECT_EQ(name,"plain"); EXPECT_FALSE(anchored);
}

// --- round trips through each saveable format ---------------------------

class FormatRoundTrip : public TranslatorTest, public ::testing::WithParamInterface<const char *> {};

TEST_P(FormatRoundTrip, AudioCuesAndNotes)
{
	const string extension=GetParam();
	const SoundFormat format=formatFor(extension);
	if(!format.canSave)
		GTEST_SKIP() << "this FFmpeg can't save ." << extension;

	const bool lossy=extension=="ogg" || extension=="opus" || extension=="mp3" || extension=="m4a";

	std::unique_ptr<CSound> original=makeSound();
	const string filename=dir+"/out."+extension;
	save(original.get(),filename);
	std::unique_ptr<CSound> loaded=load(filename);

	ASSERT_EQ(loaded->getChannelCount(),2u);
	const unsigned loadedRate=loaded->getSampleRate();
	if(extension=="opus")
		EXPECT_EQ(loadedRate,48000u); // Opus is always 48kHz
	else
		EXPECT_EQ(loadedRate,rate);
	const sample_pos_t expectedLength=length*loadedRate/rate;

	if(extension=="m4a" || extension=="mp3" || extension=="opus")
		EXPECT_EQ(loaded->getLength(),expectedLength) << "the encoder delay or padding was not removed";
	else if(lossy) // FFmpeg trims 128 too many samples at the end of Ogg Vorbis
		EXPECT_NEAR((double)loaded->getLength(),(double)expectedLength,256.0) << "the encoder delay or padding was not removed";
	else
		EXPECT_EQ(loaded->getLength(),expectedLength);

	if(loadedRate==rate)
	{
		for(unsigned c=0;c<2;c++)
		{
			const double e=relativeError(loaded.get(),c);
			if(lossy)
				EXPECT_LT(e,0.1) << "channel "<<c<<": the audio is misaligned or damaged";
			else
				EXPECT_LT(e,1e-6) << "channel "<<c;
		}
	}

	if(format.cueSupport!=SoundFormat::csNone)
	{
		const std::vector<Cue> want=cuesOf(original.get());
		const std::vector<Cue> got=cuesOf(loaded.get());
		string gotList;
		for(const auto &t : got)
			gotList+=" '"+t.name+"'@"+istring(t.time)+(t.isAnchored ? "+" : "-");
		ASSERT_EQ(got.size(),want.size()) << "loaded cues:" << gotList;
		for(size_t t=0;t<want.size();t++)
		{
			const double expected=(double)want[t].time*loadedRate/rate;
			const double tolerance=format.cueSupport==SoundFormat::csExact ? 1.0 : loadedRate/1000.0+1;
			EXPECT_NEAR((double)got[t].time,expected,tolerance) << want[t].name;
			EXPECT_EQ(got[t].name,want[t].name);
			EXPECT_EQ(got[t].isAnchored,want[t].isAnchored) << want[t].name;
		}
	}
	else
		EXPECT_EQ(loaded->getCueCount(),0u);

	if(format.notesSupport)
	{
		EXPECT_EQ(loaded->getUserNotes(),original->getUserNotes());
	}
}

INSTANTIATE_TEST_SUITE_P(Formats,FormatRoundTrip,::testing::Values("wav","aiff","au","flac","ogg","opus","mp3","m4a","mka","wv","sf"),
	[](const ::testing::TestParamInfo<const char *> &testInfo){ return string(testInfo.param); });

TEST_F(TranslatorTest, SavingARangeKeepsOnlyItsCuesRelativeToItsStart)
{
	std::unique_ptr<CSound> original=makeSound();
	const string filename=dir+"/range.wav";
	const ASoundTranslator *translator=ASoundTranslator::findTranslator(filename,true,false);
	ASSERT_TRUE(translator->saveSound(filename,original.get(),20000,20000,true));

	std::unique_ptr<CSound> loaded=load(filename);
	EXPECT_EQ(loaded->getLength(),20000);
	const std::vector<Cue> cues=cuesOf(loaded.get());
	ASSERT_EQ(cues.size(),1u);
	EXPECT_EQ(cues[0].name,"chorus; part 2");
	EXPECT_EQ(cues[0].time,33075-20000);
}

TEST_F(TranslatorTest, VorbisCommentTagsComeBackAsNotesLines)
{
	for(const char *extension : {"ogg","flac","opus"})
	{
		if(!formatFor(extension).canSave)
			continue;
		std::unique_ptr<CSound> original=makeSound();
		original->setUserNotes("hello\nworld\nTITLE=a title\nARTIST=someone");
		const string filename=dir+"/tags."+extension;
		save(original.get(),filename);
		std::unique_ptr<CSound> loaded=load(filename);
		const string notes=loaded->getUserNotes();
		EXPECT_EQ(notes.substr(0,12),"hello\nworld\n") << extension << ": " << notes;
		EXPECT_NE(istring(notes).upper().find("TITLE=A TITLE"),string::npos) << extension << ": " << notes;
		EXPECT_NE(istring(notes).upper().find("ARTIST=SOMEONE"),string::npos) << extension << ": " << notes;
	}
}

TEST_F(TranslatorTest, SavingDefaultsToTheLoadedFilesBitDepth)
{
	std::unique_ptr<CSound> original=makeSound();
	{
		CSoundLocker sl(original.get(),true);
		const int bits=24;
		original->getGeneralDataAccesser<int>("libav sample bits").write(&bits,1);
	}
	const string filename=dir+"/deep.wav";
	save(original.get(),filename);
	std::unique_ptr<CSound> loaded=load(filename);
	ASSERT_TRUE(loaded->containsGeneralDataPool("libav sample bits"));
	EXPECT_EQ(loaded->getGeneralDataAccesser<int>("libav sample bits")[0],24);
}

// --- the native .rez format --------------------------------------------

class RezRoundTrip : public TranslatorTest, public ::testing::WithParamInterface<AudioEncodingTypes> {};

// .rez files go through the endian functions and convert_sample() for each audio encoding
TEST_P(RezRoundTrip, AudioCuesAndNotes)
{
	const AudioEncodingTypes encoding=GetParam();
	std::unique_ptr<CSound> original=makeSound();
	{
		CSoundLocker sl(original.get(),true);
		const AFrontendHooks::RezSaveParameters parameters={encoding};
		original->getGeneralDataAccesser<AFrontendHooks::RezSaveParameters>("RezSaveParameters").write(&parameters,1);
	}
	const string filename=dir+"/out.rez";
	const ASoundTranslator *translator=ASoundTranslator::findTranslator(filename,true,false);
	ASSERT_TRUE(translator->saveSound(filename,original.get(),false)); // false: read the encoding from the sound each time
	std::unique_ptr<CSound> loaded=load(filename);

	EXPECT_EQ(loaded->getLength(),length);
	EXPECT_EQ(loaded->getSampleRate(),rate);
	ASSERT_EQ(loaded->getChannelCount(),2u);
	EXPECT_EQ(loaded->getGeneralDataAccesser<AFrontendHooks::RezSaveParameters>("RezSaveParameters")[0].audioEncodingType,encoding);

	const double tolerance= encoding==aetPCMSigned8BitInteger ? 0.05 : encoding==aetPCMSigned16BitInteger ? 1e-3 : 1e-5;
	for(unsigned c=0;c<2;c++)
		EXPECT_LT(relativeError(loaded.get(),c),tolerance) << "channel " << c;

	const std::vector<Cue> want=cuesOf(original.get()),got=cuesOf(loaded.get());
	ASSERT_EQ(got.size(),want.size());
	for(size_t t=0;t<want.size();t++)
	{
		EXPECT_EQ(got[t].name,want[t].name);
		EXPECT_EQ(got[t].time,want[t].time);
		EXPECT_EQ(got[t].isAnchored,want[t].isAnchored);
	}
	EXPECT_EQ(loaded->getUserNotes(),original->getUserNotes());
}

INSTANTIATE_TEST_SUITE_P(Encodings,RezRoundTrip,::testing::Values(aetPCMSigned16BitInteger,aetPCM32BitFloat,aetPCMSigned8BitInteger,aetPCMSigned24BitInteger,aetPCMSigned32BitInteger),
	[](const ::testing::TestParamInfo<AudioEncodingTypes> &testInfo){
		switch(testInfo.param)
		{
		case aetPCMSigned16BitInteger: return string("int16");
		case aetPCM32BitFloat: return string("float");
		case aetPCMSigned8BitInteger: return string("int8");
		case aetPCMSigned24BitInteger: return string("int24");
		case aetPCMSigned32BitInteger: return string("int32");
		}
		return string("unknown");
	});

// --- files saved by ReZound before it used FFmpeg -----------------------

TEST_F(TranslatorTest, LoadsWavSavedThroughLibaudiofile)
{
	// libaudiofile puts the 'cue ' chunk before 'fmt ', where FFmpeg ignores it
	std::unique_ptr<CSound> loaded=load(copyFixture("old_libaudiofile.wav"));
	EXPECT_EQ(loaded->getLength(),length);
	EXPECT_EQ(loaded->getChannelCount(),2u);
	const std::vector<Cue> cues=cuesOf(loaded.get());
	ASSERT_EQ(cues.size(),2u);
	EXPECT_EQ(cues[0].name,"verse"); EXPECT_EQ(cues[0].time,11025); EXPECT_TRUE(cues[0].isAnchored);
	EXPECT_EQ(cues[1].name,"chorus"); EXPECT_EQ(cues[1].time,33075); EXPECT_FALSE(cues[1].isAnchored);
	EXPECT_EQ(loaded->getUserNotes(),"these are the user notes");
	EXPECT_LT(relativeError(loaded.get(),0),1e-3);
}

TEST_F(TranslatorTest, LoadsOggSavedThroughLibvorbis)
{
	// the user notes lines were saved as comments, some without a '=', which FFmpeg drops
	std::unique_ptr<CSound> loaded=load(copyFixture("old_libvorbis.ogg"));
	// FFmpeg decodes 128 fewer samples at the end of this file than libvorbis does
	EXPECT_NEAR((double)loaded->getLength(),(double)length,256.0);
	const std::vector<Cue> cues=cuesOf(loaded.get());
	ASSERT_EQ(cues.size(),2u);
	EXPECT_EQ(cues[0].name,"verse"); EXPECT_EQ(cues[0].time,11025); EXPECT_TRUE(cues[0].isAnchored);
	EXPECT_EQ(cues[1].name,"chorus"); EXPECT_EQ(cues[1].time,33075); EXPECT_FALSE(cues[1].isAnchored);
	EXPECT_EQ(loaded->getUserNotes(),"these are the user notes\nTITLE=old ogg");
}

// Writes data/old_tpoolfile.rez, a .rez file saved by the pool file code as it was while it was
// still the template TPoolFile<sample_pos_t,uint64_t>, so later changes can be checked against it.
// Disabled so it doesn't overwrite the fixture; to regenerate it (only if the format is meant to change):
//   test_backend --gtest_also_run_disabled_tests --gtest_filter='*WriteRezFixture*'
TEST_F(TranslatorTest, DISABLED_WriteRezFixture)
{
	std::unique_ptr<CSound> original=makeSound();
	{
		CSoundLocker sl(original.get(),true);
		const AFrontendHooks::RezSaveParameters parameters={aetPCMSigned16BitInteger};
		original->getGeneralDataAccesser<AFrontendHooks::RezSaveParameters>("RezSaveParameters").write(&parameters,1);
	}
	const string filename=string(TEST_DATA_DIR)+"/old_tpoolfile.rez";
	unlink(filename.c_str());
	ASSERT_TRUE(ASoundTranslator::findTranslator(filename,true,false)->saveSound(filename,original.get(),false));
}

TEST_F(TranslatorTest, LoadsRezSavedByTheTemplatedPoolFile)
{
	std::unique_ptr<CSound> loaded=load(copyFixture("old_tpoolfile.rez"));
	EXPECT_EQ(loaded->getLength(),length);
	EXPECT_EQ(loaded->getSampleRate(),rate);
	ASSERT_EQ(loaded->getChannelCount(),2u);
	EXPECT_EQ(loaded->getGeneralDataAccesser<AFrontendHooks::RezSaveParameters>("RezSaveParameters")[0].audioEncodingType,aetPCMSigned16BitInteger);
	const std::vector<Cue> cues=cuesOf(loaded.get());
	ASSERT_EQ(cues.size(),2u);
	EXPECT_EQ(cues[0].name,"verse"); EXPECT_EQ(cues[0].time,11025); EXPECT_TRUE(cues[0].isAnchored);
	EXPECT_EQ(cues[1].name,"chorus; part 2"); EXPECT_EQ(cues[1].time,33075); EXPECT_FALSE(cues[1].isAnchored);
	EXPECT_EQ(loaded->getUserNotes(),"these are the user notes\nsecond line");
	for(unsigned c=0;c<2;c++)
		EXPECT_LT(relativeError(loaded.get(),c),1e-3) << "channel " << c;
}

// --- raw PCM --------------------------------------------------------------

TEST_F(TranslatorTest, RawRoundTripsEverySampleFormat)
{
	using P = AFrontendHooks::RawParameters;
	const P::SampleFormats formats[]={P::f8BitSignedPCM,P::f8BitUnsignedPCM,P::f16BitSignedPCM,P::f16BitUnsignedPCM,P::f24BitSignedPCM,P::f24BitUnsignedPCM,P::f32BitSignedPCM,P::f32BitUnsignedPCM,P::f32BitFloatPCM,P::f64BitFloatPCM};
	std::unique_ptr<CSound> original=makeSound();
	for(const P::SampleFormats f : formats)
	{
		for(int endian=0;endian<2;endian++)
		{
			P parameters;
			parameters.channelCount=2;
			parameters.sampleRate=rate;
			parameters.sampleFormat=f;
			parameters.endian=endian==0 ? P::eBigEndian : P::eLittleEndian;
			parameters.dataOffset=0;
			parameters.dataLength=0;

			const string filename=dir+"/out"+istring((int)f)+"_"+istring(endian)+".raw";
			{
				CSoundLocker sl(original.get(),false);
				ASSERT_TRUE(CrawSoundTranslator::saveRaw(filename,original.get(),0,length,parameters));
			}
			std::unique_ptr<CSound> loaded(new CSound);
			{
				CSoundLocker sl(loaded.get(),true);
				ASSERT_TRUE(CrawSoundTranslator::loadRaw(filename,loaded.get(),parameters));
			}
			ASSERT_EQ(loaded->getLength(),length);
			const bool eightBit=f==P::f8BitSignedPCM || f==P::f8BitUnsignedPCM;
			for(unsigned c=0;c<2;c++)
				EXPECT_LT(relativeError(loaded.get(),c),eightBit ? 0.02 : 1e-6) << "format "<<(int)f<<" endian "<<endian<<" channel "<<c;
		}
	}
}

TEST_F(TranslatorTest, RawHonorsOffsetAndLength)
{
	using P = AFrontendHooks::RawParameters;
	std::unique_ptr<CSound> original=makeSound();
	P parameters;
	parameters.channelCount=2;
	parameters.sampleRate=rate;
	parameters.sampleFormat=P::f16BitSignedPCM;
	parameters.endian=P::eLittleEndian;
	parameters.dataOffset=0;
	parameters.dataLength=0;
	const string filename=dir+"/offset.raw";
	{
		CSoundLocker sl(original.get(),false);
		ASSERT_TRUE(CrawSoundTranslator::saveRaw(filename,original.get(),0,length,parameters));
	}

	parameters.dataOffset=4*100; // skip 100 frames
	parameters.dataLength=1000;
	std::unique_ptr<CSound> loaded(new CSound);
	{
		CSoundLocker sl(loaded.get(),true);
		ASSERT_TRUE(CrawSoundTranslator::loadRaw(filename,loaded.get(),parameters));
	}
	ASSERT_EQ(loaded->getLength(),1000);
	CSoundLocker sl(loaded.get(),false);
	const CRezPoolAccesser a=loaded->getAudio(0);
	for(sample_pos_t t=0;t<1000;t++)
		ASSERT_NEAR(fromSample(a[t]),signal(0,t+100),1e-6) << t;
}

} // namespace

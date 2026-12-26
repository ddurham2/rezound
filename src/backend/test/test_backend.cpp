#include "gtest/gtest.h"

#include <unistd.h>
#include <stdlib.h>

#include <atomic>
#include <filesystem>
#include <memory>
#include <thread>
#include <vector>

#include "../CSound.h"
#include "../ASoundPlayer.h"
#include "../CSoundPlayerChannel.h"
#include "../CActionSound.h"
#include "../settings.h"
#include "../AStatusComm.h"
#include "../Effects/CChangeAmplitudeEffect.h"
#include "../Effects/CDelayEffect.h"
#include "../Remaster/CCompressorAction.h"
#include "../Edits/CCopyCutDeleteEdit.h"
#include "../Edits/CInsertSilenceEdit.h"
#include "../Edits/CCueAction.h"
#include <chrono>
#include "../../misc/CPath.h"


namespace {

// the backend reports progress and errors through gStatusComm; tests discard it all
class NullStatusComm : public AStatusComm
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
} nullStatusComm;

// A sound player with no device.  When started, a thread pulls mixed audio
// from the channels the way a device callback would.
class TestSoundPlayer : public ASoundPlayer
{
public:
	TestSoundPlayer() { devices[0].channelCount=2; devices[0].sampleRate=44100; }
	~TestSoundPlayer() override { stopMixing(); ASoundPlayer::deinitialize(); }

	bool isInitialized() const override { return true; }
	void aboutToRecord() override {}
	void doneRecording() override {}

	void startMixing()
	{
		running=true;
		mixer=std::thread([this]{
			std::vector<sample_t> buffer(1024*devices[0].channelCount);
			while(running)
				mixSoundPlayerChannels(devices[0].channelCount,buffer.data(),1024);
		});
	}

	void stopMixing()
	{
		running=false;
		if(mixer.joinable())
			mixer.join();
	}

private:
	std::atomic<bool> running{false};
	std::thread mixer;
};

// creates a working directory for pool files and removes it afterwards
class BackendTest : public ::testing::Test
{
protected:
	void SetUp() override
	{
		char tmpl[]="/tmp/rezound-test-XXXXXX";
		ASSERT_NE(mkdtemp(tmpl),nullptr);
		workDir=tmpl;
		gFallbackWorkDir=workDir;
		gPrimaryWorkDir="";
		gStatusComm=&nullStatusComm;

		player.reset(new TestSoundPlayer);
		player->initialize();
	}

	void TearDown() override
	{
		player.reset();
		std::error_code ec; std::filesystem::remove_all(workDir,ec);
	}

	// a 2-channel sound whose samples vary so every peak chunk is distinct
	CSound *makeSound(sample_pos_t length)
	{
		auto *sound=new CSound(workDir+"/test.wav",44100,2,length);
		CSoundLocker sl(sound,false);
		for(unsigned c=0;c<sound->getChannelCount();c++)
		{
			CRezPoolAccesser a=sound->getAudio(c);
			for(sample_pos_t t=0;t<length;t++)
				a[t]=(sample_t)(((t*7919+c*104729)%2001)-1000)/1000.0f*MAX_SAMPLE/2;
		}
		sound->invalidateAllPeakData();
		return sound;
	}

	static std::vector<sample_t> snapshot(CSound *sound,unsigned channel)
	{
		CSoundLocker sl(sound,false);
		const CRezPoolAccesser a=sound->getAudio(channel);
		std::vector<sample_t> v(a.getSize());
		for(sample_pos_t t=0;t<a.getSize();t++)
			v[t]=a[t];
		return v;
	}

	// every full 500-sample peak chunk starting in [from,to) must match the audio it summarizes
	static void expectPeaksMatchAudio(CSound *sound,sample_pos_t from=0,sample_pos_t to=MAX_LENGTH)
	{
		const sample_pos_t chunk=500; // PEAK_CHUNK_SIZE
		CSoundLocker sl(sound,false);
		for(unsigned c=0;c<sound->getChannelCount();c++)
		{
			const CRezPoolAccesser a=sound->getAudio(c);
			size_t bad=0,total=0;
			sample_pos_t firstBad=0,lastBad=0;
			for(sample_pos_t start=from/chunk*chunk;start+chunk<=a.getSize() && start<to;start+=chunk)
			{
				sample_t mn=a[start],mx=a[start];
				for(sample_pos_t t=start+1;t<start+chunk;t++)
				{
					mn=min(mn,a[t]);
					mx=max(mx,a[t]);
				}
				const RPeakChunk p=sound->getPeakData(c,start,start+chunk,a);
				total++;
				if(p.min!=mn || p.max!=mx)
				{
					if(bad++==0)
						firstBad=start;
					lastBad=start;
				}
			}
			EXPECT_EQ(bad,0u) << "channel "<<c<<": "<<bad<<" of "<<total<<" peak chunks are stale, first at sample "<<firstBad<<", last at sample "<<lastBad;
		}
	}

	void editAndUndoRepeatedly(bool playing);
	void unalignedEditThenUndo(bool isDelete);

	std::string workDir;
	std::unique_ptr<TestSoundPlayer> player;
};

CChangeAmplitudeEffect *makeGain(const AActionFactory *factory,const CActionSound *as,double gain)
{
	CGraphParamValueNodeList g;
	g.push_back(CGraphParamValueNode(0.0,gain));
	g.push_back(CGraphParamValueNode(1.0,gain));
	return new CChangeAmplitudeEffect(factory,as,g);
}

} // namespace



TEST_F(BackendTest, undo_restores_audio_exactly)
{
	std::unique_ptr<CSound> sound(makeSound(100000));
	std::unique_ptr<CSoundPlayerChannel> channel(player->newSoundPlayerChannel(sound.get()));
	channel->setStartPosition(12345);
	channel->setStopPosition(67890);

	const auto before0=snapshot(sound.get(),0);
	const auto before1=snapshot(sound.get(),1);

	CSimpleGainEffectFactory factory(nullptr,nullptr);
	CActionSound as(channel.get(),cetNone);
	std::unique_ptr<AAction> action(makeGain(&factory,&as,0.5));
	ASSERT_TRUE(action->doAction(channel.get(),true,true,false));
	ASSERT_NE(snapshot(sound.get(),0),before0);

	action->undoAction(channel.get());
	EXPECT_EQ(snapshot(sound.get(),0),before0);
	EXPECT_EQ(snapshot(sound.get(),1),before1);
}

TEST_F(BackendTest, peak_data_is_correct_after_undo)
{
	std::unique_ptr<CSound> sound(makeSound(100000));
	std::unique_ptr<CSoundPlayerChannel> channel(player->newSoundPlayerChannel(sound.get()));
	channel->setStartPosition(12345);
	channel->setStopPosition(67890);

	// compute (and cache) all peak chunks for the original audio
	expectPeaksMatchAudio(sound.get());

	CSimpleGainEffectFactory factory(nullptr,nullptr);
	CActionSound as(channel.get(),cetNone);
	std::unique_ptr<AAction> action(makeGain(&factory,&as,0.5));
	ASSERT_TRUE(action->doAction(channel.get(),true,true,false));
	expectPeaksMatchAudio(sound.get());

	action->undoAction(channel.get());
	expectPeaksMatchAudio(sound.get());
}

// sounds made with the constructor used by New, Paste as New and Record once left adjustCuesOnSpaceChanges uninitialized
TEST_F(BackendTest, cues_follow_inserted_and_removed_space_in_a_new_sound)
{
	std::unique_ptr<CSound> sound(makeSound(10000));
	CSoundLocker sl(sound.get(),true);
	sound->addCue("a",4000,false);
	sound->addSpace(1000,500);
	EXPECT_EQ(sound->getCueTime(0),4500);
	sound->removeSpace(0,2000);
	EXPECT_EQ(sound->getCueTime(0),2500);
}

// one tap with no feedback adds a delayed, scaled copy; undo restores the original
TEST_F(BackendTest, delay_effect_adds_an_echo)
{
	std::unique_ptr<CSound> sound(makeSound(100000));
	std::unique_ptr<CSoundPlayerChannel> channel(player->newSoundPlayerChannel(sound.get()));
	const sample_pos_t start=12345,stop=67890;
	channel->setStartPosition(start);
	channel->setStopPosition(stop);
	const auto before0=snapshot(sound.get(),0);
	const auto before1=snapshot(sound.get(),1);

	CSimpleDelayEffectFactory factory(nullptr,nullptr);
	CActionSound as(channel.get(),cetNone);
	float times[]={10}; // ms: 441 samples at 44100Hz
	float gains[]={0.5};
	float feedbacks[]={0};
	std::unique_ptr<AAction> action(new CDelayEffect(&factory,&as,1,times,gains,feedbacks));
	ASSERT_TRUE(action->doAction(channel.get(),true,true,false));

	const sample_pos_t delay=441;
	const double tolerance=std::is_floating_point_v<sample_t> ? 1e-5 : 1.0;
	for(unsigned c=0;c<2;c++)
	{
		const auto &before= c==0 ? before0 : before1;
		const auto after=snapshot(sound.get(),c);
		for(sample_pos_t t=start;t<start+delay;t++)
			ASSERT_EQ(after[t],before[t]) << "channel "<<c<<" sample "<<t;
		for(sample_pos_t t=start+delay;t<=stop;t++)
			ASSERT_NEAR(after[t],ClipSample(before[t]+before[t-delay]*0.5),tolerance) << "channel "<<c<<" sample "<<t;
		EXPECT_EQ(after[stop+1],before[stop+1]);
	}
	expectPeaksMatchAudio(sound.get());

	action->undoAction(channel.get());
	EXPECT_EQ(snapshot(sound.get(),0),before0);
	EXPECT_EQ(snapshot(sound.get(),1),before1);
}

// the compressor with linked channels once refreshed the peaks of the wrong channel when not all were selected
TEST_F(BackendTest, compressor_on_one_channel_keeps_peak_data_correct)
{
	std::unique_ptr<CSound> sound(makeSound(100000));
	std::unique_ptr<CSoundPlayerChannel> channel(player->newSoundPlayerChannel(sound.get()));
	channel->setStartPosition(12345);
	channel->setStopPosition(67890);
	expectPeaksMatchAudio(sound.get()); // compute and cache them
	const auto before0=snapshot(sound.get(),0);
	const auto before1=snapshot(sound.get(),1);

	for(const bool lookAhead : {false,true})
	{
		CCompressorActionFactory factory(nullptr,nullptr);
		CActionSound as(channel.get(),cetNone);
		as.noChannels();
		as.doChannel[1]=true;
		std::unique_ptr<AAction> action(new CCompressorAction(&factory,&as,10,-20,4,5,50,1,1,true,lookAhead));
		ASSERT_TRUE(action->doAction(channel.get(),true,true,false));
		EXPECT_EQ(snapshot(sound.get(),0),before0);
		EXPECT_NE(snapshot(sound.get(),1),before1);
		expectPeaksMatchAudio(sound.get());

		action->undoAction(channel.get());
		EXPECT_EQ(snapshot(sound.get(),1),before1);
		expectPeaksMatchAudio(sound.get());
	}

	// without undo the action marks the changed peaks itself
	CCompressorActionFactory factory(nullptr,nullptr);
	CActionSound as(channel.get(),cetNone);
	as.noChannels();
	as.doChannel[1]=true;
	std::unique_ptr<AAction> action(new CCompressorAction(&factory,&as,10,-20,4,5,50,1,1,true,false));
	ASSERT_TRUE(action->doAction(channel.get(),false,true,false));
	EXPECT_EQ(snapshot(sound.get(),0),before0);
	EXPECT_NE(snapshot(sound.get(),1),before1);
	expectPeaksMatchAudio(sound.get());
}

// Deletes and inserts whose lengths are not multiples of the peak chunk size shift later audio
// relative to the peak chunk boundaries.  By design (see CSound::dirtyPeakChunksAfterSpaceChange)
// only the chunks around an edit are recalculated, so chunks further right drift slightly until the
// edit is undone.  The chunks around the edit must be exact, and all chunks after undoing it.
// (Not tested: when a second edit lands in the drifted area before the first is undone, the few
// chunks recalculated around it are left slightly off after both are undone; that is accepted.)
void BackendTest::unalignedEditThenUndo(bool isDelete)
{
	std::unique_ptr<CSound> sound(makeSound(100000));
	std::unique_ptr<CSoundPlayerChannel> channel(player->newSoundPlayerChannel(sound.get()));
	expectPeaksMatchAudio(sound.get());

	CDeleteEditFactory deleteFactory(nullptr);
	CInsertSilenceEditFactory insertFactory(nullptr,nullptr);
	const sample_pos_t where=30001;
	std::unique_ptr<AAction> action;
	if(isDelete)
	{
		channel->setStartPosition(where);
		channel->setStopPosition(where+776); // deletes 777 samples
		CActionSound as(channel.get(),cetNone);
		action.reset(new CCopyCutDeleteEdit(&deleteFactory,&as,CCopyCutDeleteEdit::ccdtDelete));
	}
	else
	{
		channel->setStartPosition(where);
		channel->setStopPosition(where);
		CActionSound as(channel.get(),cetNone);
		action.reset(new CInsertSilenceEdit(&insertFactory,&as,333.0/44100.0)); // inserts 333 samples
	}
	ASSERT_TRUE(action->doAction(channel.get(),true,true,false));
	{
		SCOPED_TRACE("around the edit");
		// the chunks overlapping the edit plus the one after it
		const sample_pos_t editedLength=isDelete ? 0 : 333;
		expectPeaksMatchAudio(sound.get(),where-1000,(where+editedLength)/500*500+1000);
	}

	action->undoAction(channel.get());
	{
		SCOPED_TRACE("after undo");
		expectPeaksMatchAudio(sound.get());
	}
}

TEST_F(BackendTest, peak_data_after_unaligned_delete_and_undo)
{
	unalignedEditThenUndo(true);
}

TEST_F(BackendTest, peak_data_after_unaligned_insert_and_undo)
{
	unalignedEditThenUndo(false);
}

// Edits and undoes repeatedly while the sound plays (prebuffer thread plus a
// mixer thread standing in for the audio device).  A watchdog fails the test
// if any single step stalls, which is how a deadlock shows up.
void BackendTest::editAndUndoRepeatedly(bool playing)
{
	const int iterations=getenv("REZOUND_STRESS_ITERATIONS") ? atoi(getenv("REZOUND_STRESS_ITERATIONS")) : 200;

	std::unique_ptr<CSound> sound(makeSound(200000));
	std::unique_ptr<CSoundPlayerChannel> channel(player->newSoundPlayerChannel(sound.get()));
	const auto original0=snapshot(sound.get(),0);

	if(playing)
	{
		player->startMixing();
		channel->play(0,CSoundPlayerChannel::ltLoopNormal,false);
	}

	std::atomic<int> step{0};
	std::atomic<bool> finished{false};
	std::thread watchdog([&]{
		int last=-1,stalledSeconds=0;
		while(!finished)
		{
			std::this_thread::sleep_for(std::chrono::seconds(1));
			stalledSeconds= (step==last) ? stalledSeconds+1 : 0;
			last=step;
			if(stalledSeconds>=20)
			{
				fprintf(stderr,"DEADLOCK: no progress for 20s at step %d\n",(int)step);
				abort();
			}
		}
	});

	CSimpleGainEffectFactory gainFactory(nullptr,nullptr);
	CDeleteEditFactory deleteFactory(nullptr);
	CAddCueActionFactory addCueFactory(nullptr);
	CRemoveCueActionFactory removeCueFactory;

	for(int i=0;i<iterations;i++)
	{
		const sample_pos_t start=(i*7919)%150000;
		channel->setStartPosition(start);
		channel->setStopPosition(start+1+(i*104729)%40000);

		{ // gain + undo
			CActionSound as(channel.get(),cetNone);
			std::unique_ptr<AAction> a(makeGain(&gainFactory,&as,0.5));
			ASSERT_TRUE(a->doAction(channel.get(),true,true,false));
			step++;
			a->undoAction(channel.get());
			step++;
		}
		{ // add a cue, then remove it
			CActionSound as(channel.get(),cetNone);
			std::unique_ptr<AAction> add(new CAddCueAction(&addCueFactory,&as,"c"+istring(i),start,false));
			ASSERT_TRUE(add->doAction(channel.get(),true,true,false));
			step++;
			size_t index;
			ASSERT_TRUE(sound->containsCue("c"+istring(i),index));
			CActionSound as2(channel.get(),cetNone);
			std::unique_ptr<AAction> remove(new CRemoveCueAction(&removeCueFactory,&as2,index));
			ASSERT_TRUE(remove->doAction(channel.get(),true,true,false));
			step++;
		}
		{ // delete + undo
			CActionSound as(channel.get(),cetNone);
			std::unique_ptr<AAction> a(new CCopyCutDeleteEdit(&deleteFactory,&as,CCopyCutDeleteEdit::ccdtDelete));
			ASSERT_TRUE(a->doAction(channel.get(),true,true,false));
			step++;
			a->undoAction(channel.get());
			step++;
		}
	}

	channel->stop();
	player->stopMixing();
	finished=true;
	watchdog.join();

	EXPECT_EQ(sound->getCueCount(),0u);
	const auto after0=snapshot(sound.get(),0);
	ASSERT_EQ(after0.size(),original0.size());
	size_t differ=0,first=0,last=0;
	for(size_t t=0;t<after0.size();t++)
		if(after0[t]!=original0[t])
		{
			if(differ++==0)
				first=t;
			last=t;
		}
	EXPECT_EQ(differ,0u) << differ<<" samples differ from the original after undoing every edit, from sample "<<first<<" to "<<last;
}

TEST_F(BackendTest, edit_and_undo_without_playing)
{
	editAndUndoRepeatedly(false);
}

TEST_F(BackendTest, edit_and_undo_while_playing)
{
	editAndUndoRepeatedly(true);
}

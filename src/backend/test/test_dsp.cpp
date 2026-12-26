#include "gtest/gtest.h"

#include <numbers>
#include <cmath>
#include <cstring>
#include <vector>

#include "../DSP/Delay.h"
#include "../DSP/Convolver.h"
#include "../DSP/Quantizer.h"
#include "../DSP/LevelDetector.h"
#include "../DSP/Compressor.h"
#include "../DSP/TPitchChanger.h"

namespace {

// --- TDSPDelay ----------------------------------------------------------

// Interpolated reads of a sine through the delay line must stay accurate no matter how long the
// delay line has been running.  putPos is set directly to simulate a long selection: the flange
// effect used to degrade audibly after about 6 minutes (2^24 samples) because the read position
// was computed in float.
TEST(DSPDelay, fractional_delay_stays_accurate_after_long_running)
{
	for(size_t startPos : {(size_t)0,(size_t)1<<26,(size_t)3000000000u})
	{
		TDSPDelay<float> d(100);
		d.putPos+=startPos;
		const double f=0.01; // cycles per sample
		const float delay=37.3f;
		double worst=0;
		for(long n=0;n<5000;n++)
		{
			const float out=d.getSample(delay); // called before putSample, so the actual delay is delay+1
			d.putSample((float)sin(2*std::numbers::pi*f*n));
			if(n>200)
				worst=std::max(worst,fabs(out-sin(2*std::numbers::pi*f*(n-1-delay))));
		}
		EXPECT_LT(worst,0.002) << "after " << startPos << " samples";
	}
}

TEST(DSPDelay, fractional_read_at_whole_delay_matches_integer_read)
{
	TDSPDelay<float> d(10);
	for(int i=1;i<=10;i++)
		d.putSample((float)i);
	for(unsigned t=0;t<10;t++)
		EXPECT_EQ(d.getSample((float)t),d.getSample(t)) << t;
	EXPECT_FLOAT_EQ(d.getSample(2.25f),0.75f*8+0.25f*7); // between 3 and 2 samples ago
}

// --- TSimpleConvolver ---------------------------------------------------

TEST(DSPConvolver, simple_convolver_matches_direct_convolution)
{
	{
		const float k[2]={0,1}; // a one-sample delay
		TSimpleConvolver<float,float> c(k,2);
		const float expect[5]={0,1,2,3,4};
		for(int i=1;i<=5;i++)
			EXPECT_EQ(c.processSample((float)i),expect[i-1]) << "sample " << i;
	}

	const float k[4]={0.5f,-0.25f,0.125f,2.0f};
	std::vector<float> x;
	for(int i=0;i<50;i++)
		x.push_back((float)((i*37)%11)-5);
	TSimpleConvolver<float,float> c(k,4);
	for(size_t n=0;n<x.size();n++)
	{
		float expect=0;
		for(size_t t=0;t<4 && t<=n;t++)
			expect+=k[t]*x[n-t];
		EXPECT_FLOAT_EQ(c.processSample(x[n]),expect) << "sample " << n;
	}
}

// --- TDSPQuantizer ------------------------------------------------------

TEST(DSPQuantizer, rounds_to_nearest_level_symmetrically)
{
	TDSPQuantizer<float,1> q(4); // levels -1,-0.75,...,0,...,0.75,1
	EXPECT_EQ(q.processSample(0.01f),0.0f);
	EXPECT_EQ(q.processSample(-0.01f),0.0f);
	EXPECT_EQ(q.processSample(0.13f),0.25f);
	EXPECT_EQ(q.processSample(0.99f),1.0f);
	EXPECT_EQ(q.processSample(-0.99f),-1.0f);
	for(float x=-1.0f;x<=1.0f;x+=0.0137f)
	{
		EXPECT_EQ(q.processSample(-x),-q.processSample(x)) << x;
		EXPECT_LE(fabs(q.processSample(x)-x),0.125f+1e-6f) << x; // within half a level
	}
}

// --- CDSPRMSLevelDetector -----------------------------------------------

TEST(DSPLevelDetector, rms_level_is_never_nan)
{
	CDSPRMSLevelDetector r(10);
	// the running sum of squares can drift slightly below zero from rounding error
	r.sumOfSquaredSamples=-1e-12;
	EXPECT_FALSE(std::isnan(r.readCurrentLevel()));
	EXPECT_EQ(r.readCurrentLevel(),0.0f);
}

// --- CDSPCompressor -----------------------------------------------------

static float sine(int i,float amp) { return amp*(float)sin(i*0.05); }

// The compressor only reduces gain.  After a loud passage, quiet audio during the release time
// used to be boosted (by up to +23dB) because the gain formula was applied below the threshold.
TEST(DSPCompressor, never_boosts_quiet_audio_during_release)
{
	CDSPCompressor c(441,0.25f,4.0f,441,44100); // window 10ms, threshold 0.25, 4:1, attack 10ms, release 1s
	for(int i=0;i<44100;i++)
		c.processSample(sine(i,0.9f),sine(i,0.9f)); // loud
	for(int i=0;i<44100;i++)
	{
		const float in=sine(i,0.01f);
		const float out=c.processSample(in,in);
		ASSERT_TRUE(std::isfinite(out)) << i;
		ASSERT_LE(fabs(out),fabs(in)*1.0001f+1e-9f) << "sample " << i;
	}
}

#if defined(SAMPLE_TYPE_FLOAT) // these use levels in [-1,1]; in int16 builds the compressor works on integer samples
TEST(DSPCompressor, compresses_loud_audio)
{
	CDSPCompressor c(441,0.25f,4.0f,441,44100);
	float peak=0; // over the last part, after the attack
	for(int i=0;i<44100;i++)
	{
		const float out=c.processSample(sine(i,0.9f),sine(i,0.9f));
		if(i>40000)
			peak=std::max(peak,(float)fabs(out));
	}
	EXPECT_LT(peak,0.8f);
	EXPECT_GT(peak,0.25f);
}

TEST(DSPCompressor, frame_version_never_boosts_or_produces_nan)
{
	CDSPCompressor c(441,0.0f,4.0f,441,44100); // threshold 0: level can equal threshold at 0
	float frame[2],level[2];
	for(int i=0;i<44100;i++)
	{
		frame[0]=frame[1]=level[0]=level[1]=sine(i,0.9f);
		c.processSampleFrame(frame,level,2);
	}
	for(int i=0;i<2000;i++)
	{
		frame[0]=frame[1]=level[0]=level[1]=0.0f; // silence: level 0, threshold 0
		c.processSampleFrame(frame,level,2);
		ASSERT_TRUE(std::isfinite(frame[0])) << i;
	}
}
#endif

// --- TPitchChanger ------------------------------------------------------

#ifdef HAVE_LIBSOUNDTOUCH
// srcOffset must select where reading starts: processing src from offset 1000 must give exactly
// what processing a copy of src that starts at that point gives.
TEST(DSPPitchChanger, reads_from_src_offset)
{
	std::vector<sample_t> src(20000);
	for(size_t i=0;i<src.size();i++)
		src[i]=(sample_t)(0.5*sin(i*0.01)*sin(i*0.0003));
	const sample_pos_t offset=1000,length=8000;
	std::vector<sample_t> shifted(src.begin()+offset,src.end());

	TPitchChanger<const sample_t *> a(src.data(),offset,length,3.0f,44100);
	TPitchChanger<const sample_t *> b(shifted.data(),0,length,3.0f,44100);
	for(sample_pos_t t=0;t<length;t++)
		ASSERT_EQ(a.getSample(),b.getSample()) << "sample " << t;
}
#endif

} // namespace

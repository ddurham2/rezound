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
#include "../DSP/NoiseReduction.h"
#include "../DSP/SpectrumAnalyzer.h"

#include <random>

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

#ifdef HAVE_FFTW
// --- spectrum analyzer ---------------------------------------------------

// A sine reads its amplitude in its bin, wherever it falls between two bins (within the window's scalloping loss), and
// frequencies away from it are far down.  (This once used the inverse transform, which read a steady tone's level as
// going up and down with its phase.)
TEST(DSPSpectrumAnalyzer, a_sine_reads_its_amplitude)
{
	const unsigned sampleRate=44100;
	EXPECT_EQ(CSpectrumAnalyzer::windowSizeFor(44100),8192u);
	EXPECT_EQ(CSpectrumAnalyzer::windowSizeFor(48000),8192u);
	EXPECT_EQ(CSpectrumAnalyzer::windowSizeFor(96000),16384u);

	CSpectrumAnalyzer a(CSpectrumAnalyzer::windowSizeFor(sampleRate));
	const size_t N=a.windowSize();
	const double binHz=(double)sampleRate/N;
	for(double frequency : {1000.0,1000.0+binHz/2,5000.0+binHz/4})
	{
		for(double phase : {0.0,0.7,1.9})
		{
			for(size_t t=0;t<N;t++)
				a.input()[t]=0.5*sin(2*std::numbers::pi*frequency*t/sampleRate+phase);
			const std::vector<float> &v=a.analyze();
			ASSERT_EQ(v.size(),N/2+1);

			size_t loudest=0;
			for(size_t k=1;k<v.size();k++)
				if(v[k]>v[loudest])
					loudest=k;
			EXPECT_NEAR(loudest*binHz,frequency,binHz) << frequency << " Hz";
			const double dB=20*log10(v[loudest]);
			EXPECT_GT(dB,-6.02-1.0) << frequency << " Hz, phase " << phase;
			EXPECT_LT(dB,-6.02+0.01) << frequency << " Hz, phase " << phase;

			// an octave away it is lost in the window's side lobes, over 90 dB down
			EXPECT_LT(20*log10(v[(size_t)(frequency*2/binHz)]+1e-12),dB-90) << frequency << " Hz";
		}
	}

	// DC reads its level in bin 0
	for(size_t t=0;t<N;t++)
		a.input()[t]=0.25;
	EXPECT_NEAR(a.analyze()[0],0.25,1e-6);
}

// --- noise reduction -----------------------------------------------------

static std::vector<float> makeNoise(size_t n,unsigned seed,float level)
{
	std::mt19937 gen(seed);
	std::normal_distribution<float> d(0.0f,level);
	std::vector<float> v(n);
	for(float &x : v)
		x=d(gen);
	return v;
}

static std::vector<float> profileOf(const std::vector<float> &noise)
{
	CNoiseProfiler p;
	p.beginChannel();
	for(float x : noise)
		p.writeSample(x);
	return p.getProfile();
}

static std::vector<float> reduce(const std::vector<float> &in,const std::vector<float> &profile,bool residue,int freqSmoothingBands=6)
{
	CNoiseReducer r(profile,44100,12.0f,6.0f,freqSmoothingBands,residue);
	std::vector<float> out;
	for(float x : in)
	{
		r.writeSample(x);
		while(r.available()>0)
			out.push_back(r.readSample());
	}
	r.finish();
	while(r.available()>0)
		out.push_back(r.readSample());
	return out;
}

static double rms(const std::vector<float> &v,size_t from,size_t to)
{
	double sum=0;
	for(size_t t=from;t<to;t++)
		sum+=(double)v[t]*v[t];
	return sqrt(sum/(to-from));
}

// A profile needs at least one full analysis window of noise.
TEST(DSPNoiseReduction, profile_needs_a_full_window)
{
	EXPECT_TRUE(profileOf(makeNoise(NoiseReductionDetail::N-1,1,0.1f)).empty());
	EXPECT_EQ(profileOf(makeNoise(NoiseReductionDetail::N,1,0.1f)).size(),NoiseReductionDetail::B);
}

// The output is exactly as long as the input (for lengths that aren't a multiple of the hop size, shorter than a window, ...),
// and what is kept plus what is removed (residue) gives back the input.
TEST(DSPNoiseReduction, output_plus_residue_is_the_input)
{
	const std::vector<float> profile=profileOf(makeNoise(44100,1,0.05f));
	for(size_t len : {(size_t)1,(size_t)100,(size_t)3000,(size_t)44100,(size_t)44100*2+77})
	{
		std::vector<float> in=makeNoise(len,2,0.05f);
		for(size_t t=0;t<len;t++)
			in[t]+=0.5f*(float)sin(2*std::numbers::pi*1000.0*t/44100);

		const std::vector<float> kept=reduce(in,profile,false);
		const std::vector<float> removed=reduce(in,profile,true);
		ASSERT_EQ(kept.size(),len);
		ASSERT_EQ(removed.size(),len);
		double worst=0;
		for(size_t t=0;t<len;t++)
			worst=std::max(worst,fabs((double)kept[t]+removed[t]-in[t]));
		EXPECT_LT(worst,1e-4) << "length " << len;
	}
}

// A second of only noise followed by a tone in the same noise: the noise alone is turned down by about the
// reduction (12dB), and the tone comes through with much less of the noise around it.  Frequency smoothing is off:
// it averages the dB gains of neighboring bins, which turns down a pure tone too (by about 6dB with 6 bands).
TEST(DSPNoiseReduction, removes_noise_and_keeps_a_tone)
{
	const size_t sr=44100;
	const std::vector<float> profile=profileOf(makeNoise(sr,1,0.05f)); // a different stretch of the same kind of noise

	const std::vector<float> noise=makeNoise(sr*2,2,0.05f);
	std::vector<float> tone(sr*2,0.0f),in(sr*2);
	for(size_t t=sr;t<sr*2;t++)
		tone[t]=0.5f*(float)sin(2*std::numbers::pi*1000.0*t/sr);
	for(size_t t=0;t<sr*2;t++)
		in[t]=tone[t]+noise[t];

	const std::vector<float> out=reduce(in,profile,false,0);

	// the noise-only part (away from the edges, where the attack and release ramp)
	const double before=rms(in,sr/10,sr*8/10);
	const double after=rms(out,sr/10,sr*8/10);
	EXPECT_LT(20*log10(after/before),-10.0);

	// the tone part: the difference from the clean tone is much smaller than the noise was
	std::vector<float> errIn(sr*2),errOut(sr*2);
	for(size_t t=0;t<sr*2;t++)
	{
		errIn[t]=in[t]-tone[t];
		errOut[t]=out[t]-tone[t];
	}
	EXPECT_LT(20*log10(rms(errOut,sr*12/10,sr*19/10)/rms(errIn,sr*12/10,sr*19/10)),-6.0);
}
#endif

} // namespace

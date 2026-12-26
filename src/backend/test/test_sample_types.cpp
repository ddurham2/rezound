// Tests for the sample types in CSound_defs.h.  convert_sample() was a table of
// hand-written specializations; it is now one template.  The old table is kept
// here as the reference, and the template must give the same result for every
// value of every type the old table converted (all of them for 8, 16 and 24 bit
// integers, a dense sweep for 32 bit integers and floating point).

#include "../../../config/common.h"

#include "gtest/gtest.h"

#include <cmath>
#include <cstdint>
#include <vector>

#include "../CSound_defs.h"

namespace old_table {
// verbatim from CSound_defs.h before it became a template
// (the narrowing int16->int8 and int32->int16 conversions truncated toward zero; see NarrowingRoundsDown)
template<typename from_sample_t,typename to_sample_t> static inline const to_sample_t old_convert_sample(const from_sample_t sample);
	template<> inline const int8_t old_convert_sample<int8_t,int8_t>(const int8_t sample) { return sample; }
	template<> inline const int16_t old_convert_sample<int8_t,int16_t>(const int8_t sample) { return sample*256; }
	template<> inline const float old_convert_sample<int8_t,float>(const int8_t sample) { return ((float)sample)/127.0f; }
	template<> inline const int8_t old_convert_sample<int16_t,int8_t>(const int16_t sample) { return sample/256; }
	template<> inline const int16_t old_convert_sample<int16_t,int16_t>(const int16_t sample) { return sample; }
	template<> inline const int24_t old_convert_sample<int16_t,int24_t>(const int16_t sample) { int24_t r; r.set(sample*256); return r; }
	template<> inline const int32_t old_convert_sample<int16_t,int32_t>(const int16_t sample) { return sample*65536; }
	template<> inline const float old_convert_sample<int16_t,float>(const int16_t sample) { return (float)sample/32767.0f; }
	template<> inline const double old_convert_sample<int16_t,double>(const int16_t sample) { return (double)sample/32767.0; }
	template<> inline const int16_t old_convert_sample<int24_t,int16_t>(const int24_t sample) { return sample.get()>>8; }
	template<> inline const int24_t old_convert_sample<int24_t,int24_t>(const int24_t sample) { return sample; }
	template<> inline const float old_convert_sample<int24_t,float>(const int24_t sample) { return sample.get()/8388607.0f; }
	template<> inline const int16_t old_convert_sample<int32_t,int16_t>(const int32_t sample) { return sample/65536; }
	template<> inline const int32_t old_convert_sample<int32_t,int32_t>(const int32_t sample) { return sample; }
	template<> inline const float old_convert_sample<int32_t,float>(const int32_t sample) { return ((double)sample)/2147483647.0; }
	template<> inline const int8_t old_convert_sample<float,int8_t>(const float sample) { return (int8_t)floorf((sample>1.0f ? 1.0f : (sample<-1.0f ? -1.0f : sample))*127.0f); }
	template<> inline const int16_t old_convert_sample<float,int16_t>(const float sample) { return (int16_t)floorf((sample>1.0f ? 1.0f : (sample<-1.0f ? -1.0f : sample))*32767.0f); }
	template<> inline const int24_t old_convert_sample<float,int24_t>(const float sample) { int24_t r; r.set((int_fast32_t)floorf((sample>1.0f ? 1.0f : (sample<-1.0f ? -1.0f : sample))*8388607.0f)); return r; }
	template<> inline const int32_t old_convert_sample<float,int32_t>(const float sample) { return (int32_t) floor((double)(sample>1.0f ? 1.0f : (sample<-1.0f ? -1.0f : sample)) * 2147483647.0); }
	template<> inline const float old_convert_sample<float,float>(const float sample) { return sample; }
	template<> inline const double old_convert_sample<float,double>(const float sample) { return (double)sample; }
	template<> inline const int16_t old_convert_sample<double,int16_t>(const double sample) { return (int16_t)floor((sample>1.0 ? 1.0 : (sample<-1.0 ? -1.0 : sample))*32767.0); }
	template<> inline const float old_convert_sample<double,float>(const double sample) { return (float)sample; }
	template<> inline const double old_convert_sample<double,double>(const double sample) { return sample; }
}

namespace {

int24_t make24(int32_t v) { int24_t r{}; r.set(v); return r; }

// compares as integers (int24_t by its value) or exactly as floating point
template<typename T> auto value(const T v) { return v; }
int32_t value(const int24_t v) { return v.get(); }

// checks convert_sample<F,T> against the old table for every value in values; returns how many differed
template<typename F,typename T,typename Values> int mismatches(const Values &values)
{
	int bad=0;
	for(const auto v : values)
	{
		const F in=v;
		const auto got=value(convert_sample<F,T>(in));
		const auto want=value(old_table::old_convert_sample<F,T>(in));
		if(got!=want)
		{
			if(bad<5)
				ADD_FAILURE() << "value " << (double)value(in) << ": got " << (double)got << ", the old table gave " << (double)want;
			bad++;
		}
	}
	return bad;
}

std::vector<int32_t> rangeOf(int32_t lo,int32_t hi,int32_t step=1)
{
	std::vector<int32_t> v;
	for(int64_t t=lo;t<=hi;t+=step)
		v.push_back((int32_t)t);
	if(v.back()!=hi)
		v.push_back(hi);
	return v;
}

std::vector<int32_t> int32Sweep()
{
	std::vector<int32_t> v=rangeOf(INT32_MIN,INT32_MAX,65521); // a prime step hits every low-bit pattern
	for(int32_t t=-70000;t<=70000;t++)
		v.push_back(t);
	for(int32_t t=0;t<70000;t++)
	{
		v.push_back(INT32_MIN+t);
		v.push_back(INT32_MAX-t);
	}
	return v;
}

// in [-1.25,1.25] (so clipping is covered), plus every float near 0 and +/-1
template<typename Float> std::vector<Float> floatSweep()
{
	std::vector<Float> v;
	for(int t=-2500000;t<=2500000;t++)
		v.push_back((Float)t/(Float)2000000);
	for(const Float center : {(Float)-1,(Float)0,(Float)1})
	{
		Float a=center,b=center;
		for(int t=0;t<10000;t++)
		{
			a=std::nextafter(a,(Float)-2);
			b=std::nextafter(b,(Float)2);
			v.push_back(a);
			v.push_back(b);
		}
	}
	v.push_back((Float)-0.0);
	v.push_back((Float)100);
	v.push_back((Float)-100);
	return v;
}

TEST(ConvertSample, MatchesTheOldTableFromInt8)
{
	const auto all=rangeOf(INT8_MIN,INT8_MAX);
	EXPECT_EQ((mismatches<int8_t,int8_t>(all)),0);
	EXPECT_EQ((mismatches<int8_t,int16_t>(all)),0);
	EXPECT_EQ((mismatches<int8_t,float>(all)),0);
}

TEST(ConvertSample, MatchesTheOldTableFromInt16)
{
	const auto all=rangeOf(INT16_MIN,INT16_MAX);
	EXPECT_EQ((mismatches<int16_t,int16_t>(all)),0);
	EXPECT_EQ((mismatches<int16_t,int24_t>(all)),0);
	EXPECT_EQ((mismatches<int16_t,int32_t>(all)),0);
	EXPECT_EQ((mismatches<int16_t,float>(all)),0);
	EXPECT_EQ((mismatches<int16_t,double>(all)),0);

	std::vector<int32_t> sameWhenRoundingDown; // the old table truncated toward zero
	for(const int32_t v : all)
	{
		if(v>=0 || v%256==0)
			sameWhenRoundingDown.push_back(v);
	}
	EXPECT_EQ((mismatches<int16_t,int8_t>(sameWhenRoundingDown)),0);
}

TEST(ConvertSample, MatchesTheOldTableFromInt24)
{
	std::vector<int24_t> all;
	for(int32_t v=-8388608;v<=8388607;v++)
		all.push_back(make24(v));
	EXPECT_EQ((mismatches<int24_t,int16_t>(all)),0);
	EXPECT_EQ((mismatches<int24_t,int24_t>(all)),0);
	EXPECT_EQ((mismatches<int24_t,float>(all)),0);
}

TEST(ConvertSample, MatchesTheOldTableFromInt32)
{
	const auto sweep=int32Sweep();
	EXPECT_EQ((mismatches<int32_t,int32_t>(sweep)),0);
	EXPECT_EQ((mismatches<int32_t,float>(sweep)),0);

	std::vector<int32_t> sameWhenRoundingDown;
	for(const int32_t v : sweep)
	{
		if(v>=0 || v%65536==0)
			sameWhenRoundingDown.push_back(v);
	}
	EXPECT_EQ((mismatches<int32_t,int16_t>(sameWhenRoundingDown)),0);
}

TEST(ConvertSample, MatchesTheOldTableFromFloat)
{
	const auto sweep=floatSweep<float>();
	EXPECT_EQ((mismatches<float,int8_t>(sweep)),0);
	EXPECT_EQ((mismatches<float,int16_t>(sweep)),0);
	EXPECT_EQ((mismatches<float,int24_t>(sweep)),0);
	EXPECT_EQ((mismatches<float,int32_t>(sweep)),0);
	EXPECT_EQ((mismatches<float,float>(sweep)),0);
	EXPECT_EQ((mismatches<float,double>(sweep)),0);
}

TEST(ConvertSample, MatchesTheOldTableFromDouble)
{
	const auto sweep=floatSweep<double>();
	EXPECT_EQ((mismatches<double,int16_t>(sweep)),0);
	EXPECT_EQ((mismatches<double,float>(sweep)),0);
	EXPECT_EQ((mismatches<double,double>(sweep)),0);
}

// Narrowing between integer types rounds down (an arithmetic shift).  The old
// table did that for int24->int16, but truncated toward zero for int16->int8
// and int32->int16, which made the step at zero twice as wide as the others.
TEST(ConvertSample, NarrowingRoundsDown)
{
	for(int32_t v=INT16_MIN;v<=INT16_MAX;v++)
		ASSERT_EQ((convert_sample<int16_t,int8_t>((int16_t)v)),(int8_t)std::floor(v/256.0)) << v;
	for(const int32_t v : int32Sweep())
		ASSERT_EQ((convert_sample<int32_t,int16_t>(v)),(int16_t)std::floor(v/65536.0)) << v;
	EXPECT_EQ((convert_sample<int16_t,int8_t>(-1)),-1);
	EXPECT_EQ((convert_sample<int16_t,int8_t>(-256)),-1);
	EXPECT_EQ((convert_sample<int16_t,int8_t>(-257)),-2);
}

// conversions the old table left unimplemented (a link error if used)
TEST(ConvertSample, CoversEveryPairOfTypes)
{
	for(int32_t v=INT8_MIN;v<=INT8_MAX;v++)
	{
		const int8_t s=(int8_t)v;
		EXPECT_EQ((convert_sample<int8_t,int24_t>(s)).get(),v*65536);
		EXPECT_EQ((convert_sample<int8_t,int32_t>(s)),v*16777216);
		EXPECT_EQ((convert_sample<int8_t,double>(s)),v/127.0);
		EXPECT_EQ((convert_sample<int32_t,int8_t>(v*16777216)),s); // and back
		EXPECT_EQ((convert_sample<int24_t,int8_t>(make24(v*65536))),s);
	}
	EXPECT_EQ((convert_sample<int24_t,int32_t>(make24(-8388608))),INT32_MIN);
	EXPECT_EQ((convert_sample<int32_t,int24_t>(INT32_MAX)).get(),8388607);
	EXPECT_EQ((convert_sample<double,int8_t>(1.0)),127);
	EXPECT_EQ((convert_sample<double,int24_t>(-1.0)).get(),-8388607);
	EXPECT_EQ((convert_sample<double,int32_t>(2.0)),INT32_MAX);
	EXPECT_EQ((convert_sample<int24_t,double>(make24(8388607))),1.0);
	EXPECT_EQ((convert_sample<int32_t,double>(INT32_MAX)),1.0);
}

TEST(SampleTypes, Int24StoresEveryValue)
{
	for(int32_t v=-8388608;v<=8388607;v+=127)
		ASSERT_EQ(make24(v).get(),v);
	EXPECT_EQ(make24(-1).get(),-1);
	EXPECT_EQ(make24(8388607).get(),8388607);
	EXPECT_EQ(make24(-8388608).get(),-8388608);
}

TEST(SampleTypes, ClipSampleKeepsTheRange)
{
#if defined(SAMPLE_TYPE_S16)
	EXPECT_EQ(ClipSample(40000),MAX_SAMPLE);
	EXPECT_EQ(ClipSample(-40000),MIN_SAMPLE);
	EXPECT_EQ(ClipSample(1234),1234);
#else
	EXPECT_EQ(ClipSample(1.5f),1.5f); // float samples aren't clipped until playback
#endif
}

} // namespace

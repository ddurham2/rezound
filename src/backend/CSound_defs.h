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

#ifndef __CSound_defs_H__
#define __CSound_defs_H__

#include "../../config/common.h"

class CSound;

#include <stdint.h>

#include <algorithm>
#include <cmath>
#include <concepts>
#include <limits>
#include <type_traits>

	// ??? rename to something more specific to audio, PCM, or rezound
	// create a MAX_LENGTH that I check for in the methods... I've made it, but I don't think I use it yet much
	// right now I made this lower only because I haven't made the frontend dialogs not show unnecessary check boxes and such...so the dialogs were huge even when many channels were not in use
	// if this is changed, also consider the array size of gJACKOutputPortNames and gJACKInputPortNames in settings.h/cpp (although it should be big enough)
inline constexpr unsigned MAX_CHANNELS=8;



/* 
 * audio size specifications
 *
 *    sample_pos_t should always be unsigned since I use this assumption and never check for < 0 in the code
 *    sample_fpos_t should be floating point, but big enough to hold all values of sample_pos_t
 */
#ifdef _LARGEFILE_SOURCE
	// 64 bit
	typedef int64_t 	sample_pos_t;	// integer sample position
	typedef long double 	sample_fpos_t;	// floating-point sample position
	inline constexpr sample_pos_t MAX_LENGTH=0x7fffffffffffffffLL-(1024LL*1024LL);
#else
	// 32 bit
	typedef int32_t 	sample_pos_t;	// integer sample count
	typedef double		sample_fpos_t;	// floating-point sample count
	inline constexpr sample_pos_t MAX_LENGTH=0x7fffffff-(1024*1024);
#endif

// math on sample_fpos_t (the argument is converted to sample_fpos_t first, as with floorl() and friends)
inline sample_fpos_t sample_fpos_floor(const sample_fpos_t a) { return std::floor(a); }
inline sample_fpos_t sample_fpos_ceil(const sample_fpos_t a) { return std::ceil(a); }
inline sample_fpos_t sample_fpos_round(const sample_fpos_t a) { return std::nearbyint(a); }
inline sample_fpos_t sample_fpos_log(const sample_fpos_t a) { return std::log(a); }
inline sample_fpos_t sample_fpos_exp(const sample_fpos_t a) { return std::exp(a); }
inline sample_fpos_t sample_fpos_fabs(const sample_fpos_t a) { return std::fabs(a); }
inline sample_fpos_t sample_fpos_sin(const sample_fpos_t a) { return std::sin(a); }
inline sample_fpos_t sample_fpos_pow(const sample_fpos_t a,const sample_fpos_t b) { return std::pow(a,b); }

inline constexpr sample_pos_t NIL_SAMPLE_POS=~((sample_pos_t)0);


// audio type specifications
#if defined(SAMPLE_TYPE_S16) // 16 bit PCM

	typedef int16_t sample_t;
	typedef int_fast32_t mix_sample_t; // this needs to hold at least a value of MAX_SAMPLE squared
	inline constexpr sample_t MAX_SAMPLE=32767;
	inline constexpr sample_t MIN_SAMPLE=-MAX_SAMPLE; // these should stay symetric so I don't have to handle the possibility of them being off center in the frontend rendering

	inline constexpr sample_t ClipSample(const mix_sample_t s) { return (sample_t)std::clamp<mix_sample_t>(s,MIN_SAMPLE,MAX_SAMPLE); }

#elif defined(SAMPLE_TYPE_FLOAT) // 32 bit floating point PCM

	typedef float sample_t;
	typedef float mix_sample_t;
	inline constexpr sample_t MAX_SAMPLE=1.0f;
	inline constexpr sample_t MIN_SAMPLE=-MAX_SAMPLE; // these should stay symetric so I don't have to handle the possibility of them being off center in the frontend rendering

	// samples are not clipped until playback
	inline constexpr sample_t ClipSample(const mix_sample_t s) { return s; }

#else
	#error no SAMPLE_TYPE_xxx defined -- was supposed to be defined from the configure script
#endif



/***************************/
/* sample type conversions */
/***************************/

struct int24_t // int24_t -> unsigned char[3]
{
	uint8_t data[3]; 

	enum {			// indexes into data[] for the low, middle and high bytes
#ifdef WORDS_BIGENDIAN
		lo=2,
		mid=1,
		hi=0
#else
		lo=0,
		mid=1,
		hi=2
#endif
	};

	constexpr void set(const int_fast32_t v)
	{
		data[lo]=v&0xff;
		data[mid]=(v>>8)&0xff;
		data[hi]=(v>>16)&0xff;
	}

	constexpr int32_t get() const
	{
		const int32_t v=(int32_t)data[lo] | ((int32_t)data[mid]<<8) | ((int32_t)data[hi]<<16);
		return (data[hi]&0x80) ? v-0x1000000 : v; // sign extension
	}
};
static_assert(sizeof(int24_t)==3,"int24_t is stored in files and pools, so it must be exactly 3 bytes");

/*
 * What convert_sample() needs to know about each sample type: whether it's
 * an integer, and for integers how many bits it has, its largest value, and
 * how to get it to and from a plain integer.
 */
template<typename T> struct sample_traits
{
	static constexpr bool is_sample=false;
};

template<std::floating_point T> struct sample_traits<T>
{
	static constexpr bool is_sample=true;
	static constexpr bool is_integer=false;
};

template<std::signed_integral T> requires (sizeof(T)<=4) struct sample_traits<T>
{
	static constexpr bool is_sample=true;
	static constexpr bool is_integer=true;
	static constexpr int bits=std::numeric_limits<T>::digits+1;
	static constexpr int32_t max=std::numeric_limits<T>::max();
	static constexpr int64_t to_int(const T s) { return s; }
	static constexpr T from_int(const int64_t v) { return (T)v; }
};

template<> struct sample_traits<int24_t>
{
	static constexpr bool is_sample=true;
	static constexpr bool is_integer=true;
	static constexpr int bits=24;
	static constexpr int32_t max=8388607;
	static constexpr int64_t to_int(const int24_t s) { return s.get(); }
	static constexpr int24_t from_int(const int64_t v) { int24_t r{}; r.set((int_fast32_t)v); return r; }
};

template<typename T> concept SampleType=sample_traits<T>::is_sample;

/*
 * Converts one sample between any two sample types:
 *   - integer -> floating point: divides by the integer type's largest value, so +max becomes 1.0
 *   - floating point -> integer: clips to [-1,1], multiplies by the integer type's largest value and rounds down
 *   - integer -> integer: shifts left or right by the difference in bits (shifting right rounds down)
 *   - floating point -> floating point: a plain conversion
 * The arithmetic is done in double when the floating point type can't hold
 * every bit of the integer type (e.g. int32_t with float), else in the
 * floating point type itself.
 *
 * Both template arguments must be given, since the destination type can't be
 * inferred:  convert_sample<int16_t,sample_t>(s)
 */
template<SampleType from_sample_t,SampleType to_sample_t> inline to_sample_t convert_sample(const from_sample_t sample)
{
	using F=sample_traits<from_sample_t>;
	using T=sample_traits<to_sample_t>;

	if constexpr(std::is_same_v<from_sample_t,to_sample_t>)
		return sample;
	else if constexpr(!F::is_integer && !T::is_integer)
		return (to_sample_t)sample;
	else if constexpr(F::is_integer && !T::is_integer)
	{
		using calc_t=std::conditional_t<(F::bits-1>std::numeric_limits<to_sample_t>::digits),double,to_sample_t>;
		return (to_sample_t)((calc_t)F::to_int(sample)/(calc_t)F::max);
	}
	else if constexpr(!F::is_integer && T::is_integer)
	{
		using calc_t=std::conditional_t<(T::bits-1>std::numeric_limits<from_sample_t>::digits),double,from_sample_t>;
		const calc_t s=std::clamp<calc_t>((calc_t)sample,-1,1);
		return T::from_int((int64_t)std::floor(s*(calc_t)T::max));
	}
	else
	{
		constexpr int shift=T::bits-F::bits;
		const int64_t v=F::to_int(sample);
		if constexpr(shift>=0)
			return T::from_int(v*(int64_t(1)<<shift));
		else
			return T::from_int(v>>(-shift)); // arithmetic shift: rounds down
	}
}







// used in CSound::mixSound()
enum MixMethods
{
    mmOverwrite,
    mmAdd,
    mmSubtract,
    mmMultiply,
    mmAverage 
};

// used in CSound::mixSound()
enum SourceFitTypes
{
	sftNone,
	sftChangeRate,
	sftChangeTempo
};

// used in .rez files
enum AudioEncodingTypes
{
	// let 0 be invalid
	aetPCMSigned16BitInteger=1,
	aetPCM32BitFloat=2,
	aetPCMSigned8BitInteger=3,
	aetPCMSigned24BitInteger=4,
	aetPCMSigned32BitInteger=5
};

enum Endians
{
	eLittleEndian=0,
	eBigEndian=1
};


#endif

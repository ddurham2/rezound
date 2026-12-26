/* 
 * Copyright (C) 2003 - David W. Durham
 * 
 * This file is not part of any particular application.
 * 
 * endian_util.h is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published
 * by the Free Software Foundation; either version 2 of the License,
 * or (at your option) any later version.
 * 
 * istring is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 * 
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA
 */

#ifndef __endian_util_H__
#define __endian_util_H__

#include "../../config/common.h"

/*
 * Endian conversion for values read from or written to files, by type:
 *
 *   lethe(v)  little-endian to host-endian      hetle(v)  host-endian to little-endian
 *   bethe(v)  big-endian to host-endian         hetbe(v)  host-endian to big-endian
 *
 * Given a value, each returns the converted value; given a pointer, each
 * converts the value it points to in place.  swap_endian() does the same
 * unconditionally, and swap_endian_many(values,count) converts an array.
 * Any trivially copyable type works (including int24_t and float).
 *
 * WORDS_BIGENDIAN (from config/common.h) is still there for code that must
 * choose at preprocessing time, such as an audio device's sample format.
 */

#include <stdint.h>

#include <algorithm>
#include <bit>
#include <cstring>
#include <type_traits>

#ifdef WORDS_BIGENDIAN
static_assert(std::endian::native==std::endian::big,"WORDS_BIGENDIAN is defined on a little-endian host");
#else
static_assert(std::endian::native==std::endian::little,"WORDS_BIGENDIAN is not defined on a big-endian host");
#endif

namespace endian_util
{
	template<typename Type> inline Type byteswap(Type value)
	{
		static_assert(std::is_trivially_copyable_v<Type>,"only plain data can have its bytes swapped");
		unsigned char bytes[sizeof(Type)];
		memcpy(bytes,&value,sizeof(Type));
		std::reverse(bytes,bytes+sizeof(Type));
		memcpy(&value,bytes,sizeof(Type));
		return value;
	}

	// converts value (or what it points to) when the host's endian isn't fileEndian
	template<std::endian fileEndian,typename Type> inline Type to_from_host(Type value)
	{
		if constexpr(std::endian::native==fileEndian)
			return value;
		else if constexpr(std::is_pointer_v<Type>)
		{
			*value=byteswap(*value);
			return value;
		}
		else
			return byteswap(value);
	}
}

template<typename Type> inline void swap_endian(Type *value) { *value=endian_util::byteswap(*value); }
template<typename Type> inline Type swap_endian(Type value) { return endian_util::byteswap(value); }

template<typename Type> inline void swap_endian_many(Type *values,const size_t count)
{
	for(size_t t=0;t<count;t++)
		values[t]=endian_util::byteswap(values[t]);
}

template<typename Type> inline Type lethe(Type value) { return endian_util::to_from_host<std::endian::little>(value); }
template<typename Type> inline Type hetle(Type value) { return endian_util::to_from_host<std::endian::little>(value); }
template<typename Type> inline Type bethe(Type value) { return endian_util::to_from_host<std::endian::big>(value); }
template<typename Type> inline Type hetbe(Type value) { return endian_util::to_from_host<std::endian::big>(value); }

template<typename Type> inline void lethe_many(Type *values,const size_t count) { if constexpr(std::endian::native!=std::endian::little) swap_endian_many(values,count); }
template<typename Type> inline void hetle_many(Type *values,const size_t count) { lethe_many(values,count); }
template<typename Type> inline void bethe_many(Type *values,const size_t count) { if constexpr(std::endian::native!=std::endian::big) swap_endian_many(values,count); }
template<typename Type> inline void hetbe_many(Type *values,const size_t count) { bethe_many(values,count); }

#endif

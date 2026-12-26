/* 
 * Copyright (C) 2002 - David W. Durham
 * 
 * This file is not part of any particular application.
 * 
 * CNestedDataFile is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published
 * by the Free Software Foundation; either version 2 of the License,
 * or (at your option) any later version.
 * 
 * CNestedDataFile is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 * 
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA
 */
#ifndef __anytype_H__
#define __anytype_H__

#include "../../../config/common.h"

#include <mutex>
#include <sstream>
#include <string>
#include <vector> // for the vector implemenation to/from string
#include <charconv>
#include <cmath>
#include <limits>
#include <string_view>
#include <type_traits>
using namespace std;

// utilities just for s2at purposes
namespace s2at // s2at signifies string_to_anytype/anytype_to_string
{
	inline const string remove_surrounding_quotes(const string &str);
	inline const string escape_chars(string str);
	inline const string unescape_chars(string str);
}


/*
 * These template functions are used to define many data-types to a
 * string representation and back again (using locale-less conversions!)
 * The string representation it converts to should agree with what
 * cfg_parse() is able to parse (i.e. strings have quotes around them
 * and vectors' values are '{...}')
 */


/*
 * To disambiguate some things since the return value is the only thing would
 * distinguish the template specialization to use when the compiler is inferring
 * the template specialation to use, I made the parameter list require the object
 * to put the return value into (and a reference to that gets returned)
 */


namespace s2at
{
	template<typename Type> inline constexpr bool is_char_v=std::is_same_v<Type,char> || std::is_same_v<Type,signed char> || std::is_same_v<Type,unsigned char>;

	// parses an integer the way an istream did: leading spaces and a '+' are
	// allowed, out of range values clamp, a negative value wraps for unsigned
	// types, and anything unparsable gives 0
	template<typename Type> Type parse_integer(string_view s)
	{
		while(!s.empty() && isspace((unsigned char)s.front()))
			s.remove_prefix(1);
		if(!s.empty() && s.front()=='+')
			s.remove_prefix(1);

		if constexpr(std::is_unsigned_v<Type>)
		{
			if(!s.empty() && s.front()=='-')
				return (Type)parse_integer<long long>(s);
		}

		Type v=0;
		const auto r=std::from_chars(s.data(),s.data()+s.size(),v);
		if(r.ec==std::errc::result_out_of_range)
			return s.front()=='-' ? numeric_limits<Type>::min() : numeric_limits<Type>::max();
		return r.ec==std::errc() ? v : 0;
	}

	template<typename Type> Type parse_float(string_view s)
	{
		while(!s.empty() && isspace((unsigned char)s.front()))
			s.remove_prefix(1);
		if(!s.empty() && s.front()=='+')
			s.remove_prefix(1);
		if(s=="inf")
			return numeric_limits<Type>::infinity();
		if(s=="-inf")
			return -numeric_limits<Type>::infinity();

		Type v=0;
		const auto r=std::from_chars(s.data(),s.data()+s.size(),v);
		if(r.ec==std::errc::result_out_of_range)
			return s.front()=='-' ? -numeric_limits<Type>::max() : numeric_limits<Type>::max();
		return (r.ec==std::errc() && !std::isnan(v)) ? v : 0;
	}

	template<typename Type> string format_integer(const Type v)
	{
		char buffer[32];
		return string(buffer,std::to_chars(buffer,buffer+sizeof(buffer),v).ptr);
	}

	template<typename Type> string format_float(const Type v,const std::chars_format fmt,const int precision)
	{
		char buffer[5000]; // enough for any long double in fixed notation
		return string(buffer,std::to_chars(buffer,buffer+sizeof(buffer),v,fmt,precision).ptr);
	}
}

/*
 * string_to_anytype() parses a value of any of these types, and
 * anytype_to_string() formats one: string, bool, char types (as a single
 * character), integers, floating point and vectors of these.  Other types
 * (e.g. CPluginMapping) provide explicit specializations.  Numbers are
 * always formatted and parsed without a locale.
 */
template<typename Type> inline const Type string_to_anytype(const string &str,Type &ret)
{
	const string s=s2at::remove_surrounding_quotes(str);
	if constexpr(std::is_same_v<Type,string>)
		return ret=s2at::unescape_chars(s);
	else if constexpr(std::is_same_v<Type,bool>)
		return ret=(s=="true");
	else if constexpr(s2at::is_char_v<Type>)
	{ // the first non-space character
		ret=0;
		for(const char c:s)
		{
			if(!isspace((unsigned char)c))
				return ret=(Type)c;
		}
		return ret;
	}
	else if constexpr(std::is_integral_v<Type>)
		return ret=s2at::parse_integer<Type>(s);
	else if constexpr(std::is_floating_point_v<Type>)
		return ret=s2at::parse_float<Type>(s);
	else
		static_assert(!sizeof(Type),"string_to_anytype() has no implementation for this type");
}

template<typename Type> inline const string anytype_to_string(const Type &any)
{
	if constexpr(std::is_same_v<Type,string>)
		return "\""+s2at::escape_chars(any)+"\"";
	else if constexpr(std::is_same_v<Type,bool>)
		return any ? "true" : "false";
	else if constexpr(s2at::is_char_v<Type>)
		return string(1,(char)any);
	else if constexpr(std::is_integral_v<Type>)
		return s2at::format_integer(any);
	else if constexpr(std::is_floating_point_v<Type>)
	{
		if(std::isnan(any))
			return "0";
		else if(std::isinf(any))
			return any>0 ? "inf" : "-inf";
		else if(any>999999.0)
			return s2at::format_float(any,std::chars_format::scientific,12);
		else
			return s2at::format_float(any,std::chars_format::fixed,6);
	}
	else
		static_assert(!sizeof(Type),"anytype_to_string() has no implementation for this type");
}

// vector versions (prototyped BEFORE we include CNestedDataFile.h which calls them)
template<class Type> inline const vector<Type> &string_to_anytype(const string &str,vector<Type> &ret);
template<class Type> inline const string anytype_to_string(const vector<Type> &any);


// I really wished that I didn't have to explicitly use 'vector' in the definition; I'd have like to use any container with an iterator interface
#include <CNestedDataFile/CNestedDataFile.h>
extern int cfg_parse();
template<class Type> inline const vector<Type> &string_to_anytype(const string &str,vector<Type> &ret)
{
	// This function has to parse '{' ..., ... '}' where the ... can contain nested array
	// bodies, quoted strings, numbers, etc; but we only want the outermost list as vector,
	// the rest as a string

	std::unique_lock<std::mutex> l(CNestedDataFile::cfg_parse_mutex);
	ret.clear();
	
	CNestedDataFile::s2at_string="~"+str;           // the parser knows '~' sets off an s2at_array_body
	CNestedDataFile::s2at_return_value.clear();
	if(!cfg_parse())
	{       // successful
		Type temp;
		for(size_t t=0;t<CNestedDataFile::s2at_return_value.size();t++)
			ret.push_back(string_to_anytype(CNestedDataFile::s2at_return_value[t],temp));
	}
	return ret;
}




// I really wished that I didn't have to explicitly use 'vector' in the definition, I'd have like to use any container with an iterator interface
template<class Type> inline const string anytype_to_string(const vector<Type> &any)
{
	string s;
	size_t l=any.size();
	s="{";
	for(size_t t=0;t<l;t++)
	{
		// leaving type in case it's not able to deduce aruments and chooses the default template implemenation
		// if I knew how to constrain the original definition of the template, I would make it fully constrained
		s+=anytype_to_string<Type>(any[t]);
		if(t!=(l-1))
				s+=",";
	}
	return s+"}";
}


// ----------------------------------------------------------------------------

namespace s2at // s2at signifies string_to_anytype/anytype_to_string
{
	using namespace std;

	/*
	 * Removes quotes around string if they exist
	 *
	 * I call this in all the numeric->string specializations in case the user calls
	 * getValue<numeric_type>() for a key that was created or parsed as a string (which
	 * would cause quotes to be put around it internally)
	 *
	 * And I call it in the string specialization just to do the work it would always do anyway
	 */
	inline const string remove_surrounding_quotes(const string &str)
	{
		return (str.size()>=2 && str[0]=='"' && str[str.size()-1]=='"') ? str.substr(1,str.size()-2) : str;
	}

	/* put '\' infront of '"' and '\' and convert linefeeds into '\n' */
	inline const string escape_chars(string str)
	{
		size_t len=str.length();
		for(size_t t=0;t<len;t++)
		{
			if(str[t]=='\\' || str[t]=='"')
			{
				str.insert(t,"\\");
				len++;
				t++;
			}
			else if(str[t]=='\n')
			{
				str[t]='n';
				str.insert(t,"\\");
				len++;
				t++;
			}
		}
		return str;
	}

	/* This function does the inverse of escape_chars */
	inline const string unescape_chars(string str)
	{
		size_t len=str.length();
		for(size_t t=0;t<len;t++)
		{
			if(str[t]=='\\' && t<len-1)
			{
				if(str[t+1]=='\\' || str[t+1]=='"')
				{
					str.erase(t,1);
					len--;
					t--;
				}
				else if(str[t+1]=='n')
				{
					str.erase(t,1);
					str[t]='\n';
					len--;
					t--;
				}
			}
		}
		return str;
	}



} // namespace s2at

#endif


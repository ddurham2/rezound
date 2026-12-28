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

#ifndef __CDataTree_H__
#define __CDataTree_H__

#include "../../../config/common.h"

#include <cmath>
#include <limits>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <vector>

#include <nlohmann/json.hpp>

class CDataTree;

/*
 * A type that isn't a number, bool, string or vector stores itself as a
 * scope: writeToFile() sets its fields under the given key, and
 * readFromFile() reads them back (e.g. CLFODescription, CPluginMapping).
 */
template<class T> concept DataTreeStorable=requires(const T &c,T &m,CDataTree *t,const CDataTree *ct,const string &k)
{
	c.writeToFile(t,k);
	m.readFromFile(ct,k);
};

/*
 * A tree of named scopes and values, kept as JSON.  Keys are paths whose
 * parts are joined with '|' (DOT): "Flange|Simple Flange|Delay|value".
 *
 * Reading has one rule everywhere:
 * - get<T>(key,def) returns def if the key is missing, is a scope, or holds
 *   a value of another type (a number for a string, say).
 * - require<T>(key) throws a runtime_error naming the key and where the
 *   tree came from in those same cases.
 * Numbers convert between integer and floating point types; an integer type
 * that can't hold the value counts as another type.
 *
 * Values are numbers, bools, strings, vectors of values, and
 * DataTreeStorable types.
 *
 * To read from files, see CConfigFile, which allows changes only through a
 * writer that saves them.
 */
class CDataTree
{
public:
	static constexpr const char *delim="|";
	#undef DOT // the old CNestedDataFile.h defines it the same way
	#define DOT +string(CDataTree::delim)+

	enum KeyTypes
	{
		ktNotExists=0,
		ktScope,
		ktValue
	};

	CDataTree();
	CDataTree(const CDataTree &src);
	CDataTree &operator=(const CDataTree &src);
	virtual ~CDataTree();

	// where this tree's contents came from (usually a filename), for error messages
	void setSourceName(const string &name) { sourceName=name; }
	const string &getSourceName() const { return sourceName; }

	// a tree to read from when a key doesn't exist in this one (nullptr for none); it is never changed through this one
	void setFallback(const CDataTree *_fallback) { fallback=_fallback; }

	// whether key names a scope, a value or nothing; "" is the root scope
	KeyTypes exists(const string &key) const;

	// the names of the scopes and values directly in the given scope ("" for the root), sorted; empty if it isn't a scope
	const vector<string> childKeys(const string &scopeKey) const;

	template<class T> T get(const string &key,const T &def) const;
	template<class T> T require(const string &key) const;

	// creates the scopes leading to key as needed, replacing any value in the way; replaces what key held
	template<class T> void set(const string &key,const T &value);

	// removes a value or a whole scope; does nothing if key doesn't exist
	void remove(const string &key);
	void clear();

	// copies the whole of this tree to key in dest, replacing what was there
	void copyTo(CDataTree &dest,const string &key) const;
	// replaces this tree's contents with what is under key in src (or makes it empty if there's nothing there)
	void copyFrom(const CDataTree &src,const string &key);

	// as JSON text, indented by tabs
	const string toJSON() const;
	// replaces the contents with the given JSON text (which may have comments); throws on a syntax error, leaving the contents as they were
	void fromJSON(const string &text);

	// the JSON itself, for code that converts other formats into a tree
	const nlohmann::json &json() const { return root; }
	void setJSON(nlohmann::json j);

private:
	nlohmann::json root;
	const CDataTree *fallback;
	string sourceName;

	static const vector<string> splitKey(const string &key);
	const nlohmann::json *find(const string &key) const;	// in this tree only
	nlohmann::json &create(const string &key);
	const string describe(const string &key) const;

	template<class T> static bool fromValue(const nlohmann::json &j,T &out);
	template<class T> static nlohmann::json toValue(const T &v);
	template<class T> static const char *typeName();
	template<class T> bool lookup(const string &key,T &out,bool &found) const;
};



// --- implementation ---------------------------------------------------------

template<class T> bool CDataTree::fromValue(const nlohmann::json &j,T &out)
{
	if constexpr(std::is_same_v<T,string>)
	{
		if(!j.is_string())
			return false;
		out=j.template get<string>();
		return true;
	}
	else if constexpr(std::is_same_v<T,bool>)
	{
		if(!j.is_boolean())
			return false;
		out=j.template get<bool>();
		return true;
	}
	else if constexpr(std::is_integral_v<T>)
	{
		if(j.is_number_unsigned())
		{
			const uint64_t v=j.template get<uint64_t>();
			if(v>(uint64_t)numeric_limits<T>::max())
				return false;
			out=(T)v;
			return true;
		}
		else if(j.is_number_integer())
		{
			const int64_t v=j.template get<int64_t>();
			if constexpr(std::is_unsigned_v<T>)
			{
				if(v<0 || (uint64_t)v>(uint64_t)numeric_limits<T>::max())
					return false;
			}
			else
			{
				if(v<(int64_t)numeric_limits<T>::min() || v>(int64_t)numeric_limits<T>::max())
					return false;
			}
			out=(T)v;
			return true;
		}
		else if(j.is_number_float())
		{ // truncated toward zero, as a cast would
			const double v=std::trunc(j.template get<double>());
			if(!(v>=(double)numeric_limits<T>::min() && v<=(double)numeric_limits<T>::max()))
				return false;
			out=(T)v;
			return true;
		}
		return false;
	}
	else if constexpr(std::is_floating_point_v<T>)
	{
		if(!j.is_number())
			return false;
		out=(T)j.template get<double>();
		return true;
	}
	else if constexpr(DataTreeStorable<T>)
	{
		if(!j.is_object())
			return false;
		CDataTree t;
		t.root=j;
		out.readFromFile(&t,"");
		return true;
	}
	else if constexpr(requires { typename T::value_type; } && std::is_same_v<T,vector<typename T::value_type>>)
	{
		if(!j.is_array())
			return false;
		T v;
		v.reserve(j.size());
		for(const auto &e:j)
		{
			typename T::value_type x{};
			if(!fromValue(e,x))
				return false;
			v.push_back(std::move(x));
		}
		out=std::move(v);
		return true;
	}
	else
		static_assert(!sizeof(T),"CDataTree can't store this type");
}

template<class T> nlohmann::json CDataTree::toValue(const T &v)
{
	if constexpr(std::is_same_v<T,string> || std::is_same_v<T,bool> || std::is_integral_v<T>)
		return nlohmann::json(v);
	else if constexpr(std::is_floating_point_v<T>)
	{ // JSON has no NaN or infinity
		if(std::isnan(v))
			return nlohmann::json(0.0);
		else if(std::isinf(v))
			return nlohmann::json(v>0 ? numeric_limits<double>::max() : -numeric_limits<double>::max());
		return nlohmann::json((double)v);
	}
	else if constexpr(DataTreeStorable<T>)
	{
		CDataTree t;
		v.writeToFile(&t,"");
		return t.root;
	}
	else if constexpr(requires { typename T::value_type; } && std::is_same_v<T,vector<typename T::value_type>>)
	{
		nlohmann::json a=nlohmann::json::array();
		for(const auto &e:v)
			a.push_back(toValue(e));
		return a;
	}
	else
		static_assert(!sizeof(T),"CDataTree can't store this type");
}

template<class T> const char *CDataTree::typeName()
{
	if constexpr(std::is_same_v<T,string>)
		return "a string";
	else if constexpr(std::is_same_v<T,bool>)
		return "true or false";
	else if constexpr(std::is_integral_v<T>)
		return "an integer in range";
	else if constexpr(std::is_floating_point_v<T>)
		return "a number";
	else if constexpr(DataTreeStorable<T>)
		return "a scope";
	else
		return "a list of the right type";
}

template<class T> bool CDataTree::lookup(const string &key,T &out,bool &found) const
{
	if(const nlohmann::json *j=find(key))
	{
		found=true;
		return fromValue(*j,out);
	}
	if(fallback)
		return fallback->lookup(key,out,found);
	found=false;
	return false;
}

template<class T> T CDataTree::get(const string &key,const T &def) const
{
	T v{};
	bool found;
	return lookup(key,v,found) ? v : def;
}

template<class T> T CDataTree::require(const string &key) const
{
	T v{};
	bool found;
	if(!lookup(key,v,found))
		throw runtime_error(describe(key)+(found ? string(" is not ")+typeName<T>() : string(" does not exist")));
	return v;
}

template<class T> void CDataTree::set(const string &key,const T &value)
{
	if constexpr(std::is_convertible_v<T,string> && !std::is_same_v<T,string>)
		create(key)=toValue(string(value)); // e.g. a string literal
	else
		create(key)=toValue(value);
}

#endif

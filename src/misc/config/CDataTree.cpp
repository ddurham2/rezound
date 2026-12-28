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

#include "CDataTree.h"

CDataTree::CDataTree() :
	root(nlohmann::json::object()),
	fallback(nullptr)
{
}

CDataTree::CDataTree(const CDataTree &src) :
	root(src.root),
	fallback(src.fallback),
	sourceName(src.sourceName)
{
}

CDataTree &CDataTree::operator=(const CDataTree &src)
{
	root=src.root;
	fallback=src.fallback;
	sourceName=src.sourceName;
	return *this;
}

CDataTree::~CDataTree()
{
}

const vector<string> CDataTree::splitKey(const string &key)
{ // empty parts are skipped, so "" is the root and "|a" is "a" (code builds keys as prefix DOT name with an empty prefix)
	vector<string> parts;
	size_t start=0;
	while(start<=key.size())
	{
		size_t end=key.find(delim[0],start);
		if(end==string::npos)
			end=key.size();
		if(end>start)
			parts.push_back(key.substr(start,end-start));
		start=end+1;
	}
	return parts;
}

const nlohmann::json *CDataTree::find(const string &key) const
{
	const nlohmann::json *j=&root;
	for(const string &part:splitKey(key))
	{
		if(!j->is_object())
			return nullptr;
		const auto i=j->find(part);
		if(i==j->end())
			return nullptr;
		j=&(*i);
	}
	return j;
}

nlohmann::json &CDataTree::create(const string &key)
{
	nlohmann::json *j=&root;
	for(const string &part:splitKey(key))
	{
		if(!j->is_object())
			*j=nlohmann::json::object();
		j=&(*j)[part];
	}
	return *j;
}

const string CDataTree::describe(const string &key) const
{
	string s=sourceName.empty() ? string() : sourceName+": ";
	return s+"'"+key+"'";
}

CDataTree::KeyTypes CDataTree::exists(const string &key) const
{
	if(const nlohmann::json *j=find(key))
		return j->is_object() ? ktScope : ktValue;
	if(fallback)
		return fallback->exists(key);
	return ktNotExists;
}

const vector<string> CDataTree::childKeys(const string &scopeKey) const
{
	const nlohmann::json *j=find(scopeKey);
	if(j==nullptr)
		return fallback ? fallback->childKeys(scopeKey) : vector<string>();

	vector<string> keys;
	if(j->is_object())
	{
		for(const auto &[name,value]:j->items())
			keys.push_back(name);
	}
	return keys;
}

void CDataTree::remove(const string &key)
{
	vector<string> parts=splitKey(key);
	if(parts.empty())
	{
		clear();
		return;
	}
	const string last=parts.back();
	parts.pop_back();

	nlohmann::json *j=&root;
	for(const string &part:parts)
	{
		if(!j->is_object())
			return;
		const auto i=j->find(part);
		if(i==j->end())
			return;
		j=&(*i);
	}
	if(j->is_object())
		j->erase(last);
}

void CDataTree::clear()
{
	root=nlohmann::json::object();
}

void CDataTree::copyTo(CDataTree &dest,const string &key) const
{
	dest.create(key)=root;
}

void CDataTree::copyFrom(const CDataTree &src,const string &key)
{
	const nlohmann::json *j=src.find(key);
	root=(j && j->is_object()) ? *j : nlohmann::json::object();
}

const string CDataTree::toJSON() const
{
	return root.dump(1,'\t');
}

void CDataTree::fromJSON(const string &text)
{
	try
	{
		nlohmann::json j=nlohmann::json::parse(text,nullptr,true,/*ignore_comments*/true);
		if(!j.is_object())
			throw runtime_error("the top level is not an object");
		root=std::move(j);
	}
	catch(const nlohmann::json::exception &e)
	{
		throw runtime_error((sourceName.empty() ? string() : sourceName+": ")+e.what());
	}
	catch(const runtime_error &e)
	{
		throw runtime_error((sourceName.empty() ? string() : sourceName+": ")+e.what());
	}
}

void CDataTree::setJSON(nlohmann::json j)
{
	root=j.is_object() ? std::move(j) : nlohmann::json::object();
}

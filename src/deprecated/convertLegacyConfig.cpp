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

#include "convertLegacyConfig.h"

#include <cctype>
#include <cstdlib>
#include <limits>
#include <stdexcept>

#include "CNestedDataFile/CNestedDataFile.h"
#include "CNestedDataFile/anytype.h"

extern int mycfg_nerrs; // cfg.y's count of syntax errors in the last parse

using nlohmann::json;

class CLegacyConfigConverter
{
public:
	static json convert(const CNestedDataFile &f)
	{
		return scope(*f.root);
	}

private:
	static json scope(const CNestedDataFile::CVariant &v)
	{
		json o=json::object();
		for(const auto &[name,member]:v.members)
		{
			if(member.type==CNestedDataFile::ktScope)
				o[name]=scope(member);
			else if(member.type==CNestedDataFile::ktValue)
				o[name]=value(member.stringValue,false);
		}
		return o;
	}

	static bool isNumber(const string &s,bool &isInteger)
	{
		if(s.empty())
			return false;
		char *end=nullptr;
		strtod(s.c_str(),&end);
		if(end!=s.c_str()+s.size())
			return false;
		isInteger=s.find_first_of(".eE")==string::npos;
		return true;
	}

	static json number(const string &s)
	{
		if(s=="inf")
			return json(numeric_limits<double>::max());
		if(s=="-inf")
			return json(-numeric_limits<double>::max());
		bool isInteger=false;
		if(isNumber(s,isInteger) && isInteger)
		{
			if(s[0]=='-')
				return json((int64_t)strtoll(s.c_str(),nullptr,10));
			return json((uint64_t)strtoull(s.c_str(),nullptr,10));
		}
		return json(strtod(s.c_str(),nullptr));
	}

	// a value as the old code kept it in a CVariant: a quoted and escaped string, a bare number or true/false, or a {...} list
	static json value(const string &s,bool inList)
	{
		if(s.size()>=2 && s.front()=='"' && s.back()=='"')
			return text(s2at::unescape_chars(s.substr(1,s.size()-2)),inList);
		if(s=="true")
			return json(true);
		if(s=="false")
			return json(false);
		if(!s.empty() && s.front()=='{')
		{
			size_t pos=0;
			return list(s,pos);
		}
		bool isInteger;
		if(isNumber(s,isInteger) || s=="inf" || s=="-inf")
			return number(s);
		return json(s);
	}

	// a string value: perhaps a graph node or a nested scope stored as a string
	static json text(const string &s,bool inList)
	{
		if(inList)
		{ // CGraphParamValueNode was "x|y"
			const size_t bar=s.find('|');
			bool i1,i2;
			if(bar!=string::npos && isNumber(s.substr(0,bar),i1) && isNumber(s.substr(bar+1),i2))
				return json{{"x",strtod(s.substr(0,bar).c_str(),nullptr)},{"y",strtod(s.substr(bar+1).c_str(),nullptr)}};
		}

		// CLFODescription and CPluginMapping were a whole scope in a string ("name=\"...\"; Frequency { ... }")
		const size_t first=s.find_first_not_of(" \t\n");
		const size_t last=s.find_last_not_of(" \t\n");
		if(first!=string::npos && s.find('=')!=string::npos && (s[last]==';' || s[last]=='}') && (isalpha((unsigned char)s[first]) || s[first]=='_'))
		{
			try
			{
				CNestedDataFile f;
				f.parseString(s);
				if(mycfg_nerrs==0 && !f.root->members.empty())
					return scope(*f.root);
			}
			catch(...)
			{
			}
		}
		return json(s);
	}

	// a {...} list starting at s[pos]; leaves pos after its '}'
	static json list(const string &s,size_t &pos)
	{
		json a=json::array();
		pos++; // '{'
		for(;;)
		{
			skipSpace(s,pos);
			if(pos>=s.size())
				throw runtime_error("unterminated list: "+s);
			if(s[pos]=='}')
			{
				pos++;
				return a;
			}

			if(s[pos]=='{')
				a.push_back(list(s,pos));
			else if(s[pos]=='"')
			{ // a quoted string with \" \\ and \n escapes
				size_t end=pos+1;
				while(end<s.size() && s[end]!='"')
					end+= (s[end]=='\\') ? 2 : 1;
				if(end>=s.size())
					throw runtime_error("unterminated string in list: "+s);
				a.push_back(value(s.substr(pos,end-pos+1),true));
				pos=end+1;
			}
			else
			{
				const size_t end=s.find_first_of(",}",pos);
				if(end==string::npos)
					throw runtime_error("unterminated list: "+s);
				size_t e=end;
				while(e>pos && isspace((unsigned char)s[e-1]))
					e--;
				a.push_back(value(s.substr(pos,e-pos),true));
				pos=end;
			}

			skipSpace(s,pos);
			if(pos<s.size() && s[pos]==',')
				pos++;
		}
	}

	static void skipSpace(const string &s,size_t &pos)
	{
		while(pos<s.size() && isspace((unsigned char)s[pos]))
			pos++;
	}
};

const CDataTree convertLegacyConfigFile(const string &filename)
{
	CNestedDataFile f;
	f.parseFile(filename);
	if(mycfg_nerrs!=0)
		throw runtime_error("syntax errors in "+filename);
	CDataTree t;
	t.setJSON(CLegacyConfigConverter::convert(f));
	return t;
}

bool upgradeRegistryKeys(CDataTree &registry)
{
	json j=registry.json();
	if(!j.is_object() || (!j.contains("Qt4") && !j.contains("FOX")))
		return false;

	json &qt=j["Qt"];
	if(!qt.is_object())
		qt=json::object();

	if(j.contains("Qt4") && j["Qt4"].is_object())
		for(auto &[key,value] : j["Qt4"].items())
			if(!qt.contains(key))
				qt[key]=value;

	// the settings src/qt/settings.cpp kept under "FOX"
	if(j.contains("FOX") && j["FOX"].is_object())
		for(const char *key : {"drawVerticalCuePositions","snapToCues","snapToCueDistance","followPlayPosition","renderClippingWarning","initialLengthToShow","showTimeUnits"})
			if(j["FOX"].contains(key) && !qt.contains(key))
				qt[key]=j["FOX"][key];

	j.erase("Qt4");
	j.erase("FOX");
	registry.setJSON(j);
	return true;
}

const CDataTree convertLegacyConfigString(const string &text)
{
	CNestedDataFile f;
	f.parseString(text);
	if(mycfg_nerrs!=0)
		throw runtime_error("syntax errors in the text to convert");
	CDataTree t;
	t.setJSON(CLegacyConfigConverter::convert(f));
	return t;
}

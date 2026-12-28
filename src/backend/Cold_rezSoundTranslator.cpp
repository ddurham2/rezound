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

#include "Cold_rezSoundTranslator.h"
#include "CSound.h"

#include <stdio.h>

#include <stdexcept>

#include <CPath.h>


#define CURRENT_FORMAT_VERSION 1

Cold_rezSoundTranslator::Cold_rezSoundTranslator()
{
}

Cold_rezSoundTranslator::~Cold_rezSoundTranslator()
{
}

// reads one 32-bit header field; a short read means the file is truncated
static void readHeaderField(FILE *f,int32_t &v)
{
	if(fread(&v,sizeof(v),1,f)!=1)
		throw runtime_error("Cold_rezSoundTranslator -- error reading the header, or the file is truncated");
}

bool Cold_rezSoundTranslator::onLoadSound(const string filename,CSound *sound) const
{
	FILE *f=nullptr;
	CRezPoolAccesser *accessers[MAX_CHANNELS]={nullptr};
	try
	{
		enum RezDataStyles
		{
			NON_INTERLACED_DATA=0,
			INTERLACED_DATA=1
		} Data_Style;
		
		char Header[5];
		Header[0]=0;

		f=fopen(filename.c_str(),"rb");
		if(f==nullptr)
			throw runtime_error(string(__func__)+" -- error opening '"+filename+"' -- "+strerror(errno));

		if(fread(Header,1,4,f)!=4 || strncmp(Header,"sNdF",4)!=0)
			throw runtime_error(string(__func__)+" -- not a valid sound file or corrupt data");

		int32_t tmp;

		readHeaderField(f,tmp);
		if(tmp>CURRENT_FORMAT_VERSION)
			throw runtime_error(string(__func__)+" -- version of format is too great");
		
		readHeaderField(f,tmp);
		unsigned channelCount=tmp;

		readHeaderField(f,tmp);
		unsigned sampleRate=tmp;

		readHeaderField(f,tmp);
		//unsigned bits=tmp;

		readHeaderField(f,tmp);
		Data_Style=(RezDataStyles)tmp;

		unsigned size=(CPath(filename).getSize()-ftell(f))/(channelCount*sizeof(int16_t));


		sound->createWorkingPoolFile(filename,sampleRate,channelCount,size);

		for(unsigned t=0;t<channelCount;t++)
			accessers[t]=new CRezPoolAccesser(sound->getAudio(t));


		int16_t buffer[4096];
		size_t count=size/4096+1;
		for(unsigned c=0;c<channelCount;c++)
		{
			CRezPoolAccesser &accesser=*(accessers[c]);
			sample_pos_t pos=0;
			for(size_t t=0;t<count;t++)
			{
				const size_t chunkSize=  (t==count-1 ) ? size%4096 : 4096;
				if(chunkSize!=0)
				{
					if(fread(buffer,sizeof(int16_t),chunkSize,f)!=chunkSize)
						throw runtime_error(string(__func__)+" -- error reading audio data -- "+strerror(errno));

					for(size_t i=0;i<chunkSize;i++)
						accesser[pos++]=convert_sample<int16_t,sample_t>(buffer[i]);
				}
			}
		}
		
		for(auto &accesser : accessers)
		{
			delete accesser;
			accesser=nullptr;
		}

		fclose(f);f=nullptr;
	}
	catch(...)
	{
		if(f!=nullptr)
			fclose(f);

		for(auto &accesser : accessers)
			delete accesser;
		throw;
	}
	return true;
}

bool Cold_rezSoundTranslator::onSaveSound(const string /*filename*/,const CSound * /*sound*/,const sample_pos_t /*saveStart*/,const sample_pos_t /*saveLength*/,bool /*useLastUserPrefs*/) const
{
	throw runtime_error(string(__func__)+" -- support for saving the ancient ReZound format is not implemented");
}


bool Cold_rezSoundTranslator::handlesExtension(const string /*extension*/,const string /*filename*/) const
{
	return false;
}

bool Cold_rezSoundTranslator::supportsFormat(const string filename) const
{
	bool oldFormat=false;

	FILE *f=fopen(filename.c_str(),"rb");
	if(f!=nullptr)
	{
		char buffer[5]={0};
		if(fread(buffer,1,4,f)==4 && strncmp(buffer,"sNdF",4)==0)
			oldFormat=true;
		fclose(f);
	}

	return oldFormat;
}

const vector<string> Cold_rezSoundTranslator::getFormatNames() const
{
	vector<string> names;
	names.push_back("Old ReZound Format");

	return names;
}

const vector<vector<string> > Cold_rezSoundTranslator::getFormatFileMasks() const
{
	vector<vector<string> > list;

	vector<string> fileMasks;
	fileMasks.push_back("*.rez");
	list.push_back(fileMasks);

	return list;
}

const vector<SoundFormat> Cold_rezSoundTranslator::getFormats() const
{
	vector<SoundFormat> formats=ASoundTranslator::getFormats();
	for(auto &format : formats)
	{
		format.id="old_rez";
		format.canSave=false;
	}
	return formats;
}

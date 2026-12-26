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

#include "ASoundTranslator.h"
#include "CSound.h"
#include "AStatusComm.h"
#include "AFrontendHooks.h"
#include "settings.h"

#include <stdexcept>
#include <set>

#include <CNestedDataFile/CNestedDataFile.h>

// --- SaveOption --------------------------------------------------

SaveOption SaveOption::choice(const string key,const string label,const vector<string> &choices,int defaultIndex,const string tip)
{
	SaveOption o;
	o.type=tChoice;
	o.key=key;
	o.label=label;
	o.tip=tip;
	o.choices=choices;
	o.minValue=0;
	o.maxValue=(int)choices.size()-1;
	o.value=defaultIndex;
	return o;
}

SaveOption SaveOption::integer(const string key,const string label,int minValue,int maxValue,int defaultValue,const string units,const string tip)
{
	SaveOption o;
	o.type=tInteger;
	o.key=key;
	o.label=label;
	o.tip=tip;
	o.units=units;
	o.minValue=minValue;
	o.maxValue=maxValue;
	o.value=defaultValue;
	return o;
}

SaveOption SaveOption::boolean(const string key,const string label,bool defaultValue,const string tip)
{
	SaveOption o;
	o.type=tBoolean;
	o.key=key;
	o.label=label;
	o.tip=tip;
	o.minValue=0;
	o.maxValue=1;
	o.value=defaultValue ? 1 : 0;
	return o;
}

const SaveOption &findSaveOption(const SaveOptions &options,const string key)
{
	for(size_t t=0;t<options.size();t++)
	{
		if(options[t].key==key)
			return options[t];
	}
	throw runtime_error(string(__func__)+" -- internal error -- no save option with key: "+key);
}

vector<const ASoundTranslator *> ASoundTranslator::registeredTranslators;

ASoundTranslator::ASoundTranslator()
{
}

ASoundTranslator::~ASoundTranslator()
{
}

bool ASoundTranslator::loadSound(const string filename,CSound *sound) const
{
	try
	{
		CSoundLocker sl(sound, true);

		// use working file if it exists
		if(!sound->createFromWorkingPoolFileIfExists(filename))
		{
			sound->enableCueAdjustmentsOnSpaceChanges(false);
			if(!onLoadSound(filename,sound))
			{
				sound->closeSound(); // this removes the working poolfile
				return false; // cancelled
			}

			sound->setIsModified(false);
		}

		// ??? could check various other things
		if(!sound->poolFile.isOpen())
			throw runtime_error(string(__func__)+" -- internal error -- no pool file was open after loading file");

		sound->enableCueAdjustmentsOnSpaceChanges(true);
	}
	catch(...)
	{
		sound->enableCueAdjustmentsOnSpaceChanges(true);
		throw;
	}
	return true;
}

bool ASoundTranslator::saveSound(const string filename,const CSound *sound,bool useLastUserPrefs) const
{
	return saveSound(filename,sound,0,sound->getLength(),useLastUserPrefs);
}

bool ASoundTranslator::saveSound(const string filename,const CSound *sound,const sample_pos_t saveStart,const sample_pos_t saveLength,bool useLastUserPrefs) const
{
	CSoundLocker sl(sound, false);
	/*
	 * ??? A nice feature that would be good now that saving a file can be cancelled
	 * is for onSaveSound to be passed two files.. one to display in error msgs and on dialogs and such
	 * and another to actually write to.. then this code would do a move after everything was successful.
	 * The only problem might be running out of space... Perhaps if space is low, or there isn't
	 * enough for raw PCM size on that directory, then I should prompt the user
	 *
	 * Another solution is to rename the current file that exists and then do the same.. when the 
	 * save is successful, delete the original, or if the save is cancelled, then rename the original
	 * back again.
	 *
	 * ESPECIALLY since saving a file can be cancelled thus killing the original
	 */

	if(saveLength>sound->getLength() || (sound->getLength()-saveLength)<saveStart)
		throw runtime_error(string(__func__)+" -- invalid saveStart and saveLength range: from "+istring(saveStart)+" for "+istring(saveLength));

	bool ret=onSaveSound(filename,sound,saveStart,saveLength,useLastUserPrefs);
	return ret;
}

// --- static methods --------------------------------------------

/* just a thought: ???
	This method could be given some abstract stream class pointer instead 
	of a filename which could access a file or a network URL.   Then the 
	translators would also have to be changed to read from that stream 
	instead of the file, and libaudiofile et al  would at this point in 
	time have trouble doing that.
*/

#include <CPath.h>
const ASoundTranslator *ASoundTranslator::findTranslator(const string filename,bool byExtensionOnly,bool isRaw)
{
	if(registeredTranslators.size()<=0)
		buildRegisteredTranslatorsVector();

	const ASoundTranslator *rawTranslator=findRawTranslator();

	if(isRaw && rawTranslator)
		return rawTranslator;

	if(!byExtensionOnly)
	{
		/* 'regular file' stuff deals with Sample Dump Standard being opened from /dev/midi */
		/* it's not perfect.. it would be best to know if the file being opened is a midi device for sure */
		CPath path(filename);
		if(path.exists() && path.isRegularFile())
		{ // try to determine from the contents of the file
			for(size_t t=0;t<ASoundTranslator::registeredTranslators.size();t++)
			{
				if(ASoundTranslator::registeredTranslators[t]->supportsFormat(filename))
					return ASoundTranslator::registeredTranslators[t];
			}
		}
	}

	// either file doesn't exist or no supportsFormat was implemented and recognized it, so attempt to determine the translater based on the file extension
	const string extension=istring(CPath(filename).extension()).lower();
	for(size_t t=0;t<ASoundTranslator::registeredTranslators.size();t++)
	{
		if(ASoundTranslator::registeredTranslators[t]->handlesExtension(extension,filename))
			return ASoundTranslator::registeredTranslators[t];
	}

	// if raw translator exists, ask the user if they want to use it
	if(rawTranslator)
	{
		if(Question(_("No handler found to support the format for ")+filename+"\n"+_("Would you like to use a raw format?"),yesnoQues)==yesAns)
			return rawTranslator;
	}

	throw runtime_error(string(__func__)+_(" -- unhandled format/extension for the filename")+" '"+filename+"'");
}

// find a translator that handles raw formats, or return NULL if none is found
const ASoundTranslator *ASoundTranslator::findRawTranslator()
{
	for(size_t t=0;t<ASoundTranslator::registeredTranslators.size();t++)
	{
		if(ASoundTranslator::registeredTranslators[t]->handlesRaw())
			return ASoundTranslator::registeredTranslators[t];
	}
	return nullptr;
}

const vector<const ASoundTranslator *> ASoundTranslator::getTranslators()
{
	if(registeredTranslators.size()<=0)
		buildRegisteredTranslatorsVector();
	return registeredTranslators;
}

const vector<string> ASoundTranslator::getFlatFormatList()
{
	if(registeredTranslators.size()<=0)
		buildRegisteredTranslatorsVector();

	vector<string> v;
	for(size_t t=0;t<registeredTranslators.size();t++)
	{
		const vector<SoundFormat> formats=registeredTranslators[t]->getFormats();
		for(size_t i=0;i<formats.size();i++)
		{
			if(!formats[i].canSave)
				continue;
			for(size_t k=0;k<formats[i].extensions.size();k++)
				v.push_back(formats[i].extensions[k]+" ["+formats[i].name+"]");
		}
	}

	return v;
}

const vector<SoundFormat> ASoundTranslator::getFormats() const
{
	const vector<string> names=getFormatNames();
	const vector<vector<string> > fileMasks=getFormatFileMasks();
	vector<SoundFormat> formats;
	for(size_t i=0;i<names.size();i++)
	{
		SoundFormat f;
		f.name=names[i];
		for(size_t k=0;k<fileMasks[i].size();k++)
		{
			// only masks in the form "*.ext" name an extension
			if(fileMasks[i][k].substr(0,2)=="*.")
				f.extensions.push_back(fileMasks[i][k].substr(2));
		}
		f.id=f.extensions.empty() ? names[i] : f.extensions[0];
		formats.push_back(f);
	}
	return formats;
}

bool ASoundTranslator::getSaveOptions(const SoundFormat &format,SaveOptions &options,bool useLastUserPrefs)
{
	// formats the user has been prompted for during this session
	static set<string> promptedFormats;

	const string keyPrefix="SaveOptions" DOT format.id;

	// replace the defaults with the values chosen last time
	if(gSettingsRegistry)
	{
		for(size_t t=0;t<options.size();t++)
		{
			SaveOption &o=options[t];
			const string key=keyPrefix DOT o.key;
			if(o.fromSound || gSettingsRegistry->keyExists(key)!=CNestedDataFile::ktValue)
				continue;
			if(o.type==SaveOption::tChoice)
			{ // choices are remembered by name since the list can differ between builds
				const string value=gSettingsRegistry->getValue<string>(key);
				for(size_t i=0;i<o.choices.size();i++)
				{
					if(o.choices[i]==value)
						o.value=(int)i;
				}
			}
			else
			{
				const int value=gSettingsRegistry->getValue<int>(key);
				if(value>=o.minValue && value<=o.maxValue)
					o.value=value;
			}
		}
	}

	if(options.empty() || !gFrontendHooks)
		return true;

	if(useLastUserPrefs && promptedFormats.count(format.id))
		return true;

	if(!gFrontendHooks->promptForSaveOptions(format,options))
		return false;
	promptedFormats.insert(format.id);

	if(gSettingsRegistry)
	{
		for(size_t t=0;t<options.size();t++)
		{
			const SaveOption &o=options[t];
			const string key=keyPrefix DOT o.key;
			if(o.type==SaveOption::tChoice)
			{
				if(o.value>=0 && (size_t)o.value<o.choices.size())
					gSettingsRegistry->setValue<string>(key,o.choices[o.value]);
			}
			else
				gSettingsRegistry->setValue<int>(key,o.value);
		}
	}

	return true;
}


// === Register Implemented Sound Translators ===========================================

#include "CrezSoundTranslator.h"
#include "Cold_rezSoundTranslator.h"
#include "CMIDISDSSoundTranslator.h"
#include "ClibavSoundTranslator.h"
#include "CvoxSoundTranslator.h"
#include "CrawSoundTranslator.h"
void ASoundTranslator::buildRegisteredTranslatorsVector()
{
	registeredTranslators.clear();

	// the order matters: the first whose supportsFormat() recognizes a file
	// loads it, so the ones that check for a signature come before libav,
	// which recognizes almost anything

	static const CrezSoundTranslator rezSoundTranslator;
	registeredTranslators.push_back(&rezSoundTranslator);

	static const Cold_rezSoundTranslator old_rezSoundTranslator;
	registeredTranslators.push_back(&old_rezSoundTranslator);

	static const CMIDISDSSoundTranslator MIDISDSSoundTranslator;
	registeredTranslators.push_back(&MIDISDSSoundTranslator);

	static const ClibavSoundTranslator libavSoundTranslator;
	registeredTranslators.push_back(&libavSoundTranslator);

	if(CvoxSoundTranslator::checkForApp())
	{
		static const CvoxSoundTranslator voxSoundTranslator;
		registeredTranslators.push_back(&voxSoundTranslator);
	}

	static const CrawSoundTranslator rawSoundTranslator;
	registeredTranslators.push_back(&rawSoundTranslator);
}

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

#ifndef __ASoundTranslator_H__
#define __ASoundTranslator_H__

#include "../../config/common.h"

#include <string>
#include <vector>

#include "CSound_defs.h"

/*
 * Describes one file format a translator handles, so the frontend and the
 * rest of the backend don't need format-specific knowledge.
 */
struct SoundFormat
{
	enum CueSupport
	{
		csNone,		// cues are not saved
		csApproximate,	// cues are saved, but positions may be rounded (e.g. to milliseconds)
		csExact		// cues are saved at their exact sample positions
	};

	SoundFormat() : canLoad(true), canSave(true), cueSupport(csNone), notesSupport(false) {}
	SoundFormat(const string _id,const string _name,const vector<string> _extensions,bool _canLoad,bool _canSave,CueSupport _cueSupport,bool _notesSupport) :
		id(_id), name(_name), extensions(_extensions), canLoad(_canLoad), canSave(_canSave), cueSupport(_cueSupport), notesSupport(_notesSupport) {}

	string id;			// stable identifier (e.g. "wav"); used as a settings key
	string name;			// name shown to the user (e.g. "Wave/RIFF")
	vector<string> extensions;	// lowercase, without the dot; the first is the preferred one
	bool canLoad;
	bool canSave;
	CueSupport cueSupport;
	bool notesSupport;
};

/*
 * One user-settable parameter for saving a format (e.g. bit rate).  A
 * translator describes its parameters with these and the frontend renders
 * them generically (AFrontendHooks::promptForSaveOptions), so a new format
 * or parameter needs no frontend code.
 */
struct SaveOption
{
	enum Types
	{
		tChoice,	// value is an index into choices
		tInteger,	// value is in [minValue,maxValue]
		tBoolean	// value is 0 or 1
	};

	SaveOption() : type(tBoolean), minValue(0), maxValue(1), value(0), fromSound(false) {}

	static SaveOption choice(const string key,const string label,const vector<string> &choices,int defaultIndex,const string tip="");
	static SaveOption integer(const string key,const string label,int minValue,int maxValue,int defaultValue,const string units="",const string tip="");
	static SaveOption boolean(const string key,const string label,bool defaultValue,const string tip="");

	Types type;
	string key;		// stable identifier (e.g. "bit_rate"); used as a settings key
	string label;		// shown to the user; must be unique among a format's options
	string tip;
	string units;		// tInteger only
	vector<string> choices;	// tChoice only
	int minValue,maxValue;	// tInteger only
	int value;		// current value; set to the default before prompting
	bool fromSound;		// the default describes the sound being saved (e.g. its original sample format), so the value the user chose last time doesn't replace it
};
typedef vector<SaveOption> SaveOptions;

// returns the option with the given key, or throws
const SaveOption &findSaveOption(const SaveOptions &options,const string key);

class ASoundTranslator
{
public:
	ASoundTranslator();
	virtual ~ASoundTranslator();

	/* 
	 * Normally returns true, or return false if cancelled.
	 */
	bool loadSound(const string filename,CSound *sound) const;

	/*
	 * Normally returns true, or return false if cancelled.
	 * useLastUserPrefs says: if possible, avoid prompting the user for saving 
	 * preferences (i.e. compression type, audio format, etc) and use the last 
	 * user chosen set of information.
	 */
	bool saveSound(const string filename,const CSound *sound,bool useLastUserPrefs=false) const;
	bool saveSound(const string filename,const CSound *sound,const sample_pos_t saveStart,const sample_pos_t saveLength,bool useLastUserPrefs=false) const;

	// filename is passed, but that is just because sometimes at the point at which we want to let the extension determine the format, the filename might also help determine it too
	virtual bool handlesExtension(const string extension,const string filename) const=0;
	virtual bool supportsFormat(const string filename) const=0; // this will only get called iff the file exists and is a regular file
	virtual bool handlesRaw() const { return(false); }	// only the raw translator implementation should override this to return true

	virtual const vector<string> getFormatNames() const=0;			// return a list of format names than this derivation handles
	virtual const vector<vector<string> > getFormatFileMasks() const=0;	// return a group of filemasks for each format name that is supported (i.e. "*.wav")

	// describes each format this translator handles; the default builds the list
	// from getFormatNames() and getFormatFileMasks(), marking each as loadable and saveable
	virtual const vector<SoundFormat> getFormats() const;

	// returns a translator object that can handle loading the given file (detected either by the file contents or filename extention)
	// an exception is thrown if no translator can handle it
	// ??? perhaps I should have some enum here which indicates a desired format incase the extension is non-standard
	static const ASoundTranslator *findTranslator(const string filename,bool byExtensionOnly,bool isRaw);

	static const ASoundTranslator *findRawTranslator();
	static const vector<const ASoundTranslator *> getTranslators();
	static const vector<string> getFlatFormatList(); // returns a flattened list of every saveable extension followed by a " [" then the format name then "]'

protected:

	/*
	 * Gets the options for saving the given format.  options holds the
	 * defaults on entry.  Values the user chose last time (remembered in
	 * the settings registry) replace the defaults, then the user is
	 * prompted unless useLastUserPrefs is true and the user was already
	 * prompted for this format during this session.  Returns false if the
	 * user cancelled.
	 */
	static bool getSaveOptions(const SoundFormat &format,SaveOptions &options,bool useLastUserPrefs);

	// ??? It might make sense to swap the return values of these before anyone codes
		// these should return true normally, or they should return false if cancelled
	virtual bool onLoadSound(const string filename,CSound *sound) const=0;
	virtual bool onSaveSound(const string filename,const CSound *sound,const sample_pos_t saveStart,const sample_pos_t saveStop,bool useLastUserPrefs) const=0;

private:
	// this vectors is to be a list of all implemented (and enabled) ASoundTranslator derived classes
	static vector<const ASoundTranslator *> registeredTranslators;
	static void buildRegisteredTranslatorsVector();

};

#endif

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

#ifndef __backend_setting_H__
#define __backend_setting_H__

#include "../../config/common.h"

#include <string>
using namespace std;

/*
 * This is a repository to which settings can be saved
 */
#include <config/CConfigFile.h>
extern CConfigFile *gSettingsRegistry;
#define GET_SETTING(key,variable,type)					\
	if(gSettingsRegistry->exists((key))==CDataTree::ktValue)	\
		variable=gSettingsRegistry->get<type>((key),variable);

/*
 * Used to store macros that the user defines
 */
extern CConfigFile *gUserMacroStore;

/*
 * Used to store key bindings to actions that the user defines, or that may be defined by default
 */
extern CConfigFile *gKeyBindingsStore;		// reads gDefaultKeyBindingsStore for keys it doesn't have
extern const CConfigFile *gDefaultKeyBindingsStore;


/*
 * This is the directory that a open/save dialog should open to
 */
extern string gPromptDialogDirectory;


/*
 * These are the paths to the /usr/share/rezound or ~/.config/rezound directories
 */
extern string gUserConfigDirectory;		// "$XDG_CONFIG_HOME/rezound", by default "~/.config/rezound"
extern string gLegacyUserDataDirectory;		// "~/.rezound", where older versions kept the files gUserConfigDirectory has now
extern string gSysDataDirectory;		// "/usr/share/rezound" (or from whereever the --prefix was set)

/*
 * Opens name.json in gUserConfigDirectory.  If it doesn't exist but
 * gLegacyUserDataDirectory has name.dat, from an older version, that is
 * converted to it first (and left in place).  If the file can't be read,
 * this reports the error and returns a CConfigFile with no file, so the
 * unreadable one is never overwritten.
 */
CConfigFile *openUserConfigFile(const string name);

// if the value of gSysDataDirectory+"/" is a prefix of filename, then replace with "$share/"
const string encodeFilenamePresetParameter(const string filename);
// if the "$share/" is a prefix of filename, then replace with the value of gSysDataDirectory
const string decodeFilenamePresetParameter(const string filename);


extern CConfigFile *gUserPresetsFile;		// gUserConfigDirectory+"/presets.json"
extern CConfigFile *gSysPresetsFile;		// gSysDataDirectory+"/presets.json"


extern string gDefaultAudioMethod;		// contains the value of the --audio-method=... argument

// the desired output device parameters to try to open with
extern unsigned gDesiredOutputSampleRate;	// defaulted to 44100
extern unsigned gDesiredOutputChannelCount;	// defaulted to 2
extern int gDesiredOutputBufferCount;		// defaulted to 2
extern unsigned gDesiredOutputBufferSize;	// defaulted to 2048 (in frames)

#ifdef ENABLE_OSS
// the OSS devices to use 
extern string gOSSOutputDevice;			// defaulted to "/dev/dsp"
extern string gOSSInputDevice;			// defaulted to "/dev/dsp"
#endif
#ifdef ENABLE_ALSA
// the ALSA devices to use 
extern string gALSAOutputDevice;		// defaulted to "hw:0"
extern string gALSAInputDevice;			// defaulted to "hw:0"
#endif
#ifdef ENABLE_PORTAUDIO
// the PortAudio devices to use
extern int gPortAudioOutputDevice;		// defaulted to 0
extern int gPortAudioInputDevice;		// defaulted to 0
#endif
#ifdef ENABLE_JACK
// the JACK port names to use
extern string gJACKOutputPortNames[64];
extern string gJACKInputPortNames[64];
#endif

extern string gLADSPAPath;


// This specifies the directory to first try to put working files into
extern string gPrimaryWorkDir;			// defaulted to ""

// This specifies the directory to fall back to if we cannot write
// to gPrimaryWorkDir nor the directory where we're loading a file from, 
// or if it's on a nearly full file system
extern string gFallbackWorkDir;			// defaulted to /tmp


// This specifies where to open the clipboard poolfiles
extern string gClipboardDir;			// defaulted to /tmp

// This specifies the prefix on the filename used for the clipboard pool files
extern string gClipboardFilenamePrefix;

// specifies an index into AAction::clipboards which specifies which clipboard 
// should be used for the subsequent edit operations which use a clipboard
extern size_t gWhichClipboard;


// this is the max number of reopen items to keep in the reopen history
extern size_t gMaxReopenHistory; 		// defaulted to 16


/*
 * dealing when loopType is ltLoopSkipMost
 * Specifies how much time should be played before skipping past the middle to (this much also before) the loop point
 */
extern float gSkipMiddleMarginSeconds;
/*
 * dealing when loopType is ltLoopSkipMost or ltLoopGapBeforeRepeat
 * Specifies how long the skip is when skipping the middle when looping or how long the gap is when inserting a gap before repeating
 */
extern float gLoopGapLengthSeconds;

/*
 * This value is added to the current play position (in seconds) when it is reported to an action
 *    Useful for making the Add Cue While Playing action more precise
 */
extern float gPlayPositionShift;


/*
 * How to create a cue that is added with the "Add Cue While Playing" action
 */
extern string gAddCueWhilePlaying_CueName;
extern bool gAddCueWhilePlaying_Anchored;

/*
 * How to create a cue that is added with the add cue at click action
 */
extern string gAddCueAtClick_CueName;
extern bool gAddCueAtClick_Anchored;


/*
 * settings pertaining to audio level meters and frequency analyzer
 */
extern unsigned gMeterUpdateTime;	// the number of milliseconds before update the audio level meters again

extern bool gLevelMetersEnabled;	// flag whether the level meters are enabled
extern unsigned gMeterRMSWindowTime;	// the number of milliseconds of audio that the RMS should do a moving average on (normally 10-1000 milliseconds)
extern unsigned gMaxPeakFallDelayTime;	// the number of milliseconds before the max peak indicators should hold before falling
extern double gMaxPeakFallRate;		// (no longer used: the level meters' held peaks fall a fixed number of dB per second)

extern bool gStereoPhaseMetersEnabled;	// flag whether the stereo phase meters are enabled
extern unsigned gStereoPhaseMeterPointCount;	// no longer used: the stereo phase meters plot all the audio played
extern bool gStereoPhaseMeterUnrotate; // no longer used: the stereo phase meters are always upright (mono is vertical)
extern unsigned gStereoPhaseMeterFadeTime; // milliseconds for what the stereo phase meters plot to fade to a tenth

extern bool gFrequencyAnalyzerEnabled;	// flag whether the frequency analyzer is enabled
extern unsigned gAnalyzerPeakFallDelayTime;	// the number of milliseconds before the analyzer peaks should hold before falling
extern double gAnalyzerPeakFallRate;	// no longer used: the analyzer's held peaks fall a fixed number of dB per second



/*
 * Setting for how to cross fade the edges
 */
enum CrossfadeEdgesTypes
{
	cetNone=0,	// do no crossfading of the edges


	// - blend with the data existing near the inner sides of the edges	...|<- ... ->|...
	// - this causes no change to the data outside of the selection except
	//   when the new selection after the action is made shorter than the 
	//   crossfade start time (i.e. a delete). 
	//		...|...|... --paste_action--> ...|X...X|... <- crossfade after action
	//		...|...|... --delete_action--> ...|X... <- crossfade after action
	cetInner=1,


	// - blend with the data existing just outside the selection		... ->| ... |<- ...
	// - this lessens the amount of space outside the selection because it was
	//   blended with the data inside the selection after the action has occured
	//		...|...|... --paste_action--> ...X|...|X... <- crossfade after action
	cetOuter=2
};
extern CrossfadeEdgesTypes gCrossfadeEdges;
extern float gCrossfadeStartTime;
extern float gCrossfadeStopTime;
enum CrossfadeFadeMethods { cfmLinear=0, cfmParabolic=1, cfmEqualPower=2 };
extern CrossfadeFadeMethods gCrossfadeFadeMethod;

/*
 * Functions to call to read/write these vars to stable storage
 */
void readBackendSettings();
void writeBackendSettings();


/*
 * For lack of a better place, here is defined the registry of action factories
 */
#include <map>
class AActionFactory;
extern map<string,AActionFactory *> gRegisteredActionFactories;

#endif

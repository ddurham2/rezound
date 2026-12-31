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

#include "settings.h"

#include <stddef.h>
#include <stdlib.h> // for getenv
#include <sys/stat.h> // for mkdir

#include <istring>

CConfigFile *gSettingsRegistry=nullptr;

CConfigFile *gUserMacroStore=nullptr;

CConfigFile *gKeyBindingsStore=nullptr;
const CConfigFile *gDefaultKeyBindingsStore=nullptr;


string gPromptDialogDirectory="";


string gUserConfigDirectory="";
string gLegacyUserDataDirectory="";
string gSysDataDirectory="";

const string encodeFilenamePresetParameter(const string _filename)
{
	string filename=_filename;
	if(gSysDataDirectory!="" && filename.find(gSysDataDirectory+"/")==0)
		filename.replace(0,gSysDataDirectory.size(),"$share");
	return filename;
}

const string decodeFilenamePresetParameter(const string _filename)
{
	string filename=_filename;
	if(gSysDataDirectory!="" && filename.find("$share/")==0)
		filename.replace(0,6,gSysDataDirectory);
	return filename;
}


CConfigFile *gUserPresetsFile=nullptr;
CConfigFile *gSysPresetsFile=nullptr;


string gDefaultAudioMethod="";

unsigned gDesiredOutputSampleRate=44100;
unsigned gDesiredOutputChannelCount=2;
int gDesiredOutputBufferCount=2;
unsigned gDesiredOutputBufferSize=2048; // in frames (must be a power of 2)


#ifdef ENABLE_OSS
string gOSSOutputDevice="/dev/dsp";
string gOSSInputDevice="/dev/dsp";
#endif
#ifdef ENABLE_ALSA
string gALSAOutputDevice="hw:0";
string gALSAInputDevice="hw:0";
#endif
#ifdef ENABLE_PORTAUDIO
int gPortAudioOutputDevice=0;
int gPortAudioInputDevice=0;
#endif
#ifdef ENABLE_JACK
string gJACKOutputPortNames[64];
string gJACKInputPortNames[64];
#endif


string gLADSPAPath="";


string gFallbackWorkDir="/tmp"; // ??? would be something else on non-unix platforms
string gPrimaryWorkDir="";


string gClipboardDir="/tmp"; // ??? would be something else on non-unix platforms
string gClipboardFilenamePrefix="rezclip";
size_t gWhichClipboard=0;


size_t gMaxReopenHistory=16;


float gSkipMiddleMarginSeconds=2.0;
float gLoopGapLengthSeconds=0.75;

float gPlayPositionShift=-0.08; // a guess at latency between hearing and where it would place the cue

string gAddCueWhilePlaying_CueName="";
bool gAddCueWhilePlaying_Anchored=false;

string gAddCueAtClick_CueName="";
bool gAddCueAtClick_Anchored=false;


unsigned gMeterUpdateTime=50;

bool gLevelMetersEnabled=true;
unsigned gMeterRMSWindowTime=200;
unsigned gMaxPeakFallDelayTime=1500;
double gMaxPeakFallRate=0.02;

bool gStereoPhaseMetersEnabled=true;
unsigned gStereoPhaseMeterPointCount=100;
bool gStereoPhaseMeterUnrotate=true;
unsigned gStereoPhaseMeterFadeTime=500;

bool gFrequencyAnalyzerEnabled=true;
unsigned gAnalyzerPeakFallDelayTime=1500;
double gAnalyzerPeakFallRate=0.025;


CrossfadeEdgesTypes gCrossfadeEdges=cetInner;
float gCrossfadeStartTime=10.0;	 // default 20ms crossfade time
float gCrossfadeStopTime=10.0;
CrossfadeFadeMethods gCrossfadeFadeMethod=cfmLinear;



map<string,AActionFactory *> gRegisteredActionFactories;

// ----------------------------------------------------------------------------

#include "AStatusComm.h"
#include "AFrontendHooks.h"
#include "CSound_defs.h"

#include <stdio.h>

#include <stdexcept>

#include <CPath.h>
#include <config/CConfigFile.h>
#include <convertLegacyConfig.h>

CConfigFile *openUserConfigFile(const string name)
{
	const string filename=gUserConfigDirectory+"/"+name+".json";
	const string legacyFilename=gLegacyUserDataDirectory+"/"+name+".dat";

	if(!CPath(filename).exists() && CPath(legacyFilename).exists())
	{
		try
		{
			const CDataTree converted=convertLegacyConfigFile(legacyFilename);
			CConfigFile *f=new CConfigFile(filename);
			try
			{
				CConfigFile::Writer w=f->edit();
				w.data().setJSON(converted.json());
				w.commit();
			}
			catch(...)
			{
				delete f;
				throw;
			}
			printf("converted %s to %s (the old file is left as it was)\n",legacyFilename.c_str(),filename.c_str());
			return f;
		}
		catch(exception &e)
		{
			Error(string("Error converting ")+legacyFilename+" to "+filename+" -- "+e.what()+"\n\nStarting with an empty "+filename);
		}
	}

	try
	{
		return new CConfigFile(filename);
	}
	catch(exception &e)
	{
		Error(string("Error reading ")+filename+" -- "+e.what()+"\n\nChanges to it won't be saved until it is fixed or removed");
		return new CConfigFile();
	}
}

/* read backend setting variables with the exception of gUserDataDir */
void readBackendSettings()
{
	// a change to a settings file that couldn't be saved is reported to the user
	CConfigFile::setSaveErrorHandler([](const string &message) { Error(string("Error saving settings -- ")+message); });

	// make sure that ~/.config/rezound exists
	{
		const char *xdgConfigHome=getenv("XDG_CONFIG_HOME");
		const string configHome=(xdgConfigHome!=nullptr && xdgConfigHome[0]=='/') ? string(xdgConfigHome) : string(getenv("HOME"))+"/.config";
		gUserConfigDirectory=configHome+"/rezound";
		for(const string &dir:{configHome,gUserConfigDirectory})
		{
			if(mkdir(dir.c_str(),0700)!=0 && errno!=EEXIST)
				throw runtime_error(string(__func__)+" -- error creating "+dir+" -- "+strerror(errno));
		}
	}
	gLegacyUserDataDirectory=string(getenv("HOME"))+"/.rezound";

	gSettingsRegistry=openUserConfigFile("registry");
	{ // older versions kept the Qt frontend's settings under other keys (remove this with src/deprecated)
		CConfigFile::Writer w=gSettingsRegistry->edit();
		if(upgradeRegistryKeys(w.data()))
			printf("moved the settings under Qt4 and FOX in %s/registry.json to Qt\n",gUserConfigDirectory.c_str());
		else
			w.ignore();
	}

	// determine where the share data is located
	{
		// first try env var
		const char *rezShareEnvVar=getenv("REZ_SHARE_DIR");
		if(rezShareEnvVar!=nullptr && CPath(rezShareEnvVar).exists())
		{
			printf("using environment variable $REZ_SHARE_DIR='%s' to override normal setting for share data direcory\n",rezShareEnvVar);
			gSysDataDirectory=rezShareEnvVar;
		}
		// next try the source directory where the code was built
		else if(CPath(SOURCE_DIR"/share").exists())
			gSysDataDirectory=SOURCE_DIR"/share";
		// next try the registry setting
		// TODO this needs to be something we can alter at install time.. at least the whole prefix may need to be re-written or simply computed from the location of the binary.. and let all values which are based on prefix use the variable rather than hardcoding it.. rather, hardcode a single instance of prefix within the binary or none.. and always compute based on binary location?.. unless it was specified at configure time.. actually need it to not be configurable if we're going to assume relative path from binary
		else if(gSettingsRegistry->exists("shareDirectory") && CPath(gSettingsRegistry->get<string>("shareDirectory",{})).exists())
			gSysDataDirectory=gSettingsRegistry->get<string>("shareDirectory",{});
		// finally fall back on the #define set by configure saying where ReZound will be installed
		else
			gSysDataDirectory=DATA_DIR"/rezound";

		recheckShareDataDir:

		string checkFile=gSysDataDirectory+istring(CPath::dirDelim)+"presets.json";

		// now, if the presets.json file doesn't exist in the share data dir, ask for a setting
		if(!CPath(checkFile).exists())
		{
			if(Question("presets.json not found in share data dir, '"+gSysDataDirectory+"'.\n  Would you like to manually select the share data directory directory?",yesnoQues)==yesAns)
			{
				gFrontendHooks->promptForDirectory(gSysDataDirectory,"Select Share Data Directory");
				goto recheckShareDataDir;
			}
		}

		// fully qualify the share data directory
		gSysDataDirectory=CPath(gSysDataDirectory).realPath();

		printf("using path '%s' for share data directory\n",gSysDataDirectory.c_str());
	}


	// read the system presets
	const string sysPresetsFilename=gSysDataDirectory+istring(CPath::dirDelim)+"presets.json";
	try
	{
		gSysPresetsFile=new CConfigFile(sysPresetsFilename);
	}
	catch(exception &e)
	{
		gSysPresetsFile=new CConfigFile();
		Error(e.what());
	}

	// and the user's
	gUserPresetsFile=openUserConfigFile("presets");
	
	GET_SETTING("promptDialogDirectory",gPromptDialogDirectory,string)


	GET_SETTING("DesiredOutputSampleRate",gDesiredOutputSampleRate,unsigned)
	GET_SETTING("DesiredOutputChannelCount",gDesiredOutputChannelCount,unsigned)
	GET_SETTING("DesiredOutputBufferCount",gDesiredOutputBufferCount,int)
		gDesiredOutputBufferCount=max(2,gDesiredOutputBufferCount);
	GET_SETTING("DesiredOutputBufferSize",gDesiredOutputBufferSize,unsigned)
		if(gDesiredOutputBufferSize<256 || (gDesiredOutputBufferSize & (gDesiredOutputBufferSize-1)))
			throw runtime_error(string(__func__)+" -- DesiredOutputBufferSize in "+gSettingsRegistry->getFilename()+" must be a power of 2 and >= than 256");


#ifdef ENABLE_OSS
	GET_SETTING("OSSOutputDevice",gOSSOutputDevice,string)
	GET_SETTING("OSSInputDevice",gOSSInputDevice,string)
#endif

#ifdef ENABLE_ALSA
	GET_SETTING("ALSAOutputDevice",gALSAOutputDevice,string)
	GET_SETTING("ALSAInputDevice",gALSAInputDevice,string)
#endif

#ifdef ENABLE_PORTAUDIO
	GET_SETTING("PortAudioOutputDevice",gPortAudioOutputDevice,int)
	GET_SETTING("PortAudioInputDevice",gPortAudioInputDevice,int)
#endif

#ifdef ENABLE_JACK
	// ??? could do these with vector values I suppose
	for(unsigned t=0;t<MAX_CHANNELS;t++)
	{
		GET_SETTING("JACKOutputPortName"+istring(t+1),gJACKOutputPortNames[t],string)
		else
			break;
	}

	for(unsigned t=0;t<MAX_CHANNELS;t++)
	{
		GET_SETTING("JACKInputPortName"+istring(t+1),gJACKInputPortNames[t],string)
		else
			break;
	}
#endif

	GET_SETTING("LADSPA_PATH",gLADSPAPath,string)
	if(gLADSPAPath=="")
	{
		if(getenv("LADSPA_PATH")==nullptr)
		{
    			fprintf(stderr,"Notice: You do not have a LADSPA_PATH environment variable set.  Defaulting to \"/usr/local/lib/ladspa:/usr/lib/ladspa\"\n");
			gLADSPAPath="/usr/local/lib/ladspa:/usr/lib/ladspa";
		}
		else
			gLADSPAPath=mnn(getenv("LADSPA_PATH"));
	}

	// where ReZound should fallback to put working files if it can't write to where it loaded a file from
		// ??? This could be a vector where it would try multiple locations finding one that isn't full or close to full relative to the loaded file size
	GET_SETTING("primaryWorkDir",gPrimaryWorkDir,string)
	GET_SETTING("fallbackWorkDir",gFallbackWorkDir,string)

	GET_SETTING("clipboardDir",gClipboardDir,string)

	GET_SETTING("clipboardFilenamePrefix",gClipboardFilenamePrefix,string)

	GET_SETTING("whichClipboard",gWhichClipboard,size_t)

	GET_SETTING("ReopenHistory" DOT "maxReopenHistory",gMaxReopenHistory,size_t)

	GET_SETTING("skipMiddleMarginSeconds",gSkipMiddleMarginSeconds,float)

	GET_SETTING("loopGapLengthSeconds",gLoopGapLengthSeconds,float)

	GET_SETTING("playPositionShift",gPlayPositionShift,float)

	GET_SETTING("addCueWhilePlaying_CueName",gAddCueWhilePlaying_CueName,string)
	GET_SETTING("addCueWhilePlaying_Anchored",gAddCueWhilePlaying_Anchored,bool)

	GET_SETTING("addCueAtClick_CueName",gAddCueAtClick_CueName,string)
	GET_SETTING("addCueAtClick_Anchored",gAddCueAtClick_Anchored,bool)

	GET_SETTING("Meters" DOT "meterUpdateTime",gMeterUpdateTime,unsigned)

	GET_SETTING("Meters" DOT "Level" DOT "enabled",gLevelMetersEnabled,bool)
	GET_SETTING("Meters" DOT "Level" DOT "RMSWindowTime",gMeterRMSWindowTime,unsigned)
	GET_SETTING("Meters" DOT "Level" DOT "maxPeakFallDelayTime",gMaxPeakFallDelayTime,unsigned)
	GET_SETTING("Meters" DOT "Level" DOT "maxPeakFallRate",gMaxPeakFallRate,double)

	GET_SETTING("Meters" DOT "StereoPhase" DOT "enabled",gStereoPhaseMetersEnabled,bool)
	GET_SETTING("Meters" DOT "StereoPhase" DOT "pointCount",gStereoPhaseMeterPointCount,unsigned)
	GET_SETTING("Meters" DOT "StereoPhase" DOT "unrotate",gStereoPhaseMeterUnrotate,bool)
	GET_SETTING("Meters" DOT "StereoPhase" DOT "fadeTime",gStereoPhaseMeterFadeTime,unsigned)

	GET_SETTING("Meters" DOT "Analyzer" DOT "enabled",gFrequencyAnalyzerEnabled,bool)
	GET_SETTING("Meters" DOT "Analyzer" DOT "peakFallDelayTime",gAnalyzerPeakFallDelayTime,unsigned)
	GET_SETTING("Meters" DOT "Analyzer" DOT "peakFallRate",gAnalyzerPeakFallRate,double)


	if(gSettingsRegistry->exists("crossfadeEdges"))
	{
		gCrossfadeEdges= (CrossfadeEdgesTypes)gSettingsRegistry->get<int>("crossfadeEdges",{});
		gCrossfadeStartTime= gSettingsRegistry->get<float>("crossfadeStartTime",{});
		gCrossfadeStopTime= gSettingsRegistry->get<float>("crossfadeStopTime",{});
		gCrossfadeFadeMethod= (CrossfadeFadeMethods)gSettingsRegistry->get<int>("crossfadeFadeMethod",{});
	}
}

void writeBackendSettings()
{
	CConfigFile::Writer w=gSettingsRegistry->edit();

	w.set<string>("shareDirectory",gSysDataDirectory);
	w.set<string>("promptDialogDirectory",gPromptDialogDirectory);


	w.set<unsigned>("DesiredOutputSampleRate",gDesiredOutputSampleRate);
	w.set<unsigned>("DesiredOutputChannelCount",gDesiredOutputChannelCount);
	w.set<int>("DesiredOutputBufferCount",gDesiredOutputBufferCount);
	w.set<unsigned>("DesiredOutputBufferSize",gDesiredOutputBufferSize);


#ifdef ENABLE_OSS
	w.set<string>("OSSOutputDevice",gOSSOutputDevice);
	w.set<string>("OSSInputDevice",gOSSInputDevice);
#endif

#ifdef ENABLE_PORTAUDIO
	w.set<int>("PortAudioOutputDevice",gPortAudioOutputDevice);
	w.set<int>("PortAudioInputDevice",gPortAudioInputDevice);
#endif

#ifdef ENABLE_JACK
	// ??? could do these with vector<string> values I suppose
	for(unsigned t=0;t<MAX_CHANNELS;t++)
	{
		if(gJACKOutputPortNames[t]!="")
			w.set<string>("JACKOutputPortName"+istring(t+1),gJACKOutputPortNames[t]);
		else
		{
			w.remove("JACKOutputPortName"+istring(t+2));
			break;
		}
	}
	for(unsigned t=0;t<MAX_CHANNELS;t++)
	{
		if(gJACKInputPortNames[t]!="")
			w.set<string>("JACKInputPortName"+istring(t+1),gJACKInputPortNames[t]);
		else
		{
			w.remove("JACKInputPortName"+istring(t+2));
			break;
		}
	}
#endif

	w.set<string>("LADSPA_PATH",gLADSPAPath);

	w.set<string>("primaryWorkDir",gPrimaryWorkDir);
	w.set<string>("fallbackWorkDir",gFallbackWorkDir);

	w.set<string>("clipboardDir",gClipboardDir);
	w.set<string>("clipboardFilenamePrefix",gClipboardFilenamePrefix);
	w.set<size_t>("whichClipboard",gWhichClipboard);

	w.set<size_t>("ReopenHistory" DOT "maxReopenHistory",gMaxReopenHistory);

	w.set<float>("skipMiddleMarginSeconds",gSkipMiddleMarginSeconds);
	w.set<float>("loopGapLengthSeconds",gLoopGapLengthSeconds);

	w.set<float>("playPositionShift",gPlayPositionShift);

	w.set<string>("addCueWhilePlaying_CueName",gAddCueWhilePlaying_CueName);
	w.set<bool>("addCueWhilePlaying_Anchored",gAddCueWhilePlaying_Anchored);

	w.set<string>("addCueAtClick_CueName",gAddCueAtClick_CueName);
	w.set<bool>("addCueAtClick_Anchored",gAddCueAtClick_Anchored);

	w.set<unsigned>("Meters" DOT "meterUpdateTime",gMeterUpdateTime);

	w.set<bool>("Meters" DOT "Level" DOT "enabled",gLevelMetersEnabled);
	w.set<unsigned>("Meters" DOT "Level" DOT "RMSWindowTime",gMeterRMSWindowTime);
	w.set<unsigned>("Meters" DOT "Level" DOT "maxPeakFallDelayTime",gMaxPeakFallDelayTime);
	w.set<double>("Meters" DOT "Level" DOT "maxPeakFallRate",gMaxPeakFallRate);

	w.set<bool>("Meters" DOT "StereoPhase" DOT "enabled",gStereoPhaseMetersEnabled);
	w.set<unsigned>("Meters" DOT "StereoPhase" DOT "pointCount",gStereoPhaseMeterPointCount);
	w.set<bool>("Meters" DOT "StereoPhase" DOT "unrotate",gStereoPhaseMeterUnrotate);
	w.set<unsigned>("Meters" DOT "StereoPhase" DOT "fadeTime",gStereoPhaseMeterFadeTime);

	w.set<bool>("Meters" DOT "Analyzer" DOT "enabled",gFrequencyAnalyzerEnabled);
	w.set<unsigned>("Meters" DOT "Analyzer" DOT "peakFallDelayTime",gAnalyzerPeakFallDelayTime);
	w.set<double>("Meters" DOT "Analyzer" DOT "peakFallRate",gAnalyzerPeakFallRate);

	w.set<int>("crossfadeEdges",(int)gCrossfadeEdges);
	w.set<float>("crossfadeStartTime",gCrossfadeStartTime);
	w.set<float>("crossfadeStopTime",gCrossfadeStopTime);
	w.set<int>("crossfadeFadeMethod",(int)gCrossfadeFadeMethod);
}


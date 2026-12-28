#include "CMacroRecorder.h"

#include "settings.h"
#include "AStatusComm.h"
#include "CActionParameters.h"
#include "AFrontendHooks.h"
#include "CLoadedSound.h"
#include "CSoundPlayerChannel.h"
#include "CSound.h"
#include "AAction.h"
#include "ASoundClipboard.h"

#include <config/CDataTree.h>

CMacroRecorder::CMacroRecorder() :
	recording(false),
	file(nullptr)
{
}

CMacroRecorder::~CMacroRecorder()
{
	// would like to handle an unstopped recording, but it's possible that the CDataTree we know about has been closed..
}


bool CMacroRecorder::isRecording() const
{
	return recording;
}

void CMacroRecorder::startRecording(CConfigFile *_file,const string _macroName)
{
	if(recording)
		throw runtime_error(string(__func__)+" -- already recording");

	macroName=_macroName;
	file=_file;

	key=macroName;

	if(file->exists(key))
	{
		if(Question(_("A macro already exists with the name: ")+macroName+"\n\n"+_("Do you want to overwrite it?"),yesnoQues)==yesAns)
			removeMacro(file,macroName);
		else
			return;
	}

	actionCount=0;
	activeSoundIndex=-1; // indicates to use the active sound
	file->edit().set<unsigned>(key DOT "actionCount",actionCount);

	recording=true;
}

void CMacroRecorder::stopRecording()
{
	if(recording)
	{
		recording=false;

		CConfigFile::Writer w=file->edit();

		// finish up
		if(actionCount<=0)
		{
			Message(_("Nothing was recorded in the macro: ")+macroName);
			w.remove(key);
		}
		else
		{
			// now add the macro name to the selectable list of macro's to play
			auto macroNames=file->get<vector<string> >("MacroNames",{});
			macroNames.push_back(macroName);

			// sort the macro names
			sort(macroNames.begin(),macroNames.end()); 

			// remove duplicates
			macroNames.erase(unique(macroNames.begin(),macroNames.end()),macroNames.end());

			// write new macro name list to file
			w.set<vector<string> >("MacroNames",macroNames);
		}
	}
}

bool CMacroRecorder::pushAction(const string actionName,const CActionParameters *actionParameters,CLoadedSound *loadedSound)
{
	if(!recording)
		throw runtime_error(string(__func__)+" -- not recording");

	if(gRegisteredActionFactories.find(actionName)==gRegisteredActionFactories.end())
	{
		Message(_("The action just performed will not be recorded in your macro.")+string("\n\n")+actionName);
		return true;
	}

	const AActionFactory *actionFactory=gRegisteredActionFactories[actionName];

	// ask the user how they want to handle certain things for this action when the macro is played back
	AFrontendHooks::MacroActionParameters macroActionParameters;
	if(!gFrontendHooks->showMacroActionParamsDialog(actionFactory,macroActionParameters,loadedSound))
		return false;

	const string actionKey=key DOT "action"+istring(actionCount,3,true);

	CConfigFile::Writer w=file->edit();
	w.set<string>(actionKey DOT "actionName",actionName);
	if(activeSoundIndex>=0)
		w.set<size_t>(actionKey DOT "activeSoundIndex",(size_t)activeSoundIndex);
	activeSoundIndex=-1; // and from now out use activeSound (until next pushActiveSoundChange) call
	w.set<bool>(actionKey DOT "askToPromptForActionParametersAtPlayback",macroActionParameters.askToPromptForActionParametersAtPlayback);
	w.set<string>(actionKey DOT "selectedClipboardDescription",AAction::clipboards[gWhichClipboard]->getDescription());
	w.set<bool>(actionKey DOT "selectionPositionsAreApplicable",actionFactory->selectionPositionsAreApplicable);
	if(loadedSound && actionFactory->selectionPositionsAreApplicable)
	{
		// store info for positioning the start and stop positions at playback
		w.set<sample_pos_t>(actionKey DOT "positioning" DOT "startPosition",loadedSound->channel->getStartPosition());
		w.set<sample_pos_t>(actionKey DOT "positioning" DOT "stopPosition",loadedSound->channel->getStopPosition());
		w.set<sample_pos_t>(actionKey DOT "positioning" DOT "audioLength",loadedSound->sound->getLength());
		w.set<unsigned>(actionKey DOT "positioning" DOT "startPosPositioning",macroActionParameters.startPosPositioning);
		w.set<unsigned>(actionKey DOT "positioning" DOT "stopPosPositioning",macroActionParameters.stopPosPositioning);
		w.set<string>(actionKey DOT "positioning" DOT "startPosCueName",macroActionParameters.startPosCueName);
		w.set<string>(actionKey DOT "positioning" DOT "stopPosCueName",macroActionParameters.stopPosCueName);

		// store info about crossfade
		w.set<unsigned>(actionKey DOT "positioning" DOT "crossfadeEdges",gCrossfadeEdges);
		w.set<float>(actionKey DOT "positioning" DOT "crossfadeStartTime",gCrossfadeStartTime);
		w.set<float>(actionKey DOT "positioning" DOT "crossfadeStopTime",gCrossfadeStopTime);
		w.set<unsigned>(actionKey DOT "positioning" DOT "crossfadeFadeMethod",gCrossfadeFadeMethod);
	}

	actionParameters->copyTo(w.data(),actionKey DOT "parameters");

	w.set<unsigned>(key DOT "actionCount",++actionCount);
	return true;
}

void CMacroRecorder::pushActiveSoundChange(size_t index)
{
	activeSoundIndex=(int)index;
}

void CMacroRecorder::popAction(const string actionName)
{
	if(!recording)
		throw runtime_error(string(__func__)+" -- not recording");

	if(gRegisteredActionFactories.find(actionName)==gRegisteredActionFactories.end())
		return; // wouldn't have been recorded

	if(actionCount>0)
	{
		const string actionKey=key DOT "action"+istring(actionCount-1,3,true);
		
		if(file->get<string>(actionKey DOT "actionName",{})==actionName)
		{
			// forget the last action we recorded
			actionCount--;
			CConfigFile::Writer w=file->edit();
			w.remove(actionKey);
			w.set<unsigned>(key DOT "actionCount",actionCount);
		}
		// else otherwise, we didn't add this action for whatever reason (probably wasn't in the action registry)
	}
}

void CMacroRecorder::removeMacro(CConfigFile *file,const string macroName)
{
	// get the current list of macro names
	auto macroNames=file->get<vector<string> >("MacroNames",{});

	// remove the name from the list
	for(auto i=macroNames.begin();i!=macroNames.end();i++)
	{
		if((*i)==macroName)
		{
			i=macroNames.erase(i);
			if(i==macroNames.end()) // still not quite sure about the best way to iterate over a vector while removing items
				break;
		}
	}

	// write new macro name list to file, and remove the macro definition
	CConfigFile::Writer w=file->edit();
	w.set<vector<string> >("MacroNames",macroNames);
	w.remove(macroName);
}

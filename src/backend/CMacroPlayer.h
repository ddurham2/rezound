#ifndef __CMacroPlayer_H__
#define __CMacroPlayer_H__

#include <string>
#include <vector>
using namespace std;

class ASoundFileManager;
class CDataTree;
class CLoadedSound;

#include "CRunMacroAction.h"

class CMacroPlayer
{
public:
	static const vector<string> getMacroNames(const CDataTree *macroStore);

	CMacroPlayer(const CDataTree *macroStore,const string macroName);
	virtual ~CMacroPlayer();

	bool doMacro(ASoundFileManager *soundFileManager);

	// true while a macro is being played back (e.g. so the frontend can skip delays meant for the user's own actions)
	static bool isPlaying() { return playingCount>0; }

private:
	static inline unsigned playingCount=0; // a macro can run another macro
	const CDataTree *macroStore;
	const string macroName;
	CRanMacroActionFactory ranMacroActionFactory;

	void addRanMacroActions(const map<CLoadedSound *,unsigned> &actionCountsPerSound,ASoundFileManager *soundFileManager,const string macroName);
};

#endif

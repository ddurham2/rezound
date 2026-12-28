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

private:
	const CDataTree *macroStore;
	const string macroName;
	CRanMacroActionFactory ranMacroActionFactory;

	void addRanMacroActions(const map<CLoadedSound *,unsigned> &actionCountsPerSound,ASoundFileManager *soundFileManager,const string macroName);
};

#endif

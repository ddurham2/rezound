#ifndef __CRunMacroAction_H__
#define __CRunMacroAction_H__
#include "../../config/common.h"

class CRunMacroAction;
class CRunMacroActionFactory;

#include "AAction.h"
class ASoundFileManager;

class CRunMacroAction : public AAction
{
public:
	CRunMacroAction(const AActionFactory *factory,const CActionSound *actionSound,ASoundFileManager *soundFileManager,const string macroName);
	~CRunMacroAction() override;

protected:
	bool doActionSizeSafe(CActionSound *actionSound,bool prepareForUndo) override;
	void undoActionSizeSafe(const CActionSound *actionSound) override;
	CanUndoResults canUndo(const CActionSound *actionSound) const override;

	bool doesWarrantSaving() const override { return false; }

private:
	ASoundFileManager *soundFileManager;
	const string macroName;

};

class CRunMacroActionFactory : public AActionFactory
{
public:
	CRunMacroActionFactory(AActionDialog *dialog);
	~CRunMacroActionFactory() override;

	CRunMacroAction *manufactureAction(const CActionSound *actionSound,const CActionParameters *actionParameters) const override;
};

// ---------------------------------------------------------------

class CRanMacroAction : public AAction
{
public:
	CRanMacroAction(const AActionFactory *factory,const CActionSound *actionSound,ASoundFileManager *soundFileManager,const string macroName,unsigned actionCount);
	~CRanMacroAction() override;

protected:
	bool doActionSizeSafe(CActionSound *actionSound,bool prepareForUndo) override;
	void undoActionSizeSafe(const CActionSound *actionSound) override;
	CanUndoResults canUndo(const CActionSound *actionSound) const override;

	bool doesWarrantSaving() const override { return false; }

private:
	ASoundFileManager *soundFileManager;
	const string macroName;
	unsigned actionCount;

};

class CRanMacroActionFactory : public AActionFactory
{
public:
	CRanMacroActionFactory();
	~CRanMacroActionFactory() override;

	CRanMacroAction *manufactureAction(const CActionSound *actionSound,const CActionParameters *actionParameters) const override;
};
#endif

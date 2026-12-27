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

#ifndef __CPasteEdit_H__
#define __CPasteEdit_H__

#include "../../../config/common.h"

#include "../AAction.h"

class CPasteEdit : public AAction
{
public:
	enum PasteTypes
	{
		ptInsert,
		ptReplace,
		ptOverwrite,
		ptLimitedOverwrite,
		ptMix,
		ptLimitedMix,
		ptFitMix // mix clipboard onto selection but make the clipboard fit into selection by changing its rate (or in the future, possible changing speed without pitch)
	};

	//                                        const bool pasteChannels[MAX_CHANNELS][MAX_CHANNELS]
	CPasteEdit(const AActionFactory *factory,const CActionSound *actionSound,const vector<vector<bool> > &pasteChannels,PasteTypes pasteType,MixMethods mixMethod,double repeatCount);
	~CPasteEdit() override;


protected:
	bool doActionSizeSafe(CActionSound *actionSound,bool prepareForUndo) override;
	void undoActionSizeSafe(const CActionSound *actionSound) override;
	CanUndoResults canUndo(const CActionSound *actionSound) const override;

	bool getResultingCrossfadePoints(const CActionSound *actionSound,sample_pos_t &start,sample_pos_t &stop) override;

private:
	PasteTypes pasteType;
	MixMethods mixMethod;
	const double repeatCount;
	vector<vector<bool> > pasteChannels;
	bool whichChannels[MAX_CHANNELS]; // or-ed together rows from pasteChannels which says which channels are affected


	//                                              const bool pasteChannels[MAX_CHANNELS][MAX_CHANNELS]
	void pasteData(const ASoundClipboard *clipboard,const vector<vector<bool> > &pasteChannels,const CActionSound *actionSound,const sample_pos_t srcToUse,const double repeatCount,bool invalidatePeakData,MixMethods initialMixMethod,MixMethods nonInitialMixMethod,SourceFitTypes fitSrc);

	// --- undo information --------
	sample_pos_t undoRemoveLength;
	sample_pos_t originalLength;

};

class CInsertPasteEditFactory : public AActionFactory
{
public:
	CInsertPasteEditFactory(AActionDialog *channelSelectDialog);
	~CInsertPasteEditFactory() override;

	CPasteEdit *manufactureAction(const CActionSound *actionSound,const CActionParameters *actionParameters) const override;

	bool doPreActionSetup(CLoadedSound *loadedSound) override;
};

class CReplacePasteEditFactory : public AActionFactory
{
public:
	CReplacePasteEditFactory(AActionDialog *channelSelectDialog);
	~CReplacePasteEditFactory() override;

	CPasteEdit *manufactureAction(const CActionSound *actionSound,const CActionParameters *actionParameters) const override;

	bool doPreActionSetup(CLoadedSound *loadedSound) override;
};

class COverwritePasteEditFactory : public AActionFactory
{
public:
	COverwritePasteEditFactory(AActionDialog *channelSelectDialog);
	~COverwritePasteEditFactory() override;

	CPasteEdit *manufactureAction(const CActionSound *actionSound,const CActionParameters *actionParameters) const override;

	bool doPreActionSetup(CLoadedSound *loadedSound) override;
};

class CLimitedOverwritePasteEditFactory : public AActionFactory
{
public:
	CLimitedOverwritePasteEditFactory(AActionDialog *channelSelectDialog);
	~CLimitedOverwritePasteEditFactory() override;

	CPasteEdit *manufactureAction(const CActionSound *actionSound,const CActionParameters *actionParameters) const override;

	bool doPreActionSetup(CLoadedSound *loadedSound) override;
};

class CMixPasteEditFactory : public AActionFactory
{
public:
	CMixPasteEditFactory(AActionDialog *channelSelectDialog);
	~CMixPasteEditFactory() override;

	CPasteEdit *manufactureAction(const CActionSound *actionSound,const CActionParameters *actionParameters) const override;

	bool doPreActionSetup(CLoadedSound *loadedSound) override;
};

class CLimitedMixPasteEditFactory : public AActionFactory
{
public:
	CLimitedMixPasteEditFactory(AActionDialog *channelSelectDialog);
	~CLimitedMixPasteEditFactory() override;

	CPasteEdit *manufactureAction(const CActionSound *actionSound,const CActionParameters *actionParameters) const override;

	bool doPreActionSetup(CLoadedSound *loadedSound) override;
};

class CFitMixPasteEditFactory : public AActionFactory
{
public:
	CFitMixPasteEditFactory(AActionDialog *channelSelectDialog);
	~CFitMixPasteEditFactory() override;

	CPasteEdit *manufactureAction(const CActionSound *actionSound,const CActionParameters *actionParameters) const override;

	bool doPreActionSetup(CLoadedSound *loadedSound) override;
};

#endif

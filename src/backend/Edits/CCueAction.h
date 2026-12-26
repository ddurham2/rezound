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

#ifndef __CCueAction_H__
#define __CCueAction_H__

#include "../../../config/common.h"


#include "../AAction.h"

class CAddCueAction : public AAction
{
public:
	CAddCueAction(const AActionFactory *factory,const CActionSound *actionSound,const string cueName,const sample_pos_t cueTime,const bool isAnchored);
	~CAddCueAction() override;

protected:
	bool doActionSizeSafe(CActionSound *actionSound,bool prepareForUndo) override;
	void undoActionSizeSafe(const CActionSound *actionSound) override;
	CanUndoResults canUndo(const CActionSound *actionSound) const override;

private:
	const string cueName;
	const sample_pos_t cueTime;
	const bool isAnchored;

};


class CAddCueActionFactory : public AActionFactory
{
public:
	CAddCueActionFactory(AActionDialog *dialog);
	~CAddCueActionFactory() override;

	CAddCueAction *manufactureAction(const CActionSound *actionSound,const CActionParameters *actionParameters) const override;

private:

};

class CAddCueWhilePlayingActionFactory : public AActionFactory
{
public:
	CAddCueWhilePlayingActionFactory();
	~CAddCueWhilePlayingActionFactory() override;

	CAddCueAction *manufactureAction(const CActionSound *actionSound,const CActionParameters *actionParameters) const override;

private:

};


// ------------------------------------------

class CRemoveCueAction : public AAction
{
public:
	CRemoveCueAction(const AActionFactory *factory,const CActionSound *actionSound,const size_t cueIndex);
	~CRemoveCueAction() override;

protected:
	bool doActionSizeSafe(CActionSound *actionSound,bool prepareForUndo) override;
	void undoActionSizeSafe(const CActionSound *actionSound) override;
	CanUndoResults canUndo(const CActionSound *actionSound) const override;

private:
	const size_t removeCueIndex;

};


class CRemoveCueActionFactory : public AActionFactory
{
public:
	CRemoveCueActionFactory();
	~CRemoveCueActionFactory() override;

	CRemoveCueAction *manufactureAction(const CActionSound *actionSound,const CActionParameters *actionParameters) const override;

private:
};

// ------------------------------------------

class CReplaceCueAction : public AAction
{
public:
	CReplaceCueAction(const AActionFactory *factory,const CActionSound *actionSound,const size_t cueIndex,const string cueName,const sample_pos_t cueTime,const bool isAnchored);
	~CReplaceCueAction() override;


protected:
	bool doActionSizeSafe(CActionSound *actionSound,bool prepareForUndo) override;
	void undoActionSizeSafe(const CActionSound *actionSound) override;
	CanUndoResults canUndo(const CActionSound *actionSound) const override;

private:
	const size_t cueIndex;
	const string cueName;
	const sample_pos_t cueTime;
	const bool isAnchored;

};


class CReplaceCueActionFactory : public AActionFactory
{
public:
	CReplaceCueActionFactory(AActionDialog *dialog);
	~CReplaceCueActionFactory() override;

	CReplaceCueAction *manufactureAction(const CActionSound *actionSound,const CActionParameters *actionParameters) const override;

private:

};



// ------------------------------------------

class CMoveCueAction : public AAction
{
public:
	CMoveCueAction(const AActionFactory *factory,const CActionSound *actionSound,const size_t cueIndex,const sample_pos_t cueTime,const sample_pos_t restoreStartPosition,const sample_pos_t restoreStopPosition);
	~CMoveCueAction() override;

protected:
	bool doActionSizeSafe(CActionSound *actionSound,bool prepareForUndo) override;
	void undoActionSizeSafe(const CActionSound *actionSound) override;
	CanUndoResults canUndo(const CActionSound *actionSound) const override;

private:
	const size_t cueIndex;
	const sample_pos_t cueTime;

	// if any, this says to restore either the start and/or stop positions upon undo
	const sample_pos_t restoreStartPosition;
	const sample_pos_t restoreStopPosition;
};


class CMoveCueActionFactory : public AActionFactory
{
public:
	CMoveCueActionFactory();
	~CMoveCueActionFactory() override;

	CMoveCueAction *manufactureAction(const CActionSound *actionSound,const CActionParameters *actionParameters) const override;

private:

};



#endif

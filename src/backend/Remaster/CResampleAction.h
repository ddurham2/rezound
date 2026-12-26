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

#ifndef __CResampleAction_H__
#define __CResampleAction_H__

#include "../../../config/common.h"

#include "../AAction.h"

class CResampleAction : public AAction
{
public:
	CResampleAction(const AActionFactory *factory,const CActionSound *actionSound,const unsigned newSampleRate);
	~CResampleAction() override;

protected:
	bool doActionSizeSafe(CActionSound *actionSound,bool prepareForUndo) override;
	void undoActionSizeSafe(const CActionSound *actionSound) override;
	CanUndoResults canUndo(const CActionSound *actionSound) const override;

private:
	sample_pos_t undoRemoveLength;
	unsigned newSampleRate;
	unsigned oldSampleRate;
};


class CResampleActionFactory : public AActionFactory
{
public:
	CResampleActionFactory(AActionDialog *channelSelectDialog,AActionDialog *dialog);
	~CResampleActionFactory() override;

	CResampleAction *manufactureAction(const CActionSound *actionSound,const CActionParameters *actionParameters) const override;
};

#endif

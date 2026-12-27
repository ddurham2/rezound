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

#ifndef __CDelayEffect_H__
#define __CDelayEffect_H__

#include "../../../config/common.h"


#include "../AAction.h"

class CDelayEffect : public AAction
{
public:
						                     // in millisecs
	CDelayEffect(const AActionFactory *factory,const CActionSound *actionSound,size_t _tapCount,float *tapTimes,float *tapGains,float *tapFeedbacks);
	~CDelayEffect() override;

protected:
	bool doActionSizeSafe(CActionSound *actionSound,bool prepareForUndo) override;
	void undoActionSizeSafe(const CActionSound *actionSound) override;
	CanUndoResults canUndo(const CActionSound *actionSound) const override;

private:
	const size_t tapCount;

	vector<float> tapTimes; // in samples
	vector<float> tapGains;
	vector<float> tapFeedbacks;
};

class CSimpleDelayEffectFactory : public AActionFactory
{
public:
	CSimpleDelayEffectFactory(AActionDialog *channelSelectDialog,AActionDialog *dialog);
	~CSimpleDelayEffectFactory() override;

	CDelayEffect *manufactureAction(const CActionSound *actionSound,const CActionParameters *actionParameters) const override;
};

#endif

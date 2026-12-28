/* 
 * Copyright (C) 2005 - David W. Durham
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

#include "CSaveAudioFileAction.h"

#include "../CActionParameters.h"
#include "../ASoundFileManager.h"

CSaveAudioFileAction::CSaveAudioFileAction(const AActionFactory *_factory,const CActionSound *actionSound,const CActionParameters *_actionParameters) :
	AAction(_factory,actionSound),
	actionParameters(_actionParameters)
{
}

CSaveAudioFileAction::~CSaveAudioFileAction()
{
}

bool CSaveAudioFileAction::doActionSizeSafe(CActionSound * /*actionSound*/,bool /*prepareForUndo*/)
{
	return actionParameters->getSoundFileManager()->save();
}


// ------------------------------

CSaveAudioFileActionFactory::CSaveAudioFileActionFactory() :
	AActionFactory(N_("Save"),_("Save an Audio File"),nullptr,nullptr,false,false)
{
	selectionPositionsAreApplicable=false;
}

CSaveAudioFileActionFactory::~CSaveAudioFileActionFactory()
{
}

CSaveAudioFileAction *CSaveAudioFileActionFactory::manufactureAction(const CActionSound *actionSound,const CActionParameters *actionParameters) const
{
	return new CSaveAudioFileAction(this,actionSound,actionParameters);
}


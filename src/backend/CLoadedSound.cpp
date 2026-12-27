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

#include "CLoadedSound.h"

#include "AAction.h"
#include "CSoundPlayerChannel.h"
#include "CSound.h"

CLoadedSound::CLoadedSound(const string _filename,std::unique_ptr<CSound> &&_sound,std::unique_ptr<CSoundPlayerChannel> &&_channel,bool __isReadOnly,const ASoundTranslator *_translator) :
	channel(_channel.get()),
	sound(_sound.get()),
	translator(_translator),
	ownedSound(std::move(_sound)),
	ownedChannel(std::move(_channel)),
	filename(_filename),
	_isReadOnly(__isReadOnly)
{
}

CLoadedSound::~CLoadedSound()
{
	clearUndoHistory(); // before the sound goes away: destroying an action frees its temp pools in the sound
}

void CLoadedSound::clearUndoHistory()
{
	while(!actions.empty())
	{
		delete actions.top();
		actions.pop();
	}
}

const string CLoadedSound::getFilename() const
{
	return(filename);
}

void CLoadedSound::changeFilename(const string newFilename)
{
	sound->changeWorkingFilename(newFilename);
	filename=newFilename;
}

bool CLoadedSound::isReadOnly() const
{
	return(_isReadOnly);
}


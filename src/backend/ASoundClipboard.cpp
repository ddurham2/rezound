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

#include "ASoundClipboard.h"

ASoundClipboard::ASoundClipboard(const string _description) :
	description(_description)
{
	clearWhichChannels();
}

ASoundClipboard::~ASoundClipboard()
{
}

const string ASoundClipboard::getDescription() const
{
	return(description);
}

void ASoundClipboard::clearWhichChannels()
{
	for(bool &whichChannel : whichChannels)
		whichChannel=false;
}

const bool *ASoundClipboard::getWhichChannels() const
{
	return(whichChannels);
}

bool ASoundClipboard::prepareForCopyTo()
{
	return(true);
}


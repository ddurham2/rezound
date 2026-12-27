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

#ifndef __CALSASoundPlayer_H__
#define __CALSASoundPlayer_H__

#include "../../config/common.h"

#ifdef ENABLE_ALSA

#include <memory>
#include <stop_token>
#include <thread>

#include <alsa/asoundlib.h>

#include "ASoundPlayer.h"

class CALSASoundPlayer : public ASoundPlayer
{
public:

	CALSASoundPlayer();
	~CALSASoundPlayer() override;

	void initialize() override;
	void deinitialize() override;
	bool isInitialized() const override;

	void aboutToRecord() override;
	void doneRecording() override;
private:

	bool initialized;
	snd_pcm_t *playback_handle;
	snd_pcm_format_t playback_format;

	std::unique_ptr<std::jthread> playThread;

	void threadWork(std::stop_token stop);
};

#endif // ENABLE_ALSA

#endif

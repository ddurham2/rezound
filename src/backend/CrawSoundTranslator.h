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

#ifndef __CrawSoundTranslator_H__
#define __CrawSoundTranslator_H__

#include "../../config/common.h"

#include "ASoundTranslator.h"
#include "AFrontendHooks.h"

/*
 * Loads and saves headerless PCM data, asking the user for the layout
 * (AFrontendHooks::promptForRawParameters).
 */
class CrawSoundTranslator : public ASoundTranslator
{
public:
	CrawSoundTranslator();
	~CrawSoundTranslator() override;

	bool handlesExtension(const string extension,const string filename) const override;
	bool supportsFormat(const string filename) const override;
	bool handlesRaw() const override { return true; }

	const vector<string> getFormatNames() const override;
	const vector<vector<string> > getFormatFileMasks() const override;

	// these do the work after the parameters are known (exposed for tests)
	static bool loadRaw(const string filename,CSound *sound,const AFrontendHooks::RawParameters &parameters);
	static bool saveRaw(const string filename,const CSound *sound,const sample_pos_t saveStart,const sample_pos_t saveLength,const AFrontendHooks::RawParameters &parameters);

protected:

	bool onLoadSound(const string filename,CSound *sound) const override;
	bool onSaveSound(const string filename,const CSound *sound,const sample_pos_t saveStart,const sample_pos_t saveLength,bool useLastUserPrefs) const override;

};

#endif

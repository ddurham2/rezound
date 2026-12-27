/* 
 * Copyright (C) 2026 - David W. Durham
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

#ifndef __ClibavSoundTranslator_H__
#define __ClibavSoundTranslator_H__

#include "../../config/common.h"

#include "ASoundTranslator.h"

#include <string>
#include <vector>

/*
 * Loads and saves audio files through FFmpeg's libraries (libavformat,
 * libavcodec, libswresample).  Anything FFmpeg can demux and decode can be
 * loaded.  Saving is limited to a curated list of formats (see
 * getSaveFormatDefs() in the .cpp), each offered only if this FFmpeg has its
 * muxer and encoder.
 *
 * Cues and user notes:
 *   - Ogg Vorbis, Ogg Opus and FLAC: cues are "CUE=<sample position><+|-><name>"
 *     comments (+ means anchored), the format ReZound has always used for Ogg.
 *     The user notes are the COMMENT tag, and notes lines of the form
 *     "KEY=value" become separate tags (and tags come back as such lines).
 *   - WAV: cues are read from and written to the 'cue ' and 'LIST adtl' chunks
 *     by this class, since FFmpeg doesn't write them and doesn't read them
 *     when they come before the 'fmt ' chunk, as libaudiofile wrote them (see
 *     docs/code/SoundFileFormats).  The names carry "|+" (anchored) or "|-".
 *   - MP3, MPEG-4 audio and Matroska: cues are chapters ("|+"/"|-" in the title).
 *   - Every other format: notes in the comment tag where the format has one.
 */
class ClibavSoundTranslator : public ASoundTranslator
{
public:
	ClibavSoundTranslator();
	~ClibavSoundTranslator() override;

	bool handlesExtension(const string extension,const string filename) const override;
	bool supportsFormat(const string filename) const override;

	const vector<string> getFormatNames() const override;
	const vector<vector<string> > getFormatFileMasks() const override;
	const vector<SoundFormat> getFormats() const override;

	// the parsing and formatting of cue comments and notes, exposed for tests
	struct Cue
	{
		Cue() : time(0), isAnchored(false) {}
		Cue(const string &_name,sample_pos_t _time,bool _isAnchored) : name(_name), time(_time), isAnchored(_isAnchored) {}
		string name;
		sample_pos_t time;
		bool isAnchored;
	};
	// parses the value of a CUE comment: "<pos><+|-><name>"; several may be joined with ';'
	static void parseCueComment(const string &value,vector<Cue> &cues);
	static const string formatCueComment(const Cue &cue);
	// splits "name|+" or "name|-" into the name and whether it is anchored
	static void parseCueLabel(const string &label,string &name,bool &isAnchored);
	static const string formatCueLabel(const Cue &cue);
	// appends 'cue ' and 'LIST adtl' chunks to the WAV file (returns false if it can't)
	static bool appendWavCueChunks(const string &filename,const vector<Cue> &cues);
	// reads the cues from the 'cue ' and 'LIST adtl' chunks wherever they are in the WAV file
	static bool readWavCueChunks(const string &filename,vector<Cue> &cues);

protected:
	bool onLoadSound(const string filename,CSound *sound) const override;
	bool onSaveSound(const string filename,const CSound *sound,const sample_pos_t saveStart,const sample_pos_t saveLength,bool useLastUserPrefs) const override;
};

#endif

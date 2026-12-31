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

#ifndef __CNoiseReductionFilter_H__
#define __CNoiseReductionFilter_H__

#include "../../../config/common.h"

#include <vector>

class CNoiseReductionFilter;
class CNoiseReductionFilterFactory;

#include "../AAction.h"

/*
 * Reduces steady background noise (hiss, hum, fans, ...), given a sample of only that noise, which the user has copied
 * to one of the first three clipboards beforehand.  See DSP/NoiseReduction.h for the algorithm.
 */
class CNoiseReductionFilter : public AAction
{
public:
	CNoiseReductionFilter(const AActionFactory *factory,const CActionSound *actionSound,const unsigned noiseClipboard,const float reductionDB,const float sensitivity,const int freqSmoothingBands,const bool residue);
	~CNoiseReductionFilter() override;

	// the shortest noise sample that can be used (one analysis window)
	static sample_pos_t getMinimumNoiseLength();

protected:
	bool doActionSizeSafe(CActionSound *actionSound,bool prepareForUndo) override;
	void undoActionSizeSafe(const CActionSound *actionSound) override;
	CanUndoResults canUndo(const CActionSound *actionSound) const override;

PRIVATE:
	const unsigned noiseClipboard; // index into AAction::clipboards
	const float reductionDB;
	const float sensitivity;
	const int freqSmoothingBands;
	const bool residue;

	// the noise profile of the chosen clipboard's contents, at the given sample rate
	std::vector<float> getNoiseProfile(unsigned sampleRate) const;
};

class CNoiseReductionFilterFactory : public AActionFactory
{
public:
	CNoiseReductionFilterFactory(AActionDialog *channelSelectDialog,AActionDialog *dialog);
	~CNoiseReductionFilterFactory() override;

	CNoiseReductionFilter *manufactureAction(const CActionSound *actionSound,const CActionParameters *actionParameters) const override;
};

#endif

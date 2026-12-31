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

#include "CNoiseReductionFilter.h"

#include <istring>

#include "../DSP/NoiseReduction.h"

#include "../ASoundClipboard.h"
#include "../CActionParameters.h"
#include "../CActionSound.h"
#include "../CSound.h"
#include "../AStatusComm.h"
#include "../settings.h"

CNoiseReductionFilter::CNoiseReductionFilter(const AActionFactory *_factory,const CActionSound *actionSound,const unsigned _noiseClipboard,const float _reductionDB,const float _sensitivity,const int _freqSmoothingBands,const bool _residue) :
	AAction(_factory,actionSound),
	noiseClipboard(_noiseClipboard),
	reductionDB(_reductionDB),
	sensitivity(_sensitivity),
	freqSmoothingBands(_freqSmoothingBands),
	residue(_residue)
{
}

CNoiseReductionFilter::~CNoiseReductionFilter()
{
}

sample_pos_t CNoiseReductionFilter::getMinimumNoiseLength()
{
#ifdef HAVE_FFTW
	return NoiseReductionDetail::N;
#else
	return 0;
#endif
}

#ifdef HAVE_FFTW
std::vector<float> CNoiseReductionFilter::getNoiseProfile(const unsigned sampleRate) const
{
	const string howTo=_("Select a sample of only the noise to remove (a second or more is best), and copy it to that clipboard before running Noise Reduction.");

	if(noiseClipboard>=3 || noiseClipboard>=clipboards.size())
		throw EUserMessage(_("Noise Reduction -- invalid clipboard for the noise sample"));
	ASoundClipboard *clipboard=clipboards[noiseClipboard];
	if(!clipboard->prepareForCopyTo())
		throw EUserMessage(_("Noise Reduction -- cannot read the noise sample from ")+clipboard->getDescription());
	if(clipboard->isEmpty())
		throw EUserMessage(clipboard->getDescription()+_(" is empty.")+"\n\n"+howTo);

	const sample_pos_t length=clipboard->getLength(sampleRate); // at the sound's rate
	if(length<getMinimumNoiseLength())
		throw EUserMessage(_("The noise sample in ")+clipboard->getDescription()+_(" is too short: it must be at least ")+istring((int)(getMinimumNoiseLength()*1000/sampleRate+1))+_("ms long.")+"\n\n"+howTo);

	unsigned channelCount=0;
	for(unsigned t=0;t<MAX_CHANNELS;t++)
		channelCount+= clipboard->getWhichChannels()[t] ? 1 : 0;

	// copy the clipboard into a temporary sound, resampled to the rate of the sound being filtered
	CSound noise(gFallbackWorkDir+"/noise_reduction_sample.rez",sampleRate,channelCount,length);
	try
	{
		CNoiseProfiler profiler;
		{
			CSoundLocker sl(&noise,false);
			unsigned k=0;
			for(unsigned t=0;t<MAX_CHANNELS;t++)
			{
				if(clipboard->getWhichChannels()[t])
					clipboard->copyTo(&noise,k++,t,0,length,mmOverwrite,sftNone,false);
			}

			// pool all of its channels into one profile
			for(unsigned i=0;i<channelCount;i++)
			{
				profiler.beginChannel();
				const CRezPoolAccesser src=noise.getAudio(i);
				for(sample_pos_t t=0;t<length;t++)
					profiler.writeSample(convert_sample<sample_t,float>(src[t]));
			}
		}
		noise.closeSound();
		return profiler.getProfile();
	}
	catch(...)
	{
		noise.closeSound();
		throw;
	}
}
#endif

bool CNoiseReductionFilter::doActionSizeSafe(CActionSound *actionSound,bool prepareForUndo)
{
#ifdef HAVE_FFTW
	const sample_pos_t start=actionSound->start;
	const sample_pos_t stop=actionSound->stop;
	const unsigned sampleRate=actionSound->sound->getSampleRate();

	const std::vector<float> profile=getNoiseProfile(sampleRate);

	if(prepareForUndo)
		moveSelectionToTempPools(actionSound,mmSelection,actionSound->selectionLength());

	unsigned channelsDoneCount=0;
	for(unsigned i=0;i<actionSound->sound->getChannelCount();i++)
	{
		if(!actionSound->doChannel[i])
			continue;

		CNoiseReducer reducer(profile,sampleRate,reductionDB,sensitivity,freqSmoothingBands,residue);

		// the output lags the input, so it can be written over the input when not preparing for undo
		CRezPoolAccesser dest=actionSound->sound->getAudio(i);
		const CRezPoolAccesser src=prepareForUndo ? actionSound->sound->getTempAudio(tempAudioPoolKey,i) : actionSound->sound->getAudio(i);
		sample_pos_t srcPos=prepareForUndo ? 0 : start;
		const sample_pos_t srcEnd=srcPos+actionSound->selectionLength();
		sample_pos_t destPos=start;

		CStatusBar statusBar(_("Noise Reduction -- Channel ")+istring(++channelsDoneCount)+"/"+istring(actionSound->countChannels()),start,stop,true);

		while(destPos<=stop)
		{
			if(srcPos<srcEnd)
				reducer.writeSample(convert_sample<sample_t,float>(src[srcPos++]));
			else
				reducer.finish();

			while(reducer.available()>0 && destPos<=stop)
				dest[destPos++]=convert_sample<float,sample_t>(reducer.readSample());

			if(statusBar.update(destPos))
			{
				if(prepareForUndo)
					undoActionSizeSafe(actionSound);
				else
					actionSound->sound->invalidatePeakData(i,actionSound->start,destPos);
				return false;
			}
		}

		if(!prepareForUndo)
			actionSound->sound->invalidatePeakData(i,actionSound->start,actionSound->stop);
	}

	return true;
#else
	throw EUserMessage(string(__func__)+_(" -- feature disabled because the fftw library was not installed or detected when ReZound was built"));
#endif
}

AAction::CanUndoResults CNoiseReductionFilter::canUndo(const CActionSound * /*actionSound*/) const
{
	return curYes;
}

void CNoiseReductionFilter::undoActionSizeSafe(const CActionSound *actionSound)
{
	restoreSelectionFromTempPools(actionSound,actionSound->start,actionSound->selectionLength());
}


// --------------------------------------------------

CNoiseReductionFilterFactory::CNoiseReductionFilterFactory(AActionDialog *_channelSelectDialog,AActionDialog *_dialog) :
	AActionFactory(N_("Noise Reduction"),_("Reduce Steady Background Noise (Hiss, Hum, Fans, ...) Using a Sample of Only the Noise\nCopied to a Clipboard Beforehand"),_channelSelectDialog,_dialog)
{
}

CNoiseReductionFilterFactory::~CNoiseReductionFilterFactory()
{
}

CNoiseReductionFilter *CNoiseReductionFilterFactory::manufactureAction(const CActionSound *actionSound,const CActionParameters *actionParameters) const
{
	return new CNoiseReductionFilter(
		this,
		actionSound,
		(unsigned)actionParameters->require<int>("Noise Sample"),
		actionParameters->require<float>("Noise Reduction"),
		actionParameters->require<float>("Sensitivity"),
		(int)actionParameters->require<float>("Frequency Smoothing"),
		actionParameters->require<bool>("Output Only the Removed Noise")
	);
}

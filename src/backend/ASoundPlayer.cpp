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

#include "ASoundPlayer.h"

#include <numbers>
#include <stdexcept>
#include <algorithm>

#include <math.h>

#include "CSound.h"
#include "CSoundPlayerChannel.h"

#include "settings.h"

#include "unit_conv.h"

#ifdef HAVE_FFTW
#include "DSP/SpectrumAnalyzer.h"
#endif

ASoundPlayer::ASoundPlayer()
{
}

ASoundPlayer::~ASoundPlayer()
{
}

void ASoundPlayer::initialize()
{
	for(unsigned t=0;t<MAX_CHANNELS;t++)
	{
		maxRMSLevels[t]=peakLevels[t]=0;
		resetMaxRMSLevels[t]=resetPeakLevels[t]=false;
	}
	{ // a quarter second (the meters read it far more often)
		std::unique_lock<std::mutex> l(phaseHistoryMutex);
		phaseHistoryChannels=devices[0].channelCount; // ??? only device zero
		phaseHistoryFrames=max(1u,devices[0].sampleRate/4);
		phaseHistory.assign(phaseHistoryFrames*phaseHistoryChannels,0);
		phaseHistoryPos=phaseHistoryUnread=0;
	}

	// only handling the first device ???
	for(unsigned t=0;t<devices[0].channelCount;t++)
		RMSLevelDetectors[t].setWindowTime(ms_to_samples(gMeterRMSWindowTime,devices[0].sampleRate));
	requestedRMSWindowTime=appliedRMSWindowTime=gMeterRMSWindowTime;



#ifdef HAVE_FFTW
	{
		spectrumAnalyzer=std::make_unique<CSpectrumAnalyzer>(CSpectrumAnalyzer::windowSizeFor(devices[0].sampleRate));
		std::unique_lock<std::mutex> l(analysisHistoryMutex);
		analysisHistory.assign(spectrumAnalyzer->windowSize(),0.0);
		analysisHistoryPos=0;
	}
#endif
}

void ASoundPlayer::deinitialize()
{
	stopAll();

#ifdef HAVE_FFTW
	spectrumAnalyzer.reset();
#endif
}

CSoundPlayerChannel *ASoundPlayer::newSoundPlayerChannel(CSound *sound)
{
	return(new CSoundPlayerChannel(this,sound));
}

void ASoundPlayer::addSoundPlayerChannel(CSoundPlayerChannel *soundPlayerChannel)
{
	std::unique_lock<std::mutex> ml(m);
	if(!soundPlayerChannels.insert(soundPlayerChannel).second)
		throw(runtime_error(string(__func__)+" -- sound player channel already in list"));
}

void ASoundPlayer::removeSoundPlayerChannel(CSoundPlayerChannel *soundPlayerChannel)
{
	std::unique_lock<std::mutex> ml(m);

	soundPlayerChannel->stop();
	
	auto i=soundPlayerChannels.find(soundPlayerChannel);
	if(i!=soundPlayerChannels.end())
		soundPlayerChannels.erase(i);
}

void ASoundPlayer::mixSoundPlayerChannels(const unsigned nChannels,sample_t * const buffer,const size_t bufferSize)
{
	memset(buffer,0,bufferSize*sizeof(*buffer)*nChannels);

	// ??? it might be nice that if no sound player channel object is playing that this method would not return
	// so that the caller wouldn't eat any CPU time doing anything with the silence returned

	{
		std::unique_lock<std::mutex> ml(m);
		for(auto soundPlayerChannel : soundPlayerChannels)
			soundPlayerChannel->mixOntoBuffer(nChannels,buffer,bufferSize);
	}


// ??? could just schedule this to occur (by making a copy of the buffer) the next time getLevel or getAnalysis is called rather than doing it here in the callback for mixing audio
	// calculate the peak levels and max RMS levels for this chunk
	if(gLevelMetersEnabled)
	{
		// a new RMS window from setRMSWindowTime() (resizing the window allocates, but only when the user changes it)
		if(const unsigned windowTime=requestedRMSWindowTime; windowTime!=appliedRMSWindowTime)
		{
			for(unsigned i=0;i<nChannels;i++)
				RMSLevelDetectors[i].setWindowTime(ms_to_samples(windowTime,devices[0].sampleRate));
			appliedRMSWindowTime=windowTime;
		}

		for(unsigned i=0;i<nChannels;i++)
		{
			size_t p=i;
			sample_t peak=resetPeakLevels[i] ? 0 : peakLevels[i];
			resetPeakLevels[i]=false;
			sample_t maxRMSLevel=resetMaxRMSLevels[i] ? 0 : maxRMSLevels[i];
			resetMaxRMSLevels[i]=false;
			for(size_t t=0;t<bufferSize;t++)
			{
				// m = max(m,abs(buffer[p]);
				sample_t s=buffer[p];

				s= s<0 ? -s : s; // s=abs(s)

				// peak=max(peak,s)
				if(peak<s)
					peak=s;

				// update the RMS level detectors
				sample_t RMSLevel=RMSLevelDetectors[i].readLevel(s);

				// RMSLevel=max(maxRMSLevel,RMSLevel)
				if(maxRMSLevel<RMSLevel)
					maxRMSLevel=RMSLevel;

				p+=nChannels;
			}
		
			maxRMSLevels[i]=maxRMSLevel;
			peakLevels[i]=peak;
		}

		// set peak levels to zero for values above the current number of channels
		for(unsigned i=nChannels;i<MAX_CHANNELS;i++)
			peakLevels[i]=0;
	}

	if(gStereoPhaseMetersEnabled)
	{
		std::unique_lock<std::mutex> l(phaseHistoryMutex);
		if(nChannels==phaseHistoryChannels && phaseHistoryFrames>0)
		{
			const size_t first= bufferSize>phaseHistoryFrames ? bufferSize-phaseHistoryFrames : 0; // (only the last ones matter)
			for(size_t t=first;t<bufferSize;t++)
			{
				std::copy(buffer+t*nChannels,buffer+(t+1)*nChannels,phaseHistory.begin()+phaseHistoryPos*nChannels);
				if(++phaseHistoryPos==phaseHistoryFrames)
					phaseHistoryPos=0;
			}
			phaseHistoryUnread=min(phaseHistoryFrames,phaseHistoryUnread+(bufferSize-first));
		}
	}

#ifdef HAVE_FFTW
	if(gFrequencyAnalyzerEnabled)
	{
		std::unique_lock<std::mutex> l(analysisHistoryMutex);
		const size_t n=analysisHistory.size();
		if(n>0 && nChannels>0)
		{
			// the channels' average (so a sound in every channel reads its own level), as a fraction of full scale
			const double k=1.0/((double)MAX_SAMPLE*nChannels);
			const size_t first= bufferSize>n ? bufferSize-n : 0; // (only the last n frames matter)
			const sample_t *frame=buffer+first*nChannels;
			for(size_t t=first;t<bufferSize;t++)
			{
				double sum=0;
				for(unsigned i=0;i<nChannels;i++)
					sum+=frame[i];
				frame+=nChannels;
				analysisHistory[analysisHistoryPos]=sum*k;
				if(++analysisHistoryPos==n)
					analysisHistoryPos=0;
			}
		}
	}
#endif
	
}

void ASoundPlayer::stopAll()
{
	std::unique_lock<std::mutex> ml(m);
	for(auto soundPlayerChannel : soundPlayerChannels)
		soundPlayerChannel->stop();
}

sample_t ASoundPlayer::getRMSLevel(unsigned channel) const
{
	if(!isInitialized())
		return 0;

	//return RMSLevelDetectors[channel].readCurrentLevel();
	const sample_t r=maxRMSLevels[channel];
	resetMaxRMSLevels[channel]=true;
	return r;
}

sample_t ASoundPlayer::getPeakLevel(unsigned channel) const
{
	if(!isInitialized())
		return 0;

	const sample_t p=peakLevels[channel];
	resetPeakLevels[channel]=true;
	return p;
}


size_t ASoundPlayer::getSamplingForStereoPhaseMeters(sample_t *buffer,size_t bufferSizeInSamples) const
{
	std::unique_lock<std::mutex> l(phaseHistoryMutex);
	if(phaseHistoryChannels==0)
		return 0;

	// the newest of the frames not read yet, as many as fit, oldest first
	const size_t n=min(phaseHistoryUnread,bufferSizeInSamples/phaseHistoryChannels);
	size_t pos=(phaseHistoryPos+phaseHistoryFrames-n)%phaseHistoryFrames;
	for(size_t t=0;t<n;t++)
	{
		std::copy(phaseHistory.begin()+pos*phaseHistoryChannels,phaseHistory.begin()+(pos+1)*phaseHistoryChannels,buffer+t*phaseHistoryChannels);
		if(++pos==phaseHistoryFrames)
			pos=0;
	}
	phaseHistoryUnread=0;
	return n;
}

bool ASoundPlayer::getFrequencySpectrum(vector<float> &amplitudes,double &binHz) const
{
#ifdef HAVE_FFTW
	if(!isInitialized() || !spectrumAnalyzer)
		return false;

	{ // the ring buffer in order, oldest first
		std::unique_lock<std::mutex> l(analysisHistoryMutex);
		const size_t n=analysisHistory.size();
		if(n!=spectrumAnalyzer->windowSize())
			return false;
		double *in=spectrumAnalyzer->input();
		std::copy(analysisHistory.begin()+analysisHistoryPos,analysisHistory.end(),in);
		std::copy(analysisHistory.begin(),analysisHistory.begin()+analysisHistoryPos,in+(n-analysisHistoryPos));
	}

	amplitudes=spectrumAnalyzer->analyze();
	binHz=(double)devices[0].sampleRate/spectrumAnalyzer->windowSize();
	return true;
#else
	(void)amplitudes;
	(void)binHz;
	return false;
#endif
}


// ----------------------------

#include <stdio.h> // just for fprintf
#include <vector>
#include <string>

#include "CNULLSoundPlayer.h"
#include "COSSSoundPlayer.h"
#include "CALSASoundPlayer.h"
#include "CPortAudioSoundPlayer.h"
#include "CJACKSoundPlayer.h"
#include "CPulseSoundPlayer.h"

#include "AStatusComm.h"

#include <config/CDataTree.h>

ASoundPlayer *ASoundPlayer::createInitializedSoundPlayer()
{
	// if the registry doesn't already contain a methods setting, then create the default one
	if(gSettingsRegistry->exists("AudioOutputMethods")!=CDataTree::ktValue)
	{
		vector<string> methods;
		methods.push_back("pulse");
		methods.push_back("oss");
		methods.push_back("alsa");
		methods.push_back("jack");
		methods.push_back("portaudio");
		gSettingsRegistry->edit().set<vector<string> >("AudioOutputMethods",methods);
	}


	bool initializeThrewException=false;
	ASoundPlayer *soundPlayer=nullptr;

	auto methods=gSettingsRegistry->get<vector<string> >("AudioOutputMethods",{});
	
	// add --audio-method=... to the beginning
	if(gDefaultAudioMethod!="")
		methods.insert(methods.begin(),gDefaultAudioMethod);

	// try this as a last resort (it just holds the pointer place (so it's not NULL throughout the rest of the code) but it is written to fail to initialize
	methods.push_back("null");

	// for each requested method in registry.AudioOutputMethods try each until one succeeds
	// 'suceeding' is true if the method was enabled at build time and it can initialize now at run-time
	for(auto method : methods)
	{
		try
		{
#define INITIALIZE_PLAYER(ClassName)					\
			{						\
				initializeThrewException=false;		\
				delete soundPlayer;			\
				soundPlayer=new ClassName();		\
				soundPlayer->initialize();		\
				break; /* no exception thrown from initialize() so we're good to go */ \
			}

			if(method=="oss")
			{	
#ifdef ENABLE_OSS
				INITIALIZE_PLAYER(COSSSoundPlayer)
#endif
			}
			else if(method=="alsa")
			{	
#ifdef ENABLE_ALSA
				INITIALIZE_PLAYER(CALSASoundPlayer)
#endif
			}
			else if(method=="jack")
			{
#ifdef ENABLE_JACK
				INITIALIZE_PLAYER(CJACKSoundPlayer)
#endif
			}
			else if(method=="portaudio")
			{
#ifdef ENABLE_PORTAUDIO
				INITIALIZE_PLAYER(CPortAudioSoundPlayer)
#endif
			}
			else if(method=="pulse")
			{
#ifdef ENABLE_PULSE
				INITIALIZE_PLAYER(CPulseSoundPlayer)
#endif
			}
			else if(method=="null")
			{
				INITIALIZE_PLAYER(CNULLSoundPlayer)
			}
			else
			{
				Warning("unhandled method type in the registry:AudioOutputMethods[] '"+method+"'");
				continue;
			}
		}
		catch(exception &e)
		{ // now really give up
			fprintf(stderr,"Error occurred while initializing audio output method '%s' -- %s\n",method.c_str(),e.what());
			initializeThrewException=true;
		}
	}

	if(soundPlayer)
	{
		if(initializeThrewException)
			Error(_("No audio output method could be initialized -- Playing will be disabled."));

		return soundPlayer;
	}
	else	/* ??? this should never happen anymore now with CNULLSoundPlayer */
		throw runtime_error(string(__func__)+" -- "+_("Either no audio output method was enabled at configure-time, or no method was recognized in the registry:AudioOutputMethods[] setting"));
}


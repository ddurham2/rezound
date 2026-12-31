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

#ifndef __ASoundPlayer_H__
#define __ASoundPlayer_H__

#include "../../config/common.h"

class ASoundPlayer;

#include <mutex>
#include <atomic>
#include <set>
#include <vector>

#ifdef HAVE_FFTW
#include <memory>
class CSpectrumAnalyzer;
#endif


/*
 - This class should be derived from to create the actual player for a given
   operating system platform.

 - This class is not thread-safe, methods from two independent threads should 
   not call common methods for an ASoundPlayer object without a locking mechanism

 - if deinitialize is overridden, then it should not raise an exception if
   the player is not initialized.

 - overriding initialize and deinitialize methods should invoke the overridden method
 	- this class's initialize() method should be called AFTER the derived class 
	has finished its initialization

 - the derived class's destructor needs to call deinitialize because if this base
   class did it, some stuff could be freed in the derived class before the base
   class's destructor ran

 - To play sounds, call createChannel to get a CSoundPlayerChannel object that
   you can use to play, stop, seek ...
*/

#include "CSound_defs.h"
class CSoundPlayerChannel;

#include "DSP/LevelDetector.h"
#include "../misc/TMemoryPipe.h"
	
#define MAX_OUTPUT_DEVICES 16
class ASoundPlayer
{
public:
	struct RDeviceParams
	{
		unsigned channelCount;
		unsigned sampleRate;

		RDeviceParams() : channelCount(1),sampleRate(44100) { }
	} devices[MAX_OUTPUT_DEVICES];

	virtual ~ASoundPlayer();

	static ASoundPlayer *createInitializedSoundPlayer();

	virtual void initialize();
	virtual void deinitialize();
	virtual bool isInitialized() const=0;

	void stopAll();

	/*
	 * These need to be implemented to know if the output device(s)
	 * support full duplex mode or not. If not, then when ReZound
	 * is about to record this method should call killAll() and 
	 * deinitialize the device(s).  When doneRecording() is called
	 * then the device(s) should be reinitialized, but the playing
	 * state of each channel does not have to be restored.
	 *
	 * It is the responsbility of the caller of aboutToRecord() to 
	 * make sure that doneRecording() is called after recording has
	 * ended or an error has occurred.  Otherwise, the audio output
	 * would never be restored.
	 *
	 * If these are called while the sound player is not initialized
	 * the results are undefined.
	 */
	virtual void aboutToRecord()=0;
	virtual void doneRecording()=0;

	CSoundPlayerChannel *newSoundPlayerChannel(CSound *sound);


	// sets how many milliseconds of audio the RMS levels average over; the audio thread applies it at its next buffer
	void setRMSWindowTime(unsigned ms) { requestedRMSWindowTime=ms; }

	// gets the max RMS level since the last call to this method for the same channel (hence two unrelated sub-systems could not currently use this method at the same time since they would interfere with each other's last-time-this-method-was-called)
	sample_t getRMSLevel(unsigned channel) const;

	// gets the maximum peak level since the last call to this method for the same channel (hence two unrelated sub-systems could not currently use this method at the same time since they would interfere with each other's last-time-this-method-was-called)
	sample_t getPeakLevel(unsigned channel) const;

	// gets the audio that has been played since the last time this method was called (up to a quarter second's worth, the
	// newest if there's more)
	//    At most bufferSizeInSamples samples (not frames) of data get copied into the buffer (this is in case the number of channels (not supposed to) increases in the ASoundPlayer object)
	//    The number of channels in each frame is devices[0].channelCount // ??? only device zero
	//    The data will be sample frames where each frame contains nChannels of data
	//    The reason for returning all channels in the same buffer is to ensure that the phase difference can be accurately determined (because asking for data at two different times (once for the left channel and again for the right) might return data represented from two different points in playback time)
	//    The number of sample FRAMES is returned
	size_t getSamplingForStereoPhaseMeters(sample_t *buffer,size_t bufferSizeInSamples) const;

	// The spectrum of the most recent audio played (all channels averaged), for the frequency analyzer: the amplitude
	// of each frequency bin from 0 Hz to half the sample rate, where a full scale sine reads 1.0 (see
	// CSpectrumAnalyzer).  binHz is the width of a bin, and bin k is k*binHz.  Returns false if ReZound was built
	// without fftw or the player isn't initialized.  Call it from one thread only (the GUI's).
	bool getFrequencySpectrum(vector<float> &amplitudes,double &binHz) const;

protected:

	ASoundPlayer();

	// bufferSize is in sample frames (NOT BYTES)
	void mixSoundPlayerChannels(const unsigned nChannels,sample_t * const buffer,const size_t bufferSize);

private:

	friend class CSoundPlayerChannel;

	std::mutex m; // protects soundPlayerChannels
	set<CSoundPlayerChannel *> soundPlayerChannels; // ??? might as well be a vector
	void addSoundPlayerChannel(CSoundPlayerChannel *soundPlayerChannel);
	void removeSoundPlayerChannel(CSoundPlayerChannel *soundPlayerChannel);


	CDSPRMSLevelDetector RMSLevelDetectors[MAX_CHANNELS];
	std::atomic<unsigned> requestedRMSWindowTime{0}; // set by setRMSWindowTime()
	unsigned appliedRMSWindowTime=0; // what the detectors have (only the audio thread touches them once it runs)

	mutable sample_t maxRMSLevels[MAX_CHANNELS];
	mutable bool resetMaxRMSLevels[MAX_CHANNELS]; // a bool that is flagged if the next buffer processed should start with a new max or max with the current one (since it hasn't been obtained from the get method yet)

	mutable sample_t peakLevels[MAX_CHANNELS];
	mutable bool resetPeakLevels[MAX_CHANNELS]; // a bool that is flagged if the next buffer processed should start with a new max or max with the current one (since it hasn't been obtained from the get method yet)

#ifdef HAVE_FFTW
	// the most recent audio played, for getFrequencySpectrum(): a ring buffer the audio thread writes into
	mutable std::mutex analysisHistoryMutex;
	vector<double> analysisHistory;
	size_t analysisHistoryPos=0; // where the next sample goes (so also the oldest)
	mutable std::unique_ptr<CSpectrumAnalyzer> spectrumAnalyzer;
#endif

	// the most recent audio played, for getSamplingForStereoPhaseMeters(): whole frames in a ring buffer the audio
	// thread writes into (a frame at a time, so the channels never shift)
	mutable std::mutex phaseHistoryMutex;
	vector<sample_t> phaseHistory;
	unsigned phaseHistoryChannels=0;
	size_t phaseHistoryFrames=0;
	size_t phaseHistoryPos=0; // the frame the next one goes in
	mutable size_t phaseHistoryUnread=0; // frames written since the last read
};



#endif

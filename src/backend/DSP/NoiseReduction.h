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

#ifndef __DSP_NoiseReduction_H__
#define __DSP_NoiseReduction_H__

#include "../../../config/common.h"

#ifdef HAVE_FFTW

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <deque>
#include <stdexcept>
#include <string>
#include <vector>

#include <fftw3.h>

/*
 * Spectral-gating noise reduction, given a profile of the noise to remove.
 *
 * Profile (CNoiseProfiler): the mean power, per frequency bin, of every full analysis window of a sample of only the
 * noise, pooled over all of the sample's channels.
 *
 * Reduction (CNoiseReducer, one per channel): the input is (conceptually) padded with N-H zeros before and N zeros
 * after, and window k covers padded samples [k*H, k*H+N).  N is 2048 and H is N/4 (75% overlap), with a Hann window on
 * both analysis and synthesis.  Each bin of each window is classified as signal iff the second greatest power of that
 * bin among the 5 windows centered on it exceeds sensitivity*ln(10) times the profile's mean for the bin.  Signal bins
 * get a gain of 0dB, the others -reductionDB.  The gains are then raised by a release curve forward in time (to reach
 * the floor after 100ms) and an attack curve backward in time (20ms), averaged in dB over +/- freqSmoothingBands bins,
 * applied to the spectrum, and resynthesized by windowed overlap-add.
 *
 * This is computed incrementally: when window n is analyzed, window n-2 (the center of the 5) is classified and its
 * attack and release applied; then window n-2-(nAttackBlocks-1) can no longer change and is resynthesized.  After window
 * k is overlap-added, output samples [k*H-(N-H), k*H-(N-H)+H) are complete.  So the output lags the input by several
 * windows: write the input with writeSample(), read what is ready with readSample() while available() is non-zero,
 * and call finish() after the last input sample to make the rest available.  The output is as long as the input.
 */

namespace NoiseReductionDetail
{
	static constexpr size_t N=2048;		// window size
	static constexpr size_t H=N/4;		// hop size
	static constexpr size_t B=N/2+1;	// number of frequency bins
	static constexpr size_t PRE=N-H;	// zeros before the input

	// a real-to-halfcomplex FFT and its inverse, with a Hann window
	class CFFT
	{
	public:
		CFFT() :
			data(N),
			xform(N),
			window(N),
			forward(fftw_plan_r2r_1d(N,data.data(),xform.data(),FFTW_R2HC,FFTW_ESTIMATE)),
			inverse(fftw_plan_r2r_1d(N,xform.data(),data.data(),FFTW_HC2R,FFTW_ESTIMATE))
		{
			if(!forward || !inverse)
				throw std::runtime_error(std::string(__func__)+" -- fftw had an error creating plans");

			// periodic Hann window
			double sumSq=0;
			for(size_t i=0;i<N;i++)
			{
				window[i]=0.5-0.5*cos(2.0*M_PI*i/N);
				sumSq+=window[i]*window[i];
			}
			// Hann analysis times Hann synthesis overlap-added at hop H sums to sumSq/H, and HC2R is unnormalized by N
			synthScale=1.0/(N*(sumSq/H));
		}

		~CFFT()
		{
			fftw_destroy_plan(forward);
			fftw_destroy_plan(inverse);
		}

		CFFT(const CFFT &)=delete;
		CFFT &operator=(const CFFT &)=delete;

		// windows and transforms N samples into halfComplex (N values) and power (B values)
		void analyze(const float *samples,double *halfComplex,float *power)
		{
			for(size_t i=0;i<N;i++)
				data[i]=samples[i]*window[i];
			fftw_execute(forward);
			std::copy(xform.begin(),xform.end(),halfComplex);

			// halfcomplex layout: r0, r1, ..., r(N/2), i(N/2-1), ..., i1
			power[0]=xform[0]*xform[0];
			for(size_t b=1;b<N/2;b++)
				power[b]=xform[b]*xform[b]+xform[N-b]*xform[N-b];
			power[N/2]=xform[N/2]*xform[N/2];
		}

		// applies the per-bin gains to halfComplex, inverse transforms, windows and adds into ola (N samples)
		void synthesize(const double *halfComplex,const float *gains,float *ola)
		{
			xform[0]=halfComplex[0]*gains[0];
			for(size_t b=1;b<N/2;b++)
			{
				xform[b]=halfComplex[b]*gains[b];
				xform[N-b]=halfComplex[N-b]*gains[b];
			}
			xform[N/2]=halfComplex[N/2]*gains[N/2];
			fftw_execute(inverse);
			for(size_t i=0;i<N;i++)
				ola[i]+=data[i]*window[i]*synthScale;
		}

	private:
		std::vector<double> data,xform,window;
		double synthScale;
		fftw_plan forward,inverse;
	};
}

// computes a noise profile from a sample of only the noise
class CNoiseProfiler
{
public:
	CNoiseProfiler() :
		sums(NoiseReductionDetail::B,0.0)
	{
	}

	// call before the samples of each channel of the noise sample
	void beginChannel()
	{
		buffer.clear();
	}

	void writeSample(const float s)
	{
		using namespace NoiseReductionDetail;
		buffer.push_back(s);
		if(buffer.size()==N)
		{ // a full window
			fft.analyze(buffer.data(),halfComplex,power);
			for(size_t b=0;b<B;b++)
				sums[b]+=power[b];
			windowCount++;
			buffer.erase(buffer.begin(),buffer.begin()+H);
		}
	}

	size_t getWindowCount() const { return windowCount; }

	// the mean power per frequency bin (empty if no full window was written)
	std::vector<float> getProfile() const
	{
		std::vector<float> means;
		if(windowCount>0)
			for(double sum : sums)
				means.push_back((float)(sum/windowCount));
		return means;
	}

private:
	NoiseReductionDetail::CFFT fft;
	std::vector<float> buffer;
	double halfComplex[NoiseReductionDetail::N];
	float power[NoiseReductionDetail::B];
	std::vector<double> sums;
	size_t windowCount=0;
};

// reduces the noise in one channel, given a profile from CNoiseProfiler
class CNoiseReducer
{
public:
	/*
	 * reductionDB: how much to attenuate the noise
	 * sensitivity: how far above the noise profile a frequency must be to be kept as signal (as -log10 of the
	 *              probability that the noise exceeds the threshold).  Higher removes more.
	 * freqSmoothingBands: the number of frequency bins, on either side, over which to smooth the gains (0 disables)
	 * residue: output only what would be removed
	 */
	CNoiseReducer(const std::vector<float> &profile,const unsigned sampleRate,const float reductionDB,const float sensitivity,const int _freqSmoothingBands,const bool _residue) :
		floorDB(-fabs(reductionDB)),
		nAttackBlocks(1+(int)(kAttackTime*sampleRate/NoiseReductionDetail::H)),
		nReleaseBlocks(1+(int)(kReleaseTime*sampleRate/NoiseReductionDetail::H)),
		attackStepDB(fabs(reductionDB)/nAttackBlocks),
		releaseStepDB(fabs(reductionDB)/nReleaseBlocks),
		freqSmoothingBands(std::max(0,_freqSmoothingBands)),
		residue(_residue),
		threshold(NoiseReductionDetail::B),
		ring(nAttackBlocks+kCenter+4),
		inWindow(NoiseReductionDetail::N,0.0f),
		inFill(NoiseReductionDetail::PRE),
		ola(NoiseReductionDetail::N,0.0f),
		smoothScratch(NoiseReductionDetail::B+1),
		gains(NoiseReductionDetail::B)
	{
		using namespace NoiseReductionDetail;
		if(profile.size()!=B)
			throw std::runtime_error(std::string(__func__)+" -- the noise profile has the wrong size");

		// a bin is noise iff (second greatest power) <= sensitivity * ln(10) * mean noise power
		for(size_t b=0;b<B;b++)
			threshold[b]=(float)(sensitivity*log(10.0)*profile[b]);

		for(auto &w : ring)
		{
			w.halfComplex.resize(N);
			w.power.resize(B);
			w.gainDB.resize(B);
		}
	}

	void writeSample(const float s)
	{
		inWindow[inFill++]=s;
		inputLength++;
		if(inFill==NoiseReductionDetail::N)
			step();
	}

	// call after the last writeSample(); the rest of the output becomes available
	void finish()
	{
		while(outputLength<inputLength)
		{
			inWindow[inFill++]=0.0f;
			if(inFill==NoiseReductionDetail::N)
				step();
		}
	}

	size_t available() const { return out.size(); }

	float readSample()
	{
		const float s=out.front();
		out.pop_front();
		return s;
	}

private:
	static constexpr int kCenter=2; // classification looks at windows [c-kCenter, c+kCenter]
	static constexpr double kAttackTime=0.02;
	static constexpr double kReleaseTime=0.10;

	struct Window
	{
		std::vector<double> halfComplex;
		std::vector<float> power;
		std::vector<float> gainDB;
	};

	const float floorDB;
	const int nAttackBlocks;
	const int nReleaseBlocks;
	const float attackStepDB;
	const float releaseStepDB;
	const int freqSmoothingBands;
	const bool residue;
	std::vector<float> threshold;

	NoiseReductionDetail::CFFT fft;

	std::vector<Window> ring; // windows by index % ring.size()
	Window &window(const int64_t k) { return ring[(size_t)(k%(int64_t)ring.size())]; }
	int64_t next=0; // the next window index to analyze

	std::vector<float> inWindow; // padded input samples [next*H, next*H+N)
	size_t inFill;
	std::vector<float> ola; // overlap-add accumulator for padded samples [k*H, k*H+N) where k is the next window to resynthesize

	std::deque<float> out; // finished output samples
	int64_t inputLength=0;
	int64_t outputLength=0; // output samples made so far (only up to inputLength)

	std::vector<double> smoothScratch;
	std::vector<float> gains;

	// analyzes the next window, classifies, and resynthesizes whichever window becomes final
	void step()
	{
		using namespace NoiseReductionDetail;
		const int64_t n=next++;

		// analyze window n, and advance the input window
		{
			Window &w=window(n);
			fft.analyze(inWindow.data(),w.halfComplex.data(),w.power.data());
			std::fill(w.gainDB.begin(),w.gainDB.end(),floorDB);
			std::copy(inWindow.begin()+H,inWindow.end(),inWindow.begin());
			inFill=N-H;
		}

		// classify window center, the middle of windows [center-2, center+2] (windows before 0 are silent)
		const int64_t center=n-kCenter;
		if(center>=0)
		{
			const float *powers[2*kCenter+1];
			for(int i=0;i<=2*kCenter;i++)
			{
				const int64_t k=center-kCenter+i;
				powers[i]= k>=0 ? window(k).power.data() : nullptr;
			}

			std::vector<float> &gainDB=window(center).gainDB;
			for(size_t b=0;b<B;b++)
			{
				float greatest=0.0f,second=0.0f;
				for(int i=0;i<=2*kCenter;i++)
				{
					const float p= powers[i] ? powers[i][b] : 0.0f;
					if(p>=greatest)
					{
						second=greatest;
						greatest=p;
					}
					else if(p>=second)
						second=p;
				}
				if(second>threshold[b])
					gainDB[b]=0.0f; // signal
			}

			// attack: raise the gains of the earlier windows, which haven't been resynthesized yet
			for(int j=1;j<nAttackBlocks && center-j>=0;j++)
			{
				std::vector<float> &g=window(center-j).gainDB;
				const std::vector<float> &later=window(center-j+1).gainDB;
				for(size_t b=0;b<B;b++)
					g[b]=std::max(g[b],later[b]-attackStepDB);
			}

			// release: raise the gains of the next window
			std::vector<float> &g=window(center+1).gainDB;
			for(size_t b=0;b<B;b++)
				g[b]=std::max(g[b],gainDB[b]-releaseStepDB);
		}

		// window k can no longer be changed by an attack; resynthesize it
		const int64_t k=center-(nAttackBlocks-1);
		if(k>=0)
			synthesize(k);
	}

	void synthesize(const int64_t k)
	{
		using namespace NoiseReductionDetail;
		const std::vector<float> &gainDB=window(k).gainDB;

		// frequency smoothing: the mean of the dB gains over +/- freqSmoothingBands bins
		if(freqSmoothingBands>0)
		{
			std::vector<double> &prefix=smoothScratch;
			prefix[0]=0;
			for(size_t b=0;b<B;b++)
				prefix[b+1]=prefix[b]+gainDB[b];
			for(size_t b=0;b<B;b++)
			{
				const size_t lo= b>=(size_t)freqSmoothingBands ? b-freqSmoothingBands : 0;
				const size_t hi=std::min(B-1,b+freqSmoothingBands);
				gains[b]=(float)((prefix[hi+1]-prefix[lo])/(hi-lo+1));
			}
		}
		else
			std::copy(gainDB.begin(),gainDB.end(),gains.begin());

		for(size_t b=0;b<B;b++)
		{
			const float g=powf(10.0f,gains[b]/20.0f);
			gains[b]= residue ? 1.0f-g : g;
		}

		fft.synthesize(window(k).halfComplex.data(),gains.data(),ola.data());

		// padded samples [k*H, k*H+H) are now complete; they are output samples [k*H-PRE, k*H-PRE+H)
		const int64_t first=k*(int64_t)H-(int64_t)PRE;
		const int64_t from=std::max<int64_t>(first,0);
		const int64_t to=std::min<int64_t>(first+H,inputLength);
		for(int64_t t=from;t<to;t++)
			out.push_back(ola[t-first]);
		if(to>from)
			outputLength+=to-from;

		std::copy(ola.begin()+H,ola.end(),ola.begin());
		std::fill(ola.end()-H,ola.end(),0.0f);
	}
};

#endif // HAVE_FFTW

#endif

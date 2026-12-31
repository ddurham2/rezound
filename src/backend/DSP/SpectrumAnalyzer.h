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

#ifndef __DSP_SpectrumAnalyzer_H__
#define __DSP_SpectrumAnalyzer_H__

#include "../../../config/common.h"

#ifdef HAVE_FFTW

#include <cmath>
#include <numbers>
#include <stdexcept>
#include <string>
#include <vector>

#include <fftw3.h>

/*
 * The spectrum of the most recent N samples, for the frequency analyzer.
 *
 * Fill input() with N samples (oldest first, full scale is 1.0) and call analyze().  It returns the amplitude of each
 * frequency bin 0..N/2 (bin k is k*sampleRate/N Hz), calibrated so that a sine of amplitude A reads A, i.e. a full scale
 * sine reads 0 dBFS (within the window's scalloping loss, under 1 dB, when it falls between two bins).
 *
 * The window is a 4-term Blackman-Harris: its side lobes are 92 dB down, so a loud tone doesn't hide quieter frequencies
 * around it on a display that is about 90 dB tall, at the cost of a main lobe 8 bins wide.
 *
 * windowSizeFor() picks N for a sample rate so that bins are about 5.4 Hz wide whatever the rate (8192 at 44.1 or
 * 48 kHz: 170-186 ms of audio).
 */
class CSpectrumAnalyzer
{
public:
	explicit CSpectrumAnalyzer(size_t windowSize) :
		N(windowSize),
		in(windowSize),
		out(windowSize),
		window(windowSize),
		amplitudes(windowSize/2+1),
		plan(fftw_plan_r2r_1d((int)windowSize,in.data(),out.data(),FFTW_R2HC,FFTW_ESTIMATE))
	{
		if(windowSize<4 || (windowSize&(windowSize-1))!=0)
			throw std::invalid_argument(std::string(__func__)+" -- the window size must be a power of 2");
		if(!plan)
			throw std::runtime_error(std::string(__func__)+" -- fftw had an error creating a plan");

		// periodic 4-term Blackman-Harris
		double sum=0;
		for(size_t t=0;t<N;t++)
		{
			const double x=2.0*std::numbers::pi*t/N;
			window[t]=0.35875-0.48829*cos(x)+0.14128*cos(2*x)-0.01168*cos(3*x);
			sum+=window[t];
		}
		windowSum=sum;
	}

	~CSpectrumAnalyzer()
	{
		fftw_destroy_plan(plan);
	}

	CSpectrumAnalyzer(const CSpectrumAnalyzer &)=delete;
	CSpectrumAnalyzer &operator=(const CSpectrumAnalyzer &)=delete;

	static size_t windowSizeFor(unsigned sampleRate)
	{
		size_t n=4096;
		while(n<65536 && sampleRate/(double)n>5.4*1.5) // the nearest power of 2 to sampleRate/5.4
			n*=2;
		return n;
	}

	size_t windowSize() const { return N; }
	size_t binCount() const { return N/2+1; }

	double *input() { return in.data(); }

	const std::vector<float> &analyze()
	{
		for(size_t t=0;t<N;t++)
			in[t]*=window[t];

		fftw_execute(plan);

		// out[] is halfcomplex: the real part of bin k at k (0..N/2), its imaginary part at N-k (0<k<N/2).  A sine of
		// amplitude A puts A*windowSum/2 in its bin (half in the positive and half in the negative frequency); DC and
		// N/2 have no mirror image
		const double k=2.0/windowSum;
		amplitudes[0]=(float)(fabs(out[0])/windowSum);
		for(size_t i=1;i<N/2;i++)
			amplitudes[i]=(float)(hypot(out[i],out[N-i])*k);
		amplitudes[N/2]=(float)(fabs(out[N/2])/windowSum);
		return amplitudes;
	}

private:
	const size_t N;
	std::vector<double> in,out,window;
	double windowSum=1;
	std::vector<float> amplitudes;
	fftw_plan plan;
};

#endif // HAVE_FFTW

#endif

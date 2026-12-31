/* 
 * Copyright (C) 2007 - David W. Durham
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

#include "FilterActionDialogs.h"

#include "StatusComm.h"

#include "../backend/ActionParamMappers.h"
#include "../backend/unit_conv.h"

#include <vector>

#include <QLabel>


// --- convolution -----------------------


static const double froo=log(80.0/(24.0+80.0))/log(0.5); // this is to make the middle come out 0.00dB
class CActionParamMapper_dB_gain : public AActionParamMapper
{
public:
	CActionParamMapper_dB_gain(double _defaultValue) :
		AActionParamMapper(_defaultValue)
	{
	}

	~CActionParamMapper_dB_gain() override {}

	double interpretValue(const double x) override
	{ 
		return unitRange_to_otherRange_linear(pow(x,froo),-80,24);
	}

	double uninterpretValue(const double x) override
	{
		return pow(otherRange_to_unitRange_linear(x,-80,24),1.0/froo);
	}
};


ConvolutionFilterDialog::ConvolutionFilterDialog(QWidget *mainWindow) :
	ActionParamDialog(mainWindow)
{
	// ??? still need predelay sliders
	QWidget *p0=newVertPanel(nullptr,true);
			QWidget *p1=newHorzPanel(p0,false);
				addSlider(p1,
					N_("Wet/Dry Mix"),
					"%",
					new CActionParamMapper_linear_range(50,-100,100),
					nullptr,
					true
				);

				addSlider(p1,
					N_("Input Lowpass"),
					"Hz",
					new CActionParamMapper_linear(25000.0,25000,5,100000),
					nullptr,
					false
				);

				addSlider(p1,
					N_("Input Gain"),
					"dB",
					new CActionParamMapper_dB_gain(0.0),
					dB_to_scalar,
					false
				);

				addSlider(p1,
					N_("Output Gain"),
					"dB",
					new CActionParamMapper_dB_gain(0.0),
					dB_to_scalar,
					false
				);

				addSlider(p1,
					N_("Predelay"),
					"ms",
					new CActionParamMapper_linear(50.0,100,1,500),
					nullptr,
					false
				);


				QWidget *p2=newVertPanel(p1,false);
					addDiskEntityEntry(p2,N_("Filter Kernel"),"$share/impulse_hall1.wav",DiskEntityParamValue::detAudioFilename,_("The Audio File to Use as the Filter Kernel"));

					QWidget *p3=newHorzPanel(p2,false);
						addSlider(p3,
							N_("FK Gain"),
							"x",
							new CActionParamMapper_recipsym(0.06667,30,1,50),
							nullptr,
							true
						);

						addSlider(p3,
							N_("FK Lowpass"),
							"Hz",
							new CActionParamMapper_linear(25000.0,25000,5,1000000),
							nullptr,
							false
						);

						QWidget *p4=newVertPanel(p3,false);
							addSlider(p4,
								N_("FK Rate"),
								"x",
								new CActionParamMapper_recipsym(1.0,2,2,10),
								nullptr,
								true
							);

						addCheckBoxEntry(p4,N_("Reverse"),false);

			p1=newHorzPanel(p0,false);
				addCheckBoxEntry(p1,N_("Wrap Decay back to Beginning"),false);
}





// --- arbitrary FIR filter --------------

class ActionParamMapper_arbitraryFIRFilter_freq : public AActionParamMapper
{
public:
	// is set dynamically at runtime in by CArbitraryFIRFilterDialog
	unsigned baseFrequency;
	unsigned numberOfOctaves;

    ActionParamMapper_arbitraryFIRFilter_freq() :
		AActionParamMapper(),
		baseFrequency(20),
		numberOfOctaves(11)
	{
	}

    ~ActionParamMapper_arbitraryFIRFilter_freq() override {}

	double interpretValue(const double x) override
	{
		return octave_to_freq(x*numberOfOctaves,baseFrequency);
	}

	double uninterpretValue(const double x) override
	{
		return freq_to_octave(x,baseFrequency)/numberOfOctaves;
	}
};

class CActionParamMapper_arbitraryFIRFilter_amp : public AActionParamMapper
{
public:
	CActionParamMapper_arbitraryFIRFilter_amp(double _defaultValue,int _defaultScalar,int _minScalar,int _maxScalar) :
		AActionParamMapper(_defaultValue,_defaultScalar,_minScalar,_maxScalar)
	{
	}

	~CActionParamMapper_arbitraryFIRFilter_amp() override {}

	// intention: 0dB change is always in the middle, and the range above/below the gets wider or narrower depending on s (but that s is really only a tenth of what it would normally be)
	double interpretValue(const double x) override
	{
		return scalar_to_dB(x*2)*(getScalar()/10.0);
	}

	double uninterpretValue(const double x) override
	{
		return dB_to_scalar(x/(getScalar()/10.0))/2;
	}
};

#include "../backend/DSP/Convolver.h"
class CActionParamMapper_arbitraryFIRFilter_kernelLength : public AActionParamMapper
{
public:
	// is set dynamically at runtime in by CArbitraryFIRFilterDialog
	unsigned baseFrequency;
	unsigned numberOfOctaves;

	CActionParamMapper_arbitraryFIRFilter_kernelLength(double _defaultValue) :
		AActionParamMapper(_defaultValue)
	{
	}

	~CActionParamMapper_arbitraryFIRFilter_kernelLength() override {}

#ifdef HAVE_LIBFFTW
	double interpretValue(const double x)
	{
		if(goodFilterKernelSizes.size()<=0) // first time
			goodFilterKernelSizes=TFFTConvolverTimeDomainKernel<float,float>::getGoodFilterKernelSizes();

			// use min and max to place reasonable limits on the kernel size
		return min((size_t)(4*1024*1024),max((size_t)8,goodFilterKernelSizes[(size_t)ceil(x*(goodFilterKernelSizes.size()-2))])); // -2 cause I need padding in the actual convolver
	}

	double uninterpretValue(const double x)
	{
		if(goodFilterKernelSizes.size()<=0) // first time
			goodFilterKernelSizes=TFFTConvolverTimeDomainKernel<float,float>::getGoodFilterKernelSizes();

		for(size_t t=0;t<goodFilterKernelSizes.size();t++)
		{
			if(goodFilterKernelSizes[t]==x)
				return ((double)t)/(goodFilterKernelSizes.size()-2); // -2 cause I need padding in the actual convolver
		}
		return 0;
	}
#else 
	// just for show
	double interpretValue(const double x) override { return floor(x*1024.0); }
	double uninterpretValue(const double x) override { return x/1024.0; }
#endif

private:
	vector<size_t> goodFilterKernelSizes;
};



/*
FXDEFMAP(CArbitraryFIRFilterDialog) CArbitraryFIRFilterDialogMap[]=
{
	//Message_Type			ID							Message_Handler

	FXMAPFUNC(SEL_COMMAND,		CArbitraryFIRFilterDialog::ID_BASE_FREQUENCY,		CArbitraryFIRFilterDialog::onFrequencyRangeChange),
	FXMAPFUNC(SEL_COMMAND,		CArbitraryFIRFilterDialog::ID_NUMBER_OF_OCTAVES,	CArbitraryFIRFilterDialog::onFrequencyRangeChange),
};

FXIMPLEMENT(CArbitraryFIRFilterDialog,ActionParamDialog,CArbitraryFIRFilterDialogMap,ARRAYNUMBER(CArbitraryFIRFilterDialogMap))
*/

ArbitraryFIRFilterDialog::ArbitraryFIRFilterDialog(QWidget *mainWindow) :
	ActionParamDialog(mainWindow)
{
	QWidget *p0=newHorzPanel(nullptr);
		addSlider(p0,
			N_("Wet/Dry Mix"),
			"%",
			new CActionParamMapper_linear_range(100.0,-100,100),
			nullptr,
			true
		);

		QWidget *p1=newVertPanel(p0,false);
			addGraph(p1,
				N_("Frequency Response"),
				N_("Frequency"),
				"Hz",
                freqMapper=new ActionParamMapper_arbitraryFIRFilter_freq,
				N_("Change"),
				"dB",
				new CActionParamMapper_arbitraryFIRFilter_amp(0.0,20,-100,100),
				dB_to_scalar
			);

			QWidget *p2=newHorzPanel(p1,false);
				TextParamValue *baseFreq=addNumericTextEntry(p2,
					N_("Base Frequency"),
					"Hz",
					20,
					10,
					1000,
					_("This Sets the Lowest Frequency Displayed on the Graph.\nThis is the Frequency of the First Octave.")
				);
				//baseFreq->setTarget(this);
				//baseFreq->setSelector(ID_BASE_FREQUENCY);
				connect(baseFreq,&TextParamValue::changed,this,&ArbitraryFIRFilterDialog::on_frequencyRange_changed);

				TextParamValue *numberOfOctaves=addNumericTextEntry(p2,
					N_("Number of Octaves"),
					"",
					11,
					1,
					15,
					_("This Sets the Number of Octaves Displayed on the Graph.\nBut Note that no Frequency Higher than Half of the Sound's Sampling Rate can be Affected Since it Cannot Contain a Frequency Higher than That.")
				);
				//numberOfOctaves->setTarget(this);
				//numberOfOctaves->setSelector(ID_NUMBER_OF_OCTAVES);
				connect(numberOfOctaves,&TextParamValue::changed,this,&ArbitraryFIRFilterDialog::on_frequencyRange_changed);

		p1=newVertPanel(p0,false);
			addSlider(p1,
				N_("Kernel Length"),
				"",
				new CActionParamMapper_arbitraryFIRFilter_kernelLength(1024),
				nullptr,
				false
			); 
			setTipText("Kernel Length",_("This is the Size of the Filter Kernel Computed (in samples) From Your Curve to be Convolved with the Audio"));

			addCheckBoxEntry(p1,
				N_("Undelay"),
				true,
				_("This Counteracts the Delay Side-Effect of Custom FIR Filters")
			);

	on_frequencyRange_changed();
}

void ArbitraryFIRFilterDialog::on_frequencyRange_changed()
{
	GraphParamValue *g=getGraphParam("Frequency Response");

	TextParamValue *baseFrequency=getTextParam("Base Frequency");
	TextParamValue *numberOfOctaves=getTextParam("Number of Octaves");

	freqMapper->baseFrequency=(unsigned)baseFrequency->getValue();
	freqMapper->numberOfOctaves=(unsigned)numberOfOctaves->getValue();

	g->updateNumbers();
}



MorphingArbitraryFIRFilterDialog::MorphingArbitraryFIRFilterDialog(QWidget *mainWindow) :
	ActionParamDialog(mainWindow)
{
	QWidget *p0,*p1,*p2,*p3;

	p0=newVertPanel(nullptr);
		p1=newHorzPanel(p0,false);
			GraphParamValue *g1=addGraph(p1,
				N_("Frequency Response 1"),
				N_("Frequency"),
				"Hz",
                freqMapper=new ActionParamMapper_arbitraryFIRFilter_freq,
				N_("Change"),
				"dB",
				new CActionParamMapper_arbitraryFIRFilter_amp(0.0,20,-100,100),
				dB_to_scalar
			);
			g1->setMinSize(450,280);

			p2=new QWidget();
			p2->setLayout(new QVBoxLayout);
			p2->layout()->setContentsMargins(0,0,0,0);
			p1->layout()->addWidget(p2);
				QToolButton *b;

				p2->layout()->addItem(new QSpacerItem(1, 1, QSizePolicy::Minimum, QSizePolicy::Expanding));

				b=new QToolButton;
				b->setText("->");
				b->setToolTip(_("Copy Response 1 to Response 2"));
				p2->layout()->addWidget(b);
				connect(b,&QToolButton::clicked,this,&MorphingArbitraryFIRFilterDialog::on_copy1To2);

				b=new QToolButton;
				b->setText("<->");
				b->setToolTip(_("Swap Response 1 and Response 2"));
				p2->layout()->addWidget(b);
				connect(b,&QToolButton::clicked,this,&MorphingArbitraryFIRFilterDialog::on_swap1And2);

				b=new QToolButton;
				b->setText("<-");
				b->setToolTip(_("Copy Response 2 to Response 1"));
				p2->layout()->addWidget(b);
				connect(b,&QToolButton::clicked,this,&MorphingArbitraryFIRFilterDialog::on_copy2To1);

				p2->layout()->addItem(new QSpacerItem(1, 1, QSizePolicy::Minimum, QSizePolicy::Expanding));

			GraphParamValue *g2=addGraph(p1,
				N_("Frequency Response 2"),
				N_("Frequency"),
				"Hz",
				freqMapper,
				N_("Change"),
				"dB",
				new CActionParamMapper_arbitraryFIRFilter_amp(0.0,20,-100,100),
				dB_to_scalar
			);
			g2->setMinSize(450,280);
			
		p1=newHorzPanel(p0,false);
			p2=newHorzPanel(p1,false);
			//p2->setLayoutHints(p2->getLayoutHints()&(~LAYOUT_FILL_X));

				ConstantParamValue *wetdryMix=addSlider(p2,
					N_("Wet/Dry Mix"),
					"%",
					new CActionParamMapper_linear_range(100.0,-100,100),
					nullptr,
					true
				);
				wetdryMix->setMinSize(0,150);

				p3=newVertPanel(p2,false);
					CheckBoxParamValue *useLFOCheckBox=addCheckBoxEntry(p3,
						N_("Use LFO"),
						false
					);
					//useLFOCheckBox->setTarget(this);
					//useLFOCheckBox->setSelector(ID_USE_LFO_CHECKBOX);
					connect(useLFOCheckBox,&CheckBoxParamValue::changed,this,&MorphingArbitraryFIRFilterDialog::on_useLFOCheckBox_changed);

					LFOParamValue *lfo=addLFO(p3,
						N_("Sweep LFO"),
						"ms",
						"",
						0,
						"Hz",
						20,
						true
					);
					lfo->setMinSize(0,170);

				p3=newVertPanel(p2,false);
					ConstantParamValue *kernelLength=addSlider(p3,
						N_("Kernel Length"),
						"",
						new CActionParamMapper_arbitraryFIRFilter_kernelLength(1024),
						nullptr,
						false
					); 
					setTipText("Kernel Length",_("This is the Size of the Filter Kernel Computed (in samples) From Your Curve to be Convolved with the Audio"));
					kernelLength->setMinSize(0,150);

					addCheckBoxEntry(p3,
						N_("Undelay"),
						true,
						_("This Counteracts the Delay Side-Effect of Custom FIR Filters")
					);

			p2=newVertPanel(p1,false);
			//p2->setLayoutHints(p2->getLayoutHints()&(~LAYOUT_FILL_Y));
			//p2->setLayoutHints(p2->getLayoutHints()&(~LAYOUT_FILL_X));
				TextParamValue *baseFrequency=addNumericTextEntry(p2,
					N_("Base Frequency"),
					"Hz",
					20,
					10,
					1000,
					_("This Sets the Lowest Frequency Displayed on the Graph.\nThis is the Frequency of the First Octave.")
				);
					//baseFrequency->setTarget(this);
					//baseFrequency->setSelector(ID_BASE_FREQUENCY);
					connect(baseFrequency,&TextParamValue::changed,this,&MorphingArbitraryFIRFilterDialog::on_frequencyRange_changed);
	
				TextParamValue *numberOfOctaves=addNumericTextEntry(p2,
					N_("Number of Octaves"),
					"",
					11,
					1,
					15,
					_("This Sets the Number of Octaves Displayed on the Graph.\nBut Note that no Frequency Higher than Half of the Sound's Sampling Rate can be Affected Since it Cannot Contain a Frequency Higher than That.")
				);
					//numberOfOctaves->setTarget(this);
					//numberOfOctaves->setSelector(ID_NUMBER_OF_OCTAVES);
					connect(numberOfOctaves,&TextParamValue::changed,this,&MorphingArbitraryFIRFilterDialog::on_frequencyRange_changed);
	

	on_frequencyRange_changed();
	on_useLFOCheckBox_changed();
}

void MorphingArbitraryFIRFilterDialog::on_frequencyRange_changed()
{
	GraphParamValue *g1=getGraphParam("Frequency Response 1");
	GraphParamValue *g2=getGraphParam("Frequency Response 2");

	TextParamValue *baseFrequency=getTextParam("Base Frequency");
	TextParamValue *numberOfOctaves=getTextParam("Number of Octaves");

	freqMapper->baseFrequency=(unsigned)baseFrequency->getValue();
	freqMapper->numberOfOctaves=(unsigned)numberOfOctaves->getValue();

	g1->updateNumbers();
	g2->updateNumbers();
}

void MorphingArbitraryFIRFilterDialog::on_useLFOCheckBox_changed()
{
	getLFOParam("Sweep LFO")->setEnabled(getCheckBoxParam("Use LFO")->getValue());
}

void MorphingArbitraryFIRFilterDialog::on_copy1To2()
{
	getGraphParam("Frequency Response 2")->copyFrom(getGraphParam("Frequency Response 1"));
}

void MorphingArbitraryFIRFilterDialog::on_swap1And2()
{
	getGraphParam("Frequency Response 1")->swapWith(getGraphParam("Frequency Response 2"));
}

void MorphingArbitraryFIRFilterDialog::on_copy2To1()
{
	getGraphParam("Frequency Response 1")->copyFrom(getGraphParam("Frequency Response 2"));
}

bool MorphingArbitraryFIRFilterDialog::validateOnOkay()
{
	if(getGraphParam("Frequency Response 1")->getNodes().size()!=getGraphParam("Frequency Response 2")->getNodes().size())
	{
		Error(_("Frequency Response 1 and Frequency Response 2 must contain the same number of nodes"));
		return false;
	}
	return true;
}

#include "../backend/Filters/CMorphingArbitraryFIRFilter.h"
const string MorphingArbitraryFIRFilterDialog::getExplanation() const
{
	return CMorphingArbitraryFIRFilter::getExplanation();
}









// --- noise reduction -------------------

NoiseReductionFilterDialog::NoiseReductionFilterDialog(QWidget *mainWindow) :
	ActionParamDialog(mainWindow)
{
	QWidget *p0=newVertPanel(nullptr,true);
		QLabel *label=new QLabel(_("Before running this, select a sample of only the noise to remove (a second or more is best)\nand copy it to the clipboard chosen here."));
		p0->layout()->addWidget(label);

		vector<string> clipboards;
		clipboards.push_back(N_("Native Clipboard 1"));
		clipboards.push_back(N_("Native Clipboard 2"));
		clipboards.push_back(N_("Native Clipboard 3"));
		addComboTextEntry(p0,
			N_("Noise Sample"),
			clipboards,
			ActionParamDialog::cpvtAsInteger,
			_("The clipboard holding a sample of only the noise to remove")
		);

		QWidget *p1=newHorzPanel(p0,false);
			addSlider(p1,
				N_("Noise Reduction"),
				"dB",
				new CActionParamMapper_linear_range(12.0,0,48),
				nullptr,
				false
			);
			setTipText("Noise Reduction",_("How much to attenuate the noise"));

			addSlider(p1,
				N_("Sensitivity"),
				"",
				new CActionParamMapper_linear_range(6.0,0,24),
				nullptr,
				false
			);
			setTipText("Sensitivity",_("How far above the noise sample's level a frequency must be to be kept; higher removes more"));

			CActionParamMapper_linear_range *smoothing=new CActionParamMapper_linear_range(6.0,0,12);
			smoothing->floorTheValue(true);
			addSlider(p1,
				N_("Frequency Smoothing"),
				_("bands"),
				smoothing,
				nullptr,
				false
			);
			setTipText("Frequency Smoothing",_("How many neighboring frequency bands, on each side, to smooth the reduction over; this lessens warbly artifacts"));

		addCheckBoxEntry(p0,
			N_("Output Only the Removed Noise"),
			false,
			_("Output what would be removed instead, to hear whether any of the wanted sound is being removed")
		);
}

const string NoiseReductionFilterDialog::getExplanation() const
{
	return _("Noise Reduction removes steady background noise, such as hiss, hum or a fan, using a sample of only that noise.\n\n"
		"1. Select a part of the sound (or another sound) that is only the noise, a second or more if possible, and copy it to one of the first three clipboards.\n"
		"2. Select what to clean up, and choose Noise Reduction with that clipboard as the Noise Sample.\n\n"
		"Each moment of the sound is split into frequencies, and those that aren't louder than the noise sample by the Sensitivity are turned down by the Noise Reduction amount.  "
		"Too much reduction or sensitivity can make what remains sound watery or hollow; check \"Output Only the Removed Noise\" to hear what is being taken out.");
}


// --- single pole lowpass ---------------

SinglePoleLowpassFilterDialog::SinglePoleLowpassFilterDialog(QWidget *mainWindow) :
	ActionParamDialog(mainWindow)
{
	QWidget *p=newHorzPanel(nullptr);
		addSlider(p,
			N_("Gain"),
			"x",
			new CActionParamMapper_recipsym(1.0,2,2,50),
			nullptr,
			true
		);

		addSlider(p,
			N_("Cutoff Frequency"),
			"Hz",
			new CActionParamMapper_linear(500.0,5000,5,100000),
			nullptr,
			false
		);
}

// --- single pole highpass --------------

SinglePoleHighpassFilterDialog::SinglePoleHighpassFilterDialog(QWidget *mainWindow) :
	ActionParamDialog(mainWindow)
{
	QWidget *p=newHorzPanel(nullptr);
		addSlider(p,
			N_("Gain"),
			"x",
			new CActionParamMapper_recipsym(1.0,2,2,50),
			nullptr,
			true
		);

		addSlider(p,
			N_("Cutoff Frequency"),
			"Hz",
			new CActionParamMapper_linear(1000.0,10000,5,100000),
			nullptr,
			false
		);
}

// --- bandpass --------------------------

BandpassFilterDialog::BandpassFilterDialog(QWidget *mainWindow) :
	ActionParamDialog(mainWindow)
{
	QWidget *p=newHorzPanel(nullptr);
		addSlider(p,
			N_("Gain"),
			"x",
			new CActionParamMapper_recipsym(1.0,2,2,50),
			nullptr,
			true
		);

		addSlider(p,
			N_("Center Frequency"),
			"Hz",
			new CActionParamMapper_linear(1000.0,10000,5,100000),
			nullptr,
			false
		);

		addSlider(p,
			N_("Band Width"),
			"Hz",
			new CActionParamMapper_linear(500.0,1000,5,100000),
			nullptr,
			false
		);
}

// --- notch -----------------------------

NotchFilterDialog::NotchFilterDialog(QWidget *mainWindow) :
	ActionParamDialog(mainWindow)
{
	QWidget *p=newHorzPanel(nullptr);
		addSlider(p,
			N_("Gain"),
			"x",
			new CActionParamMapper_recipsym(1.0,2,2,50),
			nullptr,
			true
		);

		addSlider(p,
			N_("Center Frequency"),
			"Hz",
			new CActionParamMapper_linear(1000.0,10000,5,100000),
			nullptr,
			false
		);

		addSlider(p,
			N_("Band Width"),
			"Hz",
			new CActionParamMapper_linear(500.0,1000,5,100000),
			nullptr,
			false
		);
}



// --- biquad resonant lowpass -----------

BiquadResLowpassFilterDialog::BiquadResLowpassFilterDialog(QWidget *mainWindow) :
	ActionParamDialog(mainWindow)
{
	QWidget *p=newHorzPanel(nullptr);
		addSlider(p,
			N_("Gain"),
			"x",
			new CActionParamMapper_recipsym(1.0,2,2,50),
			nullptr,
			true
		);

		addSlider(p,
			N_("Cutoff Frequency"),
			"Hz",
			new CActionParamMapper_linear(500.0,5000,5,100000),
			nullptr,
			false
		);

		addSlider(p,
			N_("Resonance"),
			"x",
			new CActionParamMapper_recipsym(2.0,2,1,20),
			nullptr,
			true
		);
}

// --- biquad resonant highpass ----------

BiquadResHighpassFilterDialog::BiquadResHighpassFilterDialog(QWidget *mainWindow) :
	ActionParamDialog(mainWindow)
{
	QWidget *p=newHorzPanel(nullptr);
		addSlider(p,
			N_("Gain"),
			"x",
			new CActionParamMapper_recipsym(1.0,2,2,50),
			nullptr,
			true
		);

		addSlider(p,
			N_("Cutoff Frequency"),
			"Hz",
			new CActionParamMapper_linear(500.0,5000,5,100000),
			nullptr,
			false
		);

		addSlider(p,
			N_("Resonance"),
			"x",
			new CActionParamMapper_recipsym(2.0,2,1,20),
			nullptr,
			true
		);
}

// --- biquad resonant bandpass ----------

BiquadResBandpassFilterDialog::BiquadResBandpassFilterDialog(QWidget *mainWindow) :
	ActionParamDialog(mainWindow)
{
	QWidget *p=newHorzPanel(nullptr);
		addSlider(p,
			N_("Gain"),
			"x",
			new CActionParamMapper_recipsym(1.0,2,2,50),
			nullptr,
			true
		);

		addSlider(p,
			N_("Center Frequency"),
			"Hz",
			new CActionParamMapper_linear(500.0,5000,5,100000),
			nullptr,
			false
		);

		addSlider(p,
			N_("Resonance"),
			"x",
			new CActionParamMapper_recipsym(2.0,2,1,20),
			nullptr,
			true
		);
}


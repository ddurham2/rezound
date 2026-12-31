#include "FrequencyAnalyzer.h"

#include <cmath>
#include <algorithm>

#include <QPainter>
#include <QPainterPath>
#include <QMouseEvent>
#include <QTimerEvent>
#include <QLinearGradient>

#include "Knob.h"
#include "MeterStyle.h"
#include "UiSignals.h"
#include "settings.h"

#include "../backend/ASoundPlayer.h"
#include "../backend/settings.h"

using namespace MeterStyle;

static constexpr double PEAK_FALL_DB_PER_SECOND=20; // how fast a held peak falls once its hold time is up
static constexpr double DEFAULT_PEAK_HOLD_SECONDS=1.5;
static constexpr double SCALE_MIN_DB=-96,SCALE_MAX_DB=24,SCALE_STEP_DB=6;
static constexpr double MIN_PLOT_WIDTH=240;
static constexpr double SILENCE_DB=-240; // what a bin with nothing in it reads

struct FrequencyAnalyzerGeometry
{
	QRectF bed; // the rounded panel everything is drawn on
	QRectF plot; // the spectrum
	double levelLabelsLeft; // the dB labels are right-aligned between here and the plot
};

// from the plot's bottom to the frequency labels: room for the lowest level label, which is centered on the bottom
static double frequencyLabelsGap(const QFontMetricsF &fm)
{
	return fm.height()/2+2;
}

static QString formatFrequencyLabel(double frequency)
{
	if(frequency>=1000)
		return QString::number(frequency/1000,'g',3)+"k";
	return QString::number(frequency,'g',4);
}

static QString formatFrequency(double frequency)
{
	if(frequency>=10000)
		return QString::number(frequency/1000,'f',1)+" kHz";
	if(frequency>=1000)
		return QString::number(frequency/1000,'f',2)+" kHz";
	return QString::number(std::lround(frequency))+" Hz";
}

static QString formatTenthsDB(double dB)
{
	if(dB<=SILENCE_DB+1)
		return MINUS_SIGN+QString(QChar(0x221E)); // -infinity
	if(std::fabs(dB)<0.05)
		return "0.0";
	return (dB<0 ? QString(MINUS_SIGN) : QString("+"))+QString::number(std::fabs(dB),'f',1);
}


FrequencyAnalyzer::FrequencyAnalyzer(QWidget *parent) :
	QWidget(parent)
{
	setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Expanding);
	setMouseTracking(true); // for the frequency under the mouse

	const auto newKnob=[this](const QString &label,const QString &unit,double minimum,double maximum,double step,double defaultValue) {
		Knob *k=new Knob(this);
		k->setColorScheme(Knob::MeterColors);
		k->setLabel(label);
		k->setUnit(unit);
		k->setRange(minimum,maximum);
		k->setStep(step);
		k->setDefaultValue(defaultValue);
		k->setValue(defaultValue);
		return k;
	};

	// not remembered: it's for a moment's closer look
	m_scaleKnob=newKnob(tr("Scale"),"dB",SCALE_MIN_DB,SCALE_MAX_DB,SCALE_STEP_DB,0);
	m_scaleKnob->setOrigin(0.0);
	m_scaleKnob->setShowPlusSign(true);
	m_scaleKnob->setToolTip(tr("Moves the top of the scale, e.g. down to see quiet frequencies"));
	connect(m_scaleKnob,&Knob::valueChanged,this,[this](double v){
		m_topDB=v;
		update();
	});

	m_peaksKnob=newKnob(tr("Peaks"),"s",0,5,0.1,DEFAULT_PEAK_HOLD_SECONDS);
	m_peaksKnob->setToolTip(tr("How long each frequency's peak is held before it falls"));
	connect(m_peaksKnob,&Knob::valueEdited,this,[](double v){
		gAnalyzerPeakFallDelayTime=(unsigned)std::lround(v*1000);
		saveSettingsNow();
	});

	showSettingsOnKnobs();
	connect(UiSignals::get(),&UiSignals::resetLayout,this,&FrequencyAnalyzer::resetKnobs);
}

FrequencyAnalyzer::~FrequencyAnalyzer()
{
}

vector<Knob *> FrequencyAnalyzer::knobs() const
{
	return {m_scaleKnob,m_peaksKnob};
}

void FrequencyAnalyzer::showSettingsOnKnobs()
{
	m_peaksKnob->setValue(gAnalyzerPeakFallDelayTime/1000.0);
}

void FrequencyAnalyzer::resetKnobs()
{
	gAnalyzerPeakFallDelayTime=(unsigned)std::lround(DEFAULT_PEAK_HOLD_SECONDS*1000);
	saveSettingsNow();
	showSettingsOnKnobs();
	m_scaleKnob->setValue(0);
}

void FrequencyAnalyzer::setSoundPlayer(ASoundPlayer *soundPlayer)
{
	m_soundPlayer=soundPlayer;

	if(m_timerId>=0)
		killTimer(m_timerId);
	m_timerId=-1;
	m_haveSpectrum=false;

	if(!m_soundPlayer)
		return;

	showSettingsOnKnobs(); // the settings have been read by now (this widget is made before they are)
	m_sinceLastUpdate.start();
	m_timerId=startTimer(gMeterUpdateTime);
}

void FrequencyAnalyzer::timerEvent(QTimerEvent *e)
{
	if(e->timerId()!=m_timerId)
	{
		QWidget::timerEvent(e);
		return;
	}

	const double seconds=m_sinceLastUpdate.restart()/1000.0;
	if(!gFrequencyAnalyzerEnabled || !m_soundPlayer || !m_soundPlayer->getFrequencySpectrum(m_amplitudes,m_binHz))
	{
		if(m_haveSpectrum)
		{
			m_haveSpectrum=false;
			update();
		}
		return;
	}

	if(m_levelDB.size()!=m_amplitudes.size())
	{
		m_levelDB.assign(m_amplitudes.size(),SILENCE_DB);
		m_holdDB.assign(m_amplitudes.size(),SILENCE_DB);
		m_holdTimeLeft.assign(m_amplitudes.size(),0);
	}

	// each frequency's level, and its peak, which is held for a while and then falls
	const float holdTime=gAnalyzerPeakFallDelayTime/1000.0f;
	const float fall=PEAK_FALL_DB_PER_SECOND*seconds;
	for(size_t k=0;k<m_amplitudes.size();k++)
	{
		const float dB= m_amplitudes[k]>0 ? max((float)SILENCE_DB,20*log10f(m_amplitudes[k])) : (float)SILENCE_DB;
		m_levelDB[k]=dB;
		if(dB>=m_holdDB[k])
		{
			m_holdDB[k]=dB;
			m_holdTimeLeft[k]=holdTime;
		}
		else if(m_holdTimeLeft[k]>0)
			m_holdTimeLeft[k]-=seconds;
		else
			m_holdDB[k]=max(m_holdDB[k]-fall,dB);
	}
	m_haveSpectrum=true;
	update();
}


// --- layout --------------------------------------------------------------------

FrequencyAnalyzer::Geometry FrequencyAnalyzer::geometry() const
{
	Geometry g;
	const QFontMetricsF fm(smallFont(font()));

	g.bed=QRectF(rect()).adjusted(1.5,1.5,-1.5,-1.5);
	const QRectF inner=g.bed.adjusted(BED_PADDING,BED_PADDING,-BED_PADDING,-BED_PADDING);

	const double levelLabelsWidth=fm.horizontalAdvance(MINUS_SIGN+QString("96"))+6;
	const double frequencyLabelsHeight=frequencyLabelsGap(fm)+fm.height()+1;
	const double knobArea= m_knobAreaWidth>0 ? m_knobAreaWidth+14 : 0; // with a divider

	g.levelLabelsLeft=inner.left();
	g.plot=QRectF(QPointF(inner.left()+levelLabelsWidth,inner.top()+fm.height()/2),QPointF(inner.right()-knobArea,inner.bottom()-frequencyLabelsHeight));
	return g;
}

double FrequencyAnalyzer::lowFrequency() const
{
	return 20;
}

double FrequencyAnalyzer::highFrequency() const
{
	if(m_binHz>0 && m_levelDB.size()>1)
		return max(lowFrequency()*10,min(20000.0,m_binHz*(m_levelDB.size()-1))); // (half the sample rate if lower)
	return 20000;
}

double FrequencyAnalyzer::xForFrequency(const Geometry &g,double frequency) const
{
	return g.plot.left()+g.plot.width()*log(frequency/lowFrequency())/log(highFrequency()/lowFrequency());
}

double FrequencyAnalyzer::frequencyAtX(const Geometry &g,double x) const
{
	return lowFrequency()*pow(highFrequency()/lowFrequency(),(x-g.plot.left())/g.plot.width());
}

double FrequencyAnalyzer::yForDB(const Geometry &g,double dB) const
{
	const double f=std::clamp((m_topDB-dB)/SCALE_SPAN_DB,0.0,1.0);
	return g.plot.top()+f*g.plot.height();
}

void FrequencyAnalyzer::columnLevels(const Geometry &g,const vector<float> &binDB,vector<double> &columns) const
{
	const int n=max(0,(int)std::ceil(g.plot.width()));
	columns.assign(n,SILENCE_DB);
	if(binDB.size()<3 || m_binHz<=0)
		return;
	const double lastBin=binDB.size()-1;
	for(int i=0;i<n;i++)
	{
		// the bins (as real numbers) this column covers
		const double k0=frequencyAtX(g,g.plot.left()+i)/m_binHz;
		const double k1=frequencyAtX(g,g.plot.left()+i+1)/m_binHz;
		const long lo=max(1L,(long)std::ceil(k0)),hi=min((long)lastBin,(long)std::floor(k1));
		if(lo<=hi)
		{ // the loudest bin in it
			float m=binDB[lo];
			for(long k=lo+1;k<=hi;k++)
				m=max(m,binDB[k]);
			columns[i]=m;
		}
		else
		{ // between two bins: the level between them, at the column's middle
			const double kc=std::clamp((k0+k1)/2,1.0,lastBin);
			const size_t a=(size_t)kc,b=min((size_t)lastBin,a+1);
			const double t=kc-a;
			columns[i]=binDB[a]+(binDB[b]-binDB[a])*t;
		}
	}
}

void FrequencyAnalyzer::resizeEvent(QResizeEvent *e)
{
	QWidget::resizeEvent(e);
	const QRectF inner=QRectF(rect()).adjusted(1.5+BED_PADDING,1.5+BED_PADDING,-1.5-BED_PADDING,-1.5-BED_PADDING);
	m_knobAreaWidth=MeterStyle::layoutKnobs(knobs(),inner);
}

QSize FrequencyAnalyzer::sizeHint() const
{
	return QSize(520,200);
}

QSize FrequencyAnalyzer::minimumSizeHint() const
{
	int knobsWidth=0;
	for(Knob *k : knobs())
	{
		const int d=k->knobDiameter();
		k->setKnobDiameter(36);
		knobsWidth=max(knobsWidth,k->sizeHint().width());
		k->setKnobDiameter(d);
	}
	const QFontMetrics fm(smallFont(font()));
	const int levelLabelsWidth=fm.horizontalAdvance(MINUS_SIGN+QString("96"))+6;
	return QSize((int)(2*BED_PADDING+3+levelLabelsWidth+MIN_PLOT_WIDTH+14+knobsWidth),max(110,(int)(2*BED_PADDING)+3+MeterStyle::knobsMinimumHeight(knobs())));
}


// --- painting ------------------------------------------------------------------

void FrequencyAnalyzer::paintEvent(QPaintEvent * /*e*/)
{
	const Geometry g=geometry();
	const QRectF &plot=g.plot;
	const double bottomDB=m_topDB-SCALE_SPAN_DB;

	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing);

	paintBed(p,g.bed);
	if(m_knobAreaWidth>0)
	{
		const double x=std::round(g.bed.right()-BED_PADDING-m_knobAreaWidth-7)+0.5;
		p.setPen(QPen(BED_EDGE,1));
		p.drawLine(QPointF(x,g.bed.top()+BED_PADDING),QPointF(x,g.bed.bottom()-BED_PADDING));
	}
	if(plot.width()<10 || plot.height()<10)
		return;

	const QFont small=smallFont(font());
	const QFontMetricsF fm(small);
	p.setFont(small);

	// the plot, sunken
	QPainterPath plotShape;
	plotShape.addRoundedRect(plot,3.5,3.5);
	p.setPen(Qt::NoPen);
	p.setBrush(QColor(12,14,16));
	p.drawPath(plotShape);

	// levels: a line every 6 dB (12 if too close), labels as often as they fit with room between them
	const double pixelsPerDB=plot.height()/SCALE_SPAN_DB;
	const double lineStep= 6*pixelsPerDB>=6 ? 6 : 12;
	double labelStep=48;
	for(double s : {6.0,12.0,24.0,48.0})
		if(s>=lineStep && s*pixelsPerDB>=fm.height()*1.5)
		{
			labelStep=s;
			break;
		}
	for(double dB=0;dB<=SCALE_SPAN_DB+0.001;dB+=lineStep)
	{
		const double level=m_topDB-dB;
		const double y=std::round(yForDB(g,level))+0.5;
		const bool labelled=std::fmod(dB,labelStep)==0;
		if(dB>0 && dB<SCALE_SPAN_DB)
		{
			p.setPen(QPen(QColor(255,255,255,labelled ? 58 : 30),1));
			p.drawLine(QPointF(plot.left()+1,y),QPointF(plot.right()-1,y));
		}
		if(!labelled)
			continue;
		p.setPen(SCALE_TEXT);
		const QString text=formatWholeDB(level);
		double ty=y-fm.height()/2;
		ty=std::clamp(ty,plot.top()-fm.height()/2,plot.bottom()-fm.height()/2);
		p.drawText(QRectF(g.levelLabelsLeft,ty,plot.left()-6-g.levelLabelsLeft,fm.height()),Qt::AlignRight|Qt::AlignVCenter,text);
	}

	// frequencies: a faint line at each 1-9 times a power of ten; labels as often as they fit, 100, 1k and 10k
	// first, then 20, 200, 2k and 20k, then the 5s, then the 3s and 4s, then the rest
	{
		const double low=lowFrequency(),high=highFrequency();
		vector<pair<double,double>> taken; // label extents
		vector<double> labelled;
		for(const vector<int> &tier : vector<vector<int>>{{1},{2},{5},{3,4},{6,7,8,9}})
		{
			for(int m : tier)
				for(double decade=10;decade<=10000;decade*=10)
				{
					const double f=m*decade;
					if(f<low-0.5 || f>high+0.5)
						continue;
					const double x=xForFrequency(g,f);
					const QString text=formatFrequencyLabel(f);
					const double w=fm.horizontalAdvance(text);
					const double left=std::clamp(x-w/2,plot.left(),plot.right()-w);
					bool fits=true;
					for(auto [a,b] : taken)
						if(left<b+8 && left+w+8>a)
							fits=false;
					if(!fits)
						continue;
					taken.push_back({left,left+w});
					labelled.push_back(f);
					p.setPen(SCALE_TEXT);
					p.drawText(QPointF(left,plot.bottom()+frequencyLabelsGap(fm)+fm.ascent()),text);
				}
		}
		for(double decade=10;decade<=10000;decade*=10)
			for(int m=1;m<=9;m++)
			{
				const double f=m*decade;
				if(f<=low+0.5 || f>=high-0.5)
					continue;
				const bool isLabelled=std::find(labelled.begin(),labelled.end(),f)!=labelled.end();
				const double x=std::round(xForFrequency(g,f))+0.5;
				p.setPen(QPen(QColor(255,255,255,isLabelled ? 58 : 26),1));
				p.drawLine(QPointF(x,plot.top()+1),QPointF(x,plot.bottom()-1));
			}
		p.setPen(NAME_TEXT);
		p.drawText(QRectF(g.levelLabelsLeft,plot.bottom()+frequencyLabelsGap(fm),plot.left()-6-g.levelLabelsLeft,fm.height()),Qt::AlignRight|Qt::AlignTop,"Hz");
	}

	// the spectrum
	vector<double> levels;
	if(m_haveSpectrum)
	{
		p.save();
		p.setClipPath(plotShape);

		columnLevels(g,m_levelDB,levels);
		QPainterPath curve;
		for(size_t i=0;i<levels.size();i++)
		{
			const QPointF pt(plot.left()+i+0.5,yForDB(g,levels[i]));
			if(i==0)
				curve.moveTo(pt);
			else
				curve.lineTo(pt);
		}
		QPainterPath area(curve);
		area.lineTo(plot.left()+levels.size(),plot.bottom()+1);
		area.lineTo(plot.left(),plot.bottom()+1);
		area.closeSubpath();

		// the level meters' colors, by level
		QLinearGradient colors(0,plot.top(),0,plot.bottom());
		for(int i=0;i<=24;i++)
			colors.setColorAt(i/24.0,colorAtDB(m_topDB-SCALE_SPAN_DB*i/24.0));
		p.setPen(Qt::NoPen);
		p.setOpacity(0.8);
		p.fillPath(area,colors);
		p.setOpacity(1);

		// a darker floor, so the fill fades toward the bottom
		QLinearGradient shade(0,plot.top(),0,plot.bottom());
		shade.setColorAt(0,QColor(0,0,0,0));
		shade.setColorAt(1,QColor(0,0,0,110));
		p.fillPath(area,shade);

		QLinearGradient edge(colors);
		for(int i=0;i<=24;i++)
			edge.setColorAt(i/24.0,colorAtDB(m_topDB-SCALE_SPAN_DB*i/24.0).lighter(140));
		p.setPen(QPen(QBrush(edge),1.3));
		p.setBrush(Qt::NoBrush);
		p.drawPath(curve);

		// the held peaks
		vector<double> holds;
		columnLevels(g,m_holdDB,holds);
		QPainterPath holdLine;
		for(size_t i=0;i<holds.size();i++)
		{
			const QPointF pt(plot.left()+i+0.5,yForDB(g,holds[i])-0.5);
			if(i==0)
				holdLine.moveTo(pt);
			else
				holdLine.lineTo(pt);
		}
		p.setPen(QPen(QColor(236,241,246,140),1));
		p.drawPath(holdLine);
		p.restore();
	}
	else
	{
		QString why;
#ifndef HAVE_FFTW
		why=tr("ReZound was built without fftw, which the frequency analyzer needs");
#else
		if(!gFrequencyAnalyzerEnabled)
			why=tr("The frequency analyzer is turned off");
#endif
		if(!why.isEmpty())
		{
			p.setPen(NAME_TEXT);
			p.drawText(plot.adjusted(8,8,-8,-8),Qt::AlignCenter|Qt::TextWordWrap,why);
		}
	}

	// a dark edge makes it look sunken
	p.setBrush(Qt::NoBrush);
	p.setPen(QPen(QColor(7,8,10),1));
	p.drawPath(plotShape);
	p.setPen(QPen(QColor(0,0,0,150),1));
	p.drawLine(QPointF(plot.left()+3,plot.top()+1.5),QPointF(plot.right()-3,plot.top()+1.5));

	// the frequency (and level) under the mouse
	if(m_hover && plot.contains(*m_hover))
	{
		const double x=std::round(m_hover->x())+0.5;
		p.setPen(QPen(QColor(0,0,0,160),3));
		p.drawLine(QPointF(x,plot.top()+1),QPointF(x,plot.bottom()-1));
		p.setPen(QPen(QColor(242,246,250),1,Qt::DashLine));
		p.drawLine(QPointF(x,plot.top()+1),QPointF(x,plot.bottom()-1));

		QString text=formatFrequency(frequencyAtX(g,m_hover->x()));
		const size_t column=(size_t)std::max(0.0,m_hover->x()-plot.left());
		if(column<levels.size())
		{
			text+="   "+formatTenthsDB(levels[column])+" dBFS";
			const double y=yForDB(g,levels[column]);
			if(levels[column]>bottomDB)
			{
				// back to the level scale
				const double hy=std::round(y)+0.5;
				p.setPen(QPen(QColor(0,0,0,160),3));
				p.drawLine(QPointF(plot.left()+1,hy),QPointF(x,hy));
				p.setPen(QPen(QColor(242,246,250),1,Qt::DashLine));
				p.drawLine(QPointF(plot.left()+1,hy),QPointF(x,hy));

				p.setPen(QPen(QColor(15,17,19),1.5));
				p.setBrush(QColor(242,246,250));
				p.drawEllipse(QPointF(x,y),3,3);
			}
		}
		paintBubble(p,text,font(),x,plot.top()+4,plot.left()+2,plot.right()-2);
	}
}

void FrequencyAnalyzer::mouseMoveEvent(QMouseEvent *e)
{
	m_hover=e->position();
	update();
	QWidget::mouseMoveEvent(e);
}

void FrequencyAnalyzer::leaveEvent(QEvent *e)
{
	m_hover.reset();
	update();
	QWidget::leaveEvent(e);
}

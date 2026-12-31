#include "LevelMeters.h"

#include <cmath>
#include <algorithm>

#include <QPainter>
#include <QPainterPath>
#include <QMouseEvent>
#include <QTimerEvent>
#include <QLinearGradient>
#include <QFrame>
#include <QLabel>
#include <QToolButton>
#include <QHBoxLayout>
#include <QTimer>

#include "Knob.h"
#include "UiSignals.h"
#include "../backend/settings.h"

#include "../backend/unit_conv.h"
#include "../backend/ASoundPlayer.h"
#include "../backend/ASoundRecorder.h"
#include "settings.h"

static constexpr double PEAK_FALL_DB_PER_SECOND=20; // how fast a held peak falls once its hold time is up
static constexpr double BED_PADDING=8;
static constexpr int KNOB_GAP=6;
static constexpr double MAX_CHANNEL_HEIGHT=50; // taller looks silly: the meters are centered in the extra room
static constexpr double DEFAULT_PEAK_HOLD_SECONDS=1.5;
static constexpr unsigned DEFAULT_RMS_WINDOW_MS=200;
static constexpr double SCALE_MIN_DB=-96,SCALE_MAX_DB=24,SCALE_STEP_DB=6;
static const QChar MINUS_SIGN(0x2212);

// the meter's colors, from dark green through yellow to red, set in dB so the range can move past them
static const struct { double dB; QColor color; } COLOR_ZONES[]={
	{-60,QColor(31,140,64)},
	{-24,QColor(60,207,78)},
	{-15,QColor(168,210,58)},
	{-9,QColor(232,196,52)},
	{-4,QColor(240,138,44)},
	{-1,QColor(239,59,51)},
	{0,QColor(239,59,51)}
};

static QColor colorAtDB(double dB)
{
	const size_t n=sizeof(COLOR_ZONES)/sizeof(*COLOR_ZONES);
	if(dB<=COLOR_ZONES[0].dB)
		return COLOR_ZONES[0].color;
	for(size_t i=1;i<n;i++)
	{
		if(dB<=COLOR_ZONES[i].dB)
		{
			const double f=(dB-COLOR_ZONES[i-1].dB)/(COLOR_ZONES[i].dB-COLOR_ZONES[i-1].dB);
			const QColor &a=COLOR_ZONES[i-1].color,&b=COLOR_ZONES[i].color;
			return QColor::fromRgbF(a.redF()+(b.redF()-a.redF())*f,a.greenF()+(b.greenF()-a.greenF())*f,a.blueF()+(b.blueF()-a.blueF())*f);
		}
	}
	return COLOR_ZONES[n-1].color;
}

static double toDB(sample_t level)
{
	if(level<=0)
		return -HUGE_VAL;
	return amp_to_dBFS((mix_sample_t)level);
}

// one decimal from -9.9 up (where it matters), whole numbers below, a + sign above 0
static QString formatDB(double dB)
{
	if(!std::isfinite(dB) || dB<-999)
		return MINUS_SIGN+QString(QChar(0x221E)); // -infinity
	if(dB>-10)
	{
		const QString s=QString::number(std::fabs(dB),'f',1);
		if(s=="0.0")
			return s;
		return (dB<0 ? QString(MINUS_SIGN) : QString("+"))+s;
	}
	return MINUS_SIGN+QString::number((long)std::lround(std::fabs(dB)));
}

static QString channelName(unsigned channel,unsigned channelCount)
{
	if(channelCount==1)
		return QString();
	if(channelCount==2)
		return channel==0 ? "L" : "R";
	return QString::number(channel+1);
}

static QFont smallFont(const QFont &f)
{
	QFont s(f);
	if(s.pointSizeF()>0)
		s.setPointSizeF(s.pointSizeF()*0.9);
	return s;
}

static const QColor BED_TOP(29,33,37),BED_BOTTOM(21,24,27),BED_EDGE(42,48,55);
static const QColor SCALE_TEXT(179,188,198),NAME_TEXT(154,164,175),READOUT_TEXT(227,233,239),CLIP_TEXT(255,90,79);
static const QColor MAJOR_TICK(170,180,191),MINOR_TICK(93,102,112);


LevelMeters::LevelMeters(QWidget *parent,bool showsRMS) :
	QWidget(parent)
{
	setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Expanding);
	setMouseTracking(true); // for the level under the mouse
	setAttribute(Qt::WA_OpaquePaintEvent,false);

	const auto newKnob=[this](const QString &label,const QString &unit,double minimum,double maximum,double step,double defaultValue) {
		Knob *k=new Knob(this);
		k->setColorScheme(Knob::MeterColors);
		k->setLabel(label);
		k->setUnit(unit);
		k->setRange(minimum,maximum);
		k->setStep(step);
		k->setDefaultValue(defaultValue);
		k->setValue(defaultValue);
		connect(k,&Knob::valueEdited,this,[this]{
			if(m_knobTip)
				m_knobTip->hide(); // they've found the knobs
		});
		return k;
	};

	m_peaksKnob=newKnob(tr("Peaks"),"s",0,5,0.1,DEFAULT_PEAK_HOLD_SECONDS);
	m_peaksKnob->setToolTip(tr("How long a peak is held before it falls"));
	connect(m_peaksKnob,&Knob::valueEdited,this,[](double v){
		gMaxPeakFallDelayTime=(unsigned)std::lround(v*1000);
		saveSettingsNow();
		Q_EMIT UiSignals::get()->meterSettingsChanged();
	});

	if(showsRMS)
	{
		m_RMSKnob=newKnob(tr("RMS Time"),"ms",10,1000,0,DEFAULT_RMS_WINDOW_MS);
		m_RMSKnob->setLogarithmic(true);
		m_RMSKnob->setToolTip(tr("How much audio the RMS level averages over"));
		connect(m_RMSKnob,&Knob::valueEdited,this,[this](double v){
			gMeterRMSWindowTime=(unsigned)std::lround(v);
			RMSWindowTimeChanged();
			saveSettingsNow();
			Q_EMIT UiSignals::get()->meterSettingsChanged();
		});
	}

	// not remembered: it's for a moment's closer look
	m_scaleKnob=newKnob(tr("Scale"),"dB",SCALE_MIN_DB,SCALE_MAX_DB,SCALE_STEP_DB,0);
	m_scaleKnob->setOrigin(0.0);
	m_scaleKnob->setShowPlusSign(true);
	m_scaleKnob->setToolTip(tr("Moves the top of the scale, e.g. down to read a quiet noise floor"));
	connect(m_scaleKnob,&Knob::valueChanged,this,[this](double v){
		m_topDB=v;
		update();
	});

	showSettingsOnKnobs();
	connect(UiSignals::get(),&UiSignals::meterSettingsChanged,this,&LevelMeters::showSettingsOnKnobs);
	connect(UiSignals::get(),&UiSignals::resetLayout,this,&LevelMeters::resetKnobs);
}

vector<Knob *> LevelMeters::knobs() const
{
	vector<Knob *> v;
	for(Knob *k : {m_peaksKnob,m_RMSKnob,m_scaleKnob})
		if(k)
			v.push_back(k);
	return v;
}

void LevelMeters::showSettingsOnKnobs()
{
	m_peaksKnob->setValue(gMaxPeakFallDelayTime/1000.0);
	if(m_RMSKnob)
		m_RMSKnob->setValue(gMeterRMSWindowTime);
}

void LevelMeters::resetKnobs()
{
	if(m_RMSKnob)
	{ // (only one of the meters needs to do this, but doing it twice is harmless)
		gMeterRMSWindowTime=DEFAULT_RMS_WINDOW_MS;
		RMSWindowTimeChanged();
	}
	gMaxPeakFallDelayTime=(unsigned)std::lround(DEFAULT_PEAK_HOLD_SECONDS*1000);
	saveSettingsNow();
	showSettingsOnKnobs();
	m_scaleKnob->setValue(0);
}

void LevelMeters::resizeEvent(QResizeEvent *e)
{
	QWidget::resizeEvent(e);
	layoutKnobs();
}

void LevelMeters::layoutKnobs()
{
	const vector<Knob *> ks=knobs();
	const QRectF inner=QRectF(rect()).adjusted(1.5+BED_PADDING,1.5+BED_PADDING,-1.5-BED_PADDING,-1.5-BED_PADDING);
	const double available=inner.height();

	// stacked, at the largest size that fits
	for(int diameter : {44,40,36})
	{
		int total=0,widest=0;
		for(Knob *k : ks)
		{
			k->setKnobDiameter(diameter);
			total+=k->sizeHint().height();
			widest=max(widest,k->sizeHint().width());
		}
		total+=KNOB_GAP*(ks.size()-1);
		if(total<=available)
		{
			double y=inner.top()+(available-total)/2;
			for(Knob *k : ks)
			{
				const QSize s=k->sizeHint();
				k->setGeometry((int)std::round(inner.right()-widest+(widest-s.width())/2.0),(int)std::round(y),s.width(),s.height());
				y+=s.height()+KNOB_GAP;
			}
			m_knobAreaWidth=widest;
			return;
		}
	}

	// otherwise side by side, centered vertically
	int diameter=28;
	for(int d : {40,36,32,28})
	{
		int tallest=0;
		for(Knob *k : ks)
		{
			k->setKnobDiameter(d);
			tallest=max(tallest,k->sizeHint().height());
		}
		if(tallest<=available)
		{
			diameter=d;
			break;
		}
	}
	int total=0,tallest=0;
	for(Knob *k : ks)
	{
		k->setKnobDiameter(diameter);
		total+=k->sizeHint().width();
		tallest=max(tallest,k->sizeHint().height());
	}
	total+=KNOB_GAP*(ks.size()-1);
	double x=inner.right()-total;
	for(Knob *k : ks)
	{
		const QSize s=k->sizeHint();
		k->setGeometry((int)std::round(x),(int)std::round(inner.top()+(available-s.height())/2),s.width(),s.height());
		x+=s.width()+KNOB_GAP;
	}
	m_knobAreaWidth=total;
}

int LevelMeters::knobsMinimumHeight() const
{
	int tallest=0;
	for(Knob *k : knobs())
	{
		const int d=k->knobDiameter();
		const_cast<Knob *>(k)->setKnobDiameter(28);
		tallest=max(tallest,k->sizeHint().height());
		const_cast<Knob *>(k)->setKnobDiameter(d);
	}
	return tallest;
}

void LevelMeters::showKnobTipOnce()
{
	const string key="Meters" DOT "Level" DOT "knobTipShown";
	if(gSettingsRegistry->get<bool>(key,false))
		return;
	gSettingsRegistry->edit().set<bool>(key,true);

	m_knobTip=new QFrame(this);
	m_knobTip->setObjectName("knobTip");
	m_knobTip->setStyleSheet("QFrame#knobTip { background: #2b3a4a; border: 1px solid #47617c; border-radius: 7px; } QLabel { color: #e7f0f8; } QToolButton { color: #e7f0f8; border: none; }");
	QHBoxLayout *l=new QHBoxLayout(m_knobTip);
	l->setContentsMargins(10,6,4,6);
	QLabel *text=new QLabel(tr("<b>Tip:</b> drag a knob up or down, or use the mouse wheel on it. Right-click resets it."),m_knobTip);
	text->setWordWrap(true);
	l->addWidget(text,1);
	QToolButton *close=new QToolButton(m_knobTip);
	close->setText(QString(QChar(0x00D7)));
	close->setAccessibleName(tr("Dismiss the tip"));
	connect(close,&QToolButton::clicked,m_knobTip,&QWidget::hide);
	l->addWidget(close,0,Qt::AlignTop);

	m_knobTip->setFixedWidth(260);
	m_knobTip->adjustSize();
	const QRect knobArea=m_peaksKnob->geometry();
	m_knobTip->move(max(4,(int)(width()-m_knobAreaWidth-BED_PADDING-20-m_knobTip->width())),max(4,knobArea.top()));
	m_knobTip->show();
	m_knobTip->raise();
	QTimer::singleShot(30000,m_knobTip,&QWidget::hide);
}

LevelMeters::~LevelMeters()
{
}

void LevelMeters::initialize(unsigned channelCount,bool justCleanup)
{
	if(m_timerId>=0)
		killTimer(m_timerId);
	m_timerId=-1;
	m_channels.clear();

	if(!justCleanup)
	{
		showSettingsOnKnobs(); // the settings have been read by now (the meters are made before they are)
		m_channels.resize(channelCount);
		m_sinceLastUpdate.start();
		m_timerId=startTimer(gMeterUpdateTime);
	}
	updateGeometry();
	update();
}

void LevelMeters::resetGrandMaxPeakLevels()
{
	for(Channel &c : m_channels)
		c.grandMaxPeakLevel=0;
	update();
}

void LevelMeters::setLevel(unsigned channel,sample_t RMSLevel,sample_t peakLevel)
{
	if(channel>=m_channels.size())
		return;
	Channel &c=m_channels[channel];
	c.RMSdB=toDB(RMSLevel);
	c.peakdB=toDB(peakLevel);
	if(peakLevel>c.grandMaxPeakLevel)
		c.grandMaxPeakLevel=peakLevel;
}

void LevelMeters::timerEvent(QTimerEvent *e)
{
	if(e->timerId()!=m_timerId)
	{
		QWidget::timerEvent(e);
		return;
	}

	const double seconds=m_sinceLastUpdate.restart()/1000.0;
	if(gLevelMetersEnabled && !m_channels.empty())
	{
		updateMeters();

		// a new high peak is held for a while, then falls
		for(Channel &c : m_channels)
		{
			if(c.peakdB>=c.holddB)
			{
				c.holddB=c.peakdB;
				c.holdTimeLeft=gMaxPeakFallDelayTime/1000.0;
			}
			else if(c.holdTimeLeft>0)
				c.holdTimeLeft-=seconds;
			else
				c.holddB=max(c.holddB-PEAK_FALL_DB_PER_SECOND*seconds,c.peakdB);
		}
	}
	update();
}


// --- layout --------------------------------------------------------------------

LevelMeters::Geometry LevelMeters::geometry() const
{
	Geometry g;
	const QFontMetricsF fm(smallFont(font()));
	QFont bold(font());
	bold.setWeight(QFont::DemiBold);
	const QFontMetricsF bm(bold);

	g.bed=QRectF(rect()).adjusted(1.5,1.5,-1.5,-1.5);
	const QRectF inner=g.bed.adjusted(BED_PADDING,BED_PADDING,-BED_PADDING,-BED_PADDING);

	double namesWidth=fm.horizontalAdvance("dBFS");
	for(unsigned t=0;t<m_channels.size();t++)
		namesWidth=max(namesWidth,fm.horizontalAdvance(channelName(t,m_channels.size())));
	const double readoutWidth=bm.horizontalAdvance(MINUS_SIGN+QString("88.8"))+4;
	const double axisHeight=fm.height()+7;

	// the scale and the channels, no taller than MAX_CHANNEL_HEIGHT each, centered vertically
	g.channelGap= m_channels.size()>4 ? 4 : 6;
	const unsigned n=max<size_t>(1,m_channels.size());
	const double maxBlock=axisHeight+2+n*MAX_CHANNEL_HEIGHT+(n-1)*g.channelGap;
	const double top= inner.height()>maxBlock ? inner.top()+(inner.height()-maxBlock)/2 : inner.top();
	const double bottom= inner.height()>maxBlock ? top+maxBlock : inner.bottom();

	g.names=QRectF(inner.left(),top+axisHeight+2,namesWidth,0);
	g.meterLeft=g.names.right()+8;
	const double knobArea= m_knobAreaWidth>0 ? m_knobAreaWidth+14 : 0; // with a divider
	g.readouts=QRectF(inner.right()-knobArea-readoutWidth,0,readoutWidth,0);
	g.meterRight=g.readouts.left()-10;
	g.axis=QRectF(g.meterLeft,top,g.meterRight-g.meterLeft,axisHeight);
	g.channels=QRectF(g.meterLeft,top+axisHeight+2,g.meterRight-g.meterLeft,bottom-(top+axisHeight+2));
	g.names.setBottom(g.channels.bottom());
	g.readouts.setTop(g.channels.top());
	g.readouts.setBottom(g.channels.bottom());
	return g;
}

double LevelMeters::xForDB(const Geometry &g,double dB) const
{
	const double f=std::clamp((dB-(m_topDB-SCALE_SPAN_DB))/SCALE_SPAN_DB,0.0,1.0);
	return g.meterLeft+f*(g.meterRight-g.meterLeft);
}

QSize LevelMeters::sizeHint() const
{
	const int n=max<int>(2,m_channels.size());
	const int axis=QFontMetrics(smallFont(font())).height()+9;
	return QSize(500,(int)(2*BED_PADDING)+4+axis+n*20+(n-1)*(n>4 ? 4 : 6));
}

QSize LevelMeters::minimumSizeHint() const
{
	const int n=max<int>(1,m_channels.size());
	const int axis=QFontMetrics(smallFont(font())).height()+9;
	return QSize(240+3*50,max((int)(2*BED_PADDING)+4+axis+n*6+(n-1)*2,(int)(2*BED_PADDING)+4+knobsMinimumHeight()));
}


// --- painting ------------------------------------------------------------------

void LevelMeters::paintEvent(QPaintEvent * /*e*/)
{
	const Geometry g=geometry();
	const double bottomDB=m_topDB-SCALE_SPAN_DB;

	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing);

	// the panel
	{
		QLinearGradient bg(0,g.bed.top(),0,g.bed.bottom());
		bg.setColorAt(0,BED_TOP);
		bg.setColorAt(1,BED_BOTTOM);
		p.setPen(QPen(BED_EDGE,1));
		p.setBrush(bg);
		p.drawRoundedRect(g.bed,8,8);
	}

	if(m_knobAreaWidth>0)
	{
		const double x=std::round(g.bed.right()-BED_PADDING-m_knobAreaWidth-7)+0.5;
		p.setPen(QPen(BED_EDGE,1));
		p.drawLine(QPointF(x,g.bed.top()+BED_PADDING),QPointF(x,g.bed.bottom()-BED_PADDING));
	}

	const QFont small=smallFont(font());
	const QFontMetricsF fm(small);
	p.setFont(small);

	// headings
	p.setPen(NAME_TEXT);
	p.drawText(QRectF(g.names.left(),g.axis.top(),g.names.width()+40,g.axis.height()),Qt::AlignLeft|Qt::AlignBottom,"dBFS");
	p.drawText(QRectF(g.readouts.left()-20,g.axis.top(),g.readouts.width()+20,g.axis.height()),Qt::AlignRight|Qt::AlignBottom,"max");

	// the scale: a tick every 3 dB (6 if too close), labels as often as they fit
	const double width=g.meterRight-g.meterLeft;
	if(width<=0)
		return;
	const double pixelsPerDB=width/SCALE_SPAN_DB;
	const int tickStep= pixelsPerDB*3<6 ? 6 : 3;
	const double labelWidth=fm.horizontalAdvance(MINUS_SIGN+QString("60"))+16;
	int labelStep=30;
	for(int s : {3,6,12,18,24,30})
		if(s%tickStep==0 && s*pixelsPerDB>=labelWidth)
		{
			labelStep=s;
			break;
		}

	vector<pair<double,bool>> ticks; // x, and whether it's labelled
	for(int dB=0;dB<=SCALE_SPAN_DB;dB+=tickStep)
	{
		const double level=m_topDB-dB;
		const double x=xForDB(g,level);
		const bool labelled=(dB%labelStep)==0;
		ticks.push_back({x,labelled});
		p.setPen(QPen(labelled ? MAJOR_TICK : MINOR_TICK,1));
		p.drawLine(QPointF(std::round(x)+0.5,g.axis.bottom()-(labelled ? 6 : 3)),QPointF(std::round(x)+0.5,g.axis.bottom()));
		if(labelled)
		{
			const long rounded=std::lround(level);
			const QString text= rounded==0 ? QString("0") : (rounded<0 ? QString(MINUS_SIGN) : QString("+"))+QString::number(std::labs(rounded));
			const double tw=fm.horizontalAdvance(text);
			double tx=x-tw/2;
			if(dB==0)
				tx=x-tw; // the top end's label sits left of its tick, within the meter
			else if(x-tw/2<g.meterLeft)
				tx=x;
			p.setPen(SCALE_TEXT);
			p.drawText(QPointF(tx,g.axis.top()+fm.ascent()),text);
		}
	}

	// the channels
	const unsigned n=m_channels.size();
	const double channelHeight= n>0 ? (g.channels.height()-g.channelGap*(n-1))/n : 0;
	QLinearGradient levelColors(g.meterLeft,0,g.meterRight,0);
	for(int i=0;i<=30;i++)
		levelColors.setColorAt(i/30.0,colorAtDB(bottomDB+SCALE_SPAN_DB*i/30.0));

	QFont bold(font());
	bold.setWeight(QFont::DemiBold);

	for(unsigned t=0;t<n;t++)
	{
		const Channel &c=m_channels[t];
		const QRectF r(g.meterLeft,g.channels.top()+t*(channelHeight+g.channelGap),width,max(1.0,channelHeight));

		// its name and max readout
		p.setFont(small);
		p.setPen(NAME_TEXT);
		p.drawText(QRectF(g.names.left(),r.top(),g.names.width(),r.height()),Qt::AlignLeft|Qt::AlignVCenter,channelName(t,n));
		const double maxDB=toDB(c.grandMaxPeakLevel);
		p.setFont(bold);
		p.setPen(maxDB>0 ? CLIP_TEXT : READOUT_TEXT);
		p.drawText(QRectF(g.readouts.left()-20,r.top(),g.readouts.width()+20,r.height()),Qt::AlignRight|Qt::AlignVCenter,formatDB(maxDB));

		// a sunken channel showing the colors faintly where unlit
		QPainterPath shape;
		shape.addRoundedRect(r,3.5,3.5);
		p.save();
		p.setClipPath(shape);
		p.fillRect(r,levelColors);

		if(gLevelMetersEnabled)
		{ // the RMS level lights the full height
			p.fillRect(QRectF(QPointF(xForDB(g,c.RMSdB),r.top()),r.bottomRight()),QColor(9,10,12,220));

			// the peak level is a centered bar half as high, drawn see-through on top, so it shows whether it is past
			// the RMS level (the colors at half strength) or short of it (a lighter band within the RMS fill)
			const QRectF bar(QPointF(r.left(),r.top()+r.height()/4),QPointF(xForDB(g,c.peakdB),r.bottom()-r.height()/4));
			p.setOpacity(0.5);
			p.fillRect(bar,levelColors);
			p.setOpacity(1);
			p.fillRect(bar,QColor(255,255,255,40));
		}
		else
			p.fillRect(r,QColor(9,10,12,220));

		// a dark line at each tick, like segments
		for(auto [x,labelled] : ticks)
			p.fillRect(QRectF(std::round(x),r.top(),1,r.height()),QColor(0,0,0,labelled ? 140 : 76));

		// gloss and shading
		QLinearGradient gloss(0,r.top(),0,r.bottom());
		gloss.setColorAt(0,QColor(255,255,255,33));
		gloss.setColorAt(0.45,QColor(255,255,255,0));
		gloss.setColorAt(1,QColor(0,0,0,72));
		p.fillRect(r,gloss);

		// the held peak, glowing
		if(gLevelMetersEnabled && c.holddB>bottomDB)
		{
			const double x=xForDB(g,c.holddB);
			const QColor hc=colorAtDB(c.holddB);
			QColor glow(hc);
			glow.setAlpha(90);
			p.fillRect(QRectF(x-3,r.top(),6,r.height()),glow);
			p.fillRect(QRectF(x-1,r.top(),2,r.height()),hc.lighter(135));
		}
		p.restore();

		// a dark edge and an inner shadow along the top make it look sunken
		p.setBrush(Qt::NoBrush);
		p.setPen(QPen(QColor(7,8,10),1));
		p.drawPath(shape);
		p.setPen(QPen(QColor(0,0,0,150),1));
		p.drawLine(QPointF(r.left()+3,r.top()+1.5),QPointF(r.right()-3,r.top()+1.5));
	}

	// the level under the mouse
	if(m_hoverX && n>0)
	{
		const double x=std::clamp(*m_hoverX,g.meterLeft,g.meterRight);
		const double dB=bottomDB+(x-g.meterLeft)/width*SCALE_SPAN_DB;
		QPen dash(QColor(242,246,250),1,Qt::DashLine);
		p.setPen(QPen(QColor(0,0,0,160),3));
		p.drawLine(QPointF(std::round(x)+0.5,g.axis.bottom()),QPointF(std::round(x)+0.5,g.channels.bottom()));
		p.setPen(dash);
		p.drawLine(QPointF(std::round(x)+0.5,g.axis.bottom()),QPointF(std::round(x)+0.5,g.channels.bottom()));

		QString text= std::fabs(dB)<0.05 ? QString("0.0") : (dB<0 ? QString(MINUS_SIGN) : QString("+"))+QString::number(std::fabs(dB),'f',1);
		text+=" dBFS";
		QFont bf(small);
		bf.setWeight(QFont::DemiBold);
		const QFontMetricsF bfm(bf);
		const double tw=bfm.horizontalAdvance(text)+12;
		double bx=x-tw/2;
		bx=std::clamp(bx,g.bed.left()+2,g.bed.right()-2-tw);
		const QRectF bubble(bx,g.axis.top()-1,tw,bfm.height()+2);
		p.setPen(Qt::NoPen);
		p.setBrush(QColor(242,246,250));
		p.drawRoundedRect(bubble,4,4);
		p.setFont(bf);
		p.setPen(QColor(15,17,19));
		p.drawText(bubble,Qt::AlignCenter,text);
	}
}


// --- the mouse -----------------------------------------------------------------

void LevelMeters::mouseMoveEvent(QMouseEvent *e)
{
	const Geometry g=geometry();
	const QPointF pos=e->position();
	const bool overMeters=pos.x()>=g.meterLeft-2 && pos.x()<=g.meterRight+2 && pos.y()>=g.axis.top() && pos.y()<=g.channels.bottom();
	const bool overReadouts=pos.x()>=g.readouts.left()-10 && pos.y()>=g.axis.top() && pos.y()<=g.channels.bottom();
	setCursor(overReadouts ? Qt::PointingHandCursor : overMeters ? Qt::CrossCursor : Qt::ArrowCursor);
	setToolTip(overReadouts ? tr("The highest peak level of each channel; click to reset them") : QString());

	std::optional<double> hover;
	if(overMeters)
		hover=pos.x();
	if(hover!=m_hoverX)
	{
		m_hoverX=hover;
		update();
	}
	QWidget::mouseMoveEvent(e);
}

void LevelMeters::leaveEvent(QEvent *e)
{
	if(m_hoverX)
	{
		m_hoverX.reset();
		update();
	}
	QWidget::leaveEvent(e);
}

void LevelMeters::mouseReleaseEvent(QMouseEvent *e)
{
	const Geometry g=geometry();
	if(e->button()==Qt::LeftButton && e->position().x()>=g.readouts.left()-10)
		resetGrandMaxPeakLevels();
	QWidget::mouseReleaseEvent(e);
}


// --- the sound player's and recorder's meters -----------------------------------

PlaybackLevelMeters::PlaybackLevelMeters(QWidget *parent) :
	LevelMeters(parent,true),
	m_soundPlayer(nullptr)
{
}

PlaybackLevelMeters::~PlaybackLevelMeters()
{
}

void PlaybackLevelMeters::setSoundPlayer(ASoundPlayer *soundPlayer)
{
	m_soundPlayer=soundPlayer;
	if(m_soundPlayer)
	{
		initialize(m_soundPlayer->devices[0].channelCount,false);
		QTimer::singleShot(1500,this,[this]{ // once the window is laid out
			if(isVisible())
				showKnobTipOnce();
		});
	}
	else
		initialize(0,true);
}

void PlaybackLevelMeters::RMSWindowTimeChanged()
{
	if(m_soundPlayer)
		m_soundPlayer->setRMSWindowTime(gMeterRMSWindowTime);
}

void PlaybackLevelMeters::updateMeters()
{
	if(m_soundPlayer && m_soundPlayer->isInitialized())
	{
		for(unsigned t=0;t<m_soundPlayer->devices[0].channelCount;t++)
			setLevel(t,m_soundPlayer->getRMSLevel(t),m_soundPlayer->getPeakLevel(t));
	}
}


RecordLevelMeters::RecordLevelMeters(QWidget *parent) :
	LevelMeters(parent,false), // the recorder measures peaks only
	m_soundRecorder(nullptr)
{
}

RecordLevelMeters::~RecordLevelMeters()
{
}

void RecordLevelMeters::setSoundRecorder(ASoundRecorder *soundRecorder)
{
	m_soundRecorder=soundRecorder;
	if(m_soundRecorder)
		initialize(m_soundRecorder->getChannelCount(),false);
	else
		initialize(0,true);
}

void RecordLevelMeters::updateMeters()
{
	if(m_soundRecorder)
	{
		// the recorder measures peaks only
		for(unsigned t=0;t<m_soundRecorder->getChannelCount();t++)
		{
			const sample_t peak=(sample_t)m_soundRecorder->getAndResetLastPeakValue(t);
			setLevel(t,peak,peak);
		}
	}
}

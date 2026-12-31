#include "StereoPhaseMeters.h"

#include <cmath>
#include <numbers>
#include <algorithm>

#include <QPainter>
#include <QPainterPath>
#include <QMouseEvent>
#include <QTimerEvent>
#include <QImage>

#include "Knob.h"
#include "MeterStyle.h"
#include "UiSignals.h"
#include "settings.h"

#include "../backend/ASoundPlayer.h"
#include "../backend/settings.h"

using namespace MeterStyle;

static constexpr double DEFAULT_FADE_SECONDS=0.5;
static constexpr double SCALE_MIN_DB=-48,SCALE_MAX_DB=12,SCALE_STEP_DB=6;
static constexpr double SQUARE_GAP=10;
static constexpr int RING_COUNT=4; // the outer ring and one every 6 dB inside it
static constexpr float POINT_BRIGHTNESS=0.25f; // what a point adds to its pixel (several in the same place add up)
static const QColor TRACE(120,240,150);

static QString formatTenthsDB(double dB)
{
	if(!std::isfinite(dB))
		return MINUS_SIGN+QString(QChar(0x221E)); // -infinity
	if(std::fabs(dB)<0.05)
		return "0.0";
	return (dB<0 ? QString(MINUS_SIGN) : QString("+"))+QString::number(std::fabs(dB),'f',1);
}


StereoPhaseMeters::StereoPhaseMeters(QWidget *parent) :
	QWidget(parent)
{
	setSizePolicy(QSizePolicy::Preferred,QSizePolicy::Expanding);
	setMouseTracking(true); // for the direction under the mouse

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
	m_scaleKnob->setToolTip(tr("Moves the outer ring's level, e.g. down to see a quiet sound larger"));
	connect(m_scaleKnob,&Knob::valueChanged,this,[this](double v){
		m_topDB=v;
		for(vector<float> &b : m_brightness)
			std::fill(b.begin(),b.end(),0.0f); // what's there was drawn at another size
		update();
	});

	m_fadeKnob=newKnob(tr("Fade"),"s",0.1,5,0,DEFAULT_FADE_SECONDS);
	m_fadeKnob->setLogarithmic(true);
	m_fadeKnob->setToolTip(tr("How long what's drawn takes to fade"));
	connect(m_fadeKnob,&Knob::valueEdited,this,[](double v){
		gStereoPhaseMeterFadeTime=(unsigned)std::lround(v*1000);
		saveSettingsNow();
	});

	showSettingsOnKnobs();
	connect(UiSignals::get(),&UiSignals::resetLayout,this,&StereoPhaseMeters::resetKnobs);
}

StereoPhaseMeters::~StereoPhaseMeters()
{
}

vector<Knob *> StereoPhaseMeters::knobs() const
{
	return {m_scaleKnob,m_fadeKnob};
}

void StereoPhaseMeters::showSettingsOnKnobs()
{
	m_fadeKnob->setValue(gStereoPhaseMeterFadeTime/1000.0);
}

void StereoPhaseMeters::resetKnobs()
{
	gStereoPhaseMeterFadeTime=(unsigned)std::lround(DEFAULT_FADE_SECONDS*1000);
	saveSettingsNow();
	showSettingsOnKnobs();
	m_scaleKnob->setValue(0);
}

void StereoPhaseMeters::setSoundPlayer(ASoundPlayer *soundPlayer)
{
	m_soundPlayer=soundPlayer;

	if(m_timerId>=0)
		killTimer(m_timerId);
	m_timerId=-1;
	m_channelCount=0;
	m_brightness.clear();

	if(m_soundPlayer)
	{
		showSettingsOnKnobs(); // the settings have been read by now (this widget is made before they are)
		m_channelCount=m_soundPlayer->devices[0].channelCount; // ??? only device zero
		m_sampling.resize((size_t)max(1u,m_soundPlayer->devices[0].sampleRate/4)*max(1u,m_channelCount)); // as much as the player keeps
		m_sinceLastUpdate.start();
		m_timerId=startTimer(gMeterUpdateTime);
	}
	updateGeometry();
	update();
}

unsigned StereoPhaseMeters::pairCount() const
{
	return m_channelCount/2;
}

QString StereoPhaseMeters::channelName(unsigned channel) const
{
	if(m_channelCount==2)
		return channel==0 ? "L" : "R";
	return QString::number(channel+1);
}


// --- layout --------------------------------------------------------------------

int StereoPhaseMeters::sideFor(int height) const
{
	return max(MIN_SIDE,(int)std::floor(height-3-2*BED_PADDING));
}

vector<QRectF> StereoPhaseMeters::squares() const
{
	const QRectF inner=QRectF(rect()).adjusted(1.5+BED_PADDING,1.5+BED_PADDING,-1.5-BED_PADDING,-1.5-BED_PADDING);
	const double knobArea= m_knobAreaWidth>0 ? m_knobAreaWidth+14 : 0; // with a divider
	const unsigned n=max(1u,pairCount());
	const double side=std::floor(min(inner.height(),(inner.width()-knobArea-(n-1)*SQUARE_GAP)/n));
	vector<QRectF> v;
	if(side<20)
		return v;
	const double top=std::round(inner.top()+(inner.height()-side)/2);
	for(unsigned t=0;t<n;t++)
		v.push_back(QRectF(std::round(inner.left()+t*(side+SQUARE_GAP)),top,side,side));
	return v;
}

void StereoPhaseMeters::resizeEvent(QResizeEvent *e)
{
	QWidget::resizeEvent(e);
	const QRectF inner=QRectF(rect()).adjusted(1.5+BED_PADDING,1.5+BED_PADDING,-1.5-BED_PADDING,-1.5-BED_PADDING);
	const double oldKnobAreaWidth=m_knobAreaWidth;
	m_knobAreaWidth=MeterStyle::layoutKnobs(knobs(),inner);
	if(e->oldSize().height()!=height() || oldKnobAreaWidth!=m_knobAreaWidth)
		updateGeometry(); // the width that keeps the squares square changed
}

QSize StereoPhaseMeters::sizeHint() const
{
	const unsigned n=max(1u,pairCount());
	const int side=sideFor(height());
	const double knobArea=(m_knobAreaWidth>0 ? m_knobAreaWidth : 56)+14;
	return QSize((int)std::ceil(3+2*BED_PADDING+n*side+(n-1)*SQUARE_GAP+knobArea),MIN_SIDE+3+(int)(2*BED_PADDING));
}

QSize StereoPhaseMeters::minimumSizeHint() const
{
	int knobsWidth=0;
	for(Knob *k : knobs())
	{
		const int d=k->knobDiameter();
		k->setKnobDiameter(36);
		knobsWidth=max(knobsWidth,k->sizeHint().width());
		k->setKnobDiameter(d);
	}
	const unsigned n=max(1u,pairCount());
	return QSize((int)std::ceil(3+2*BED_PADDING+n*MIN_SIDE+(n-1)*SQUARE_GAP+14+knobsWidth),MIN_SIDE+3+(int)(2*BED_PADDING));
}


// --- plotting ------------------------------------------------------------------

void StereoPhaseMeters::timerEvent(QTimerEvent *e)
{
	if(e->timerId()!=m_timerId)
	{
		QWidget::timerEvent(e);
		return;
	}

	const double seconds=m_sinceLastUpdate.restart()/1000.0;
	if(!gStereoPhaseMetersEnabled || !m_soundPlayer || !m_soundPlayer->isInitialized() || pairCount()==0)
		return;

	const vector<QRectF> sq=squares();
	if(sq.empty())
		return;
	const int side=(int)sq[0].width();
	if(side!=m_brightnessSide || m_brightness.size()!=pairCount())
	{
		m_brightnessSide=side;
		m_brightness.assign(pairCount(),vector<float>((size_t)side*side,0.0f));
	}

	// what's there fades: to a tenth in the fade time
	const double fade=gStereoPhaseMeterFadeTime/1000.0;
	const float keep= fade>0 ? (float)pow(0.1,seconds/fade) : 0.0f;
	for(vector<float> &b : m_brightness)
		for(float &v : b)
			v= v*keep<0.004f ? 0.0f : v*keep;

	// then every frame played since the last time is a point: up by mid (the channels' sum), right by side (their difference)
	const size_t frames=m_soundPlayer->getSamplingForStereoPhaseMeters(m_sampling.data(),m_sampling.size());
	const double half=side/2.0;
	const double scale=pow(10.0,-m_topDB/20)*half/MAX_SAMPLE;
	for(unsigned pair=0;pair<pairCount();pair++)
	{
		vector<float> &b=m_brightness[pair];
		const sample_t *frame=m_sampling.data();
		for(size_t t=0;t<frames;t++,frame+=m_channelCount)
		{
			const double L=frame[pair*2],R=frame[pair*2+1];
			const double M=(L+R)/2,S=(R-L)/2;
			const double x=half+S*scale,y=half-M*scale;
			if(x>=0 && x<side && y>=0 && y<side)
			{
				float &v=b[(size_t)y*side+(size_t)x];
				v=min(1.0f,v+POINT_BRIGHTNESS);
			}
		}
	}
	update();
}


// --- painting ------------------------------------------------------------------

void StereoPhaseMeters::paintEvent(QPaintEvent * /*e*/)
{
	const QRectF bed=QRectF(rect()).adjusted(1.5,1.5,-1.5,-1.5);

	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing);
	paintBed(p,bed);
	if(m_knobAreaWidth>0)
	{
		const double x=std::round(bed.right()-BED_PADDING-m_knobAreaWidth-7)+0.5;
		p.setPen(QPen(BED_EDGE,1));
		p.drawLine(QPointF(x,bed.top()+BED_PADDING),QPointF(x,bed.bottom()-BED_PADDING));
	}

	const QFont small=smallFont(font());
	const QFontMetricsF fm(small);
	QFont bold(small);
	bold.setWeight(QFont::DemiBold);

	const vector<QRectF> sq=squares();
	QString why;
	if(!gStereoPhaseMetersEnabled)
		why=tr("The stereo phase meters are turned off");
	else if(m_soundPlayer && pairCount()==0)
		why=tr("The stereo phase meter needs two channels");

	for(size_t pair=0;pair<sq.size();pair++)
	{
		const QRectF &r=sq[pair];
		const QPointF c=r.center();
		const double half=r.width()/2;

		QPainterPath shape;
		shape.addRoundedRect(r,3.5,3.5);
		p.save();
		p.setClipPath(shape);
		p.fillRect(r,QColor(12,14,16));

		// rings: the outer one at m_topDB, then every 6 dB in (each half as far out)
		p.setBrush(Qt::NoBrush);
		for(int i=0;i<RING_COUNT;i++)
		{
			const double radius=half*pow(0.5,i);
			p.setPen(QPen(QColor(255,255,255,i==0 ? 85 : 48),1));
			p.drawEllipse(c,radius-0.5,radius-0.5);
		}

		// axes: L and R on the diagonals, the middle (centered sounds) vertical, out of phase horizontal
		p.setPen(QPen(QColor(255,255,255,70),1));
		p.drawLine(r.topLeft(),r.bottomRight());
		p.drawLine(r.topRight(),r.bottomLeft());
		p.setPen(QPen(QColor(255,255,255,42),1));
		p.drawLine(QPointF(r.left(),c.y()),QPointF(r.right(),c.y()));
		p.setPen(QPen(QColor(255,255,255,105),1));
		p.drawLine(QPointF(c.x(),r.top()),QPointF(c.x(),r.bottom()));

		// the ring levels, along the horizontal axis, where they fit
		p.setFont(small);
		for(int i=0;i<RING_COUNT;i++)
		{
			const double radius=half*pow(0.5,i);
			const QString text=formatWholeDB(m_topDB-6*i);
			const double w=fm.horizontalAdvance(text);
			if(i>0 && radius/2<w+6)
				break;
			p.setPen(SCALE_TEXT);
			p.drawText(QPointF(c.x()+radius-w-4,c.y()+2+fm.ascent()),text);
		}

		// what's been played
		if(pair<m_brightness.size() && m_brightnessSide==(int)r.width())
		{
			const int side=m_brightnessSide;
			QImage image(side,side,QImage::Format_ARGB32_Premultiplied);
			const vector<float> &b=m_brightness[pair];
			for(int y=0;y<side;y++)
			{
				QRgb *line=(QRgb *)image.scanLine(y);
				for(int x=0;x<side;x++)
				{
					const float v=b[(size_t)y*side+x];
					if(v<=0)
						line[x]=0;
					else
					{
						const float a=sqrtf(v); // so faint trails show
						line[x]=qRgba((int)(TRACE.red()*a),(int)(TRACE.green()*a),(int)(TRACE.blue()*a),(int)(255*a));
					}
				}
			}
			p.drawImage(r.topLeft(),image);
		}

		// channel names at the ends of their diagonals
		p.setFont(bold);
		p.setPen(NAME_TEXT);
		const double d=half*0.84;
		const QSizeF box(fm.height()*2,fm.height());
		p.drawText(QRectF(QPointF(c.x()-d-box.width()/2,c.y()-d-box.height()/2),box),Qt::AlignCenter,channelName(pair*2));
		p.drawText(QRectF(QPointF(c.x()+d-box.width()/2,c.y()-d-box.height()/2),box),Qt::AlignCenter,channelName(pair*2+1));
		p.restore();

		// a dark edge makes it look sunken
		p.setBrush(Qt::NoBrush);
		p.setPen(QPen(QColor(7,8,10),1));
		p.drawPath(shape);
		p.setPen(QPen(QColor(0,0,0,150),1));
		p.drawLine(QPointF(r.left()+3,r.top()+1.5),QPointF(r.right()-3,r.top()+1.5));

		// the direction under the mouse
		if(m_hover && r.contains(*m_hover))
		{
			double S=(m_hover->x()-c.x())/half,M=(c.y()-m_hover->y())/half;
			const double radius=hypot(S,M);
			if(M<0)
			{ // (the lower half mirrors the upper)
				M=-M;
				S=-S;
			}
			if(radius>0)
			{
				// a line through the middle, both ways
				const QPointF dir(S/radius*half,-M/radius*half);
				p.save();
				p.setClipPath(shape);
				p.setPen(QPen(QColor(0,0,0,160),3));
				p.drawLine(c-dir,c+dir);
				p.setPen(QPen(QColor(242,246,250),1,Qt::DashLine));
				p.drawLine(c-dir,c+dir);
				p.restore();
			}

			const double degrees=atan2(S,M)*180/std::numbers::pi; // 0 is up, negative is toward the left channel
			const double angle=std::fabs(degrees);
			const QString left=channelName(pair*2),right=channelName(pair*2+1);
			QString direction;
			if(angle<0.5)
				direction=tr("centered");
			else
			{
				direction=QString("%1\u00B0 %2").arg(std::lround(angle)).arg(degrees<0 ? left : right)+"  \u00B7  ";
				if(angle<44.5)
				{
					const double L=M-S,R=M+S;
					const double difference=20*log10(L/R);
					direction+=(difference>0 ? left : right)+" +"+QString::number(std::fabs(difference),'f',1)+" dB";
				}
				else if(angle<=45.5)
					direction+=tr("%1 only").arg(degrees<0 ? left : right);
				else
					direction+=tr("out of phase");
			}
			const QString level=formatTenthsDB(20*log10(radius)+m_topDB)+" dB";
			paintBubble(p,direction+"\n"+level,small,m_hover->x(),r.top()+4,r.left()+2,r.right()-2);
		}
	}

	if(!why.isEmpty())
	{
		p.setFont(small);
		p.setPen(NAME_TEXT);
		const QRectF area= sq.empty() ? bed : sq[0];
		p.drawText(area.adjusted(8,8,-8,-8),Qt::AlignCenter|Qt::TextWordWrap,why);
	}
}

void StereoPhaseMeters::mouseMoveEvent(QMouseEvent *e)
{
	m_hover=e->position();
	update();
	QWidget::mouseMoveEvent(e);
}

void StereoPhaseMeters::leaveEvent(QEvent *e)
{
	m_hover.reset();
	update();
	QWidget::leaveEvent(e);
}

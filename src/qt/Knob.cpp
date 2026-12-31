#include "Knob.h"

#include <cmath>
#include <algorithm>

#include <QPainter>
#include <QPainterPath>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QKeyEvent>
#include <QToolTip>
#include <QRadialGradient>

static constexpr double KNOB_TOP_MARGIN=3; // room for the origin's tick above the ring
static constexpr double KNOB_START_ANGLE=135; // degrees clockwise from 3 o'clock, where the minimum is
static constexpr double KNOB_SWEEP=270;
static constexpr double DRAG_PIXELS=160; // dragging this far goes from one end of the range to the other
static constexpr double FINE_DRAG_PIXELS=700; // ... with Shift held
static constexpr double MIN_INSIDE_TEXT_PIXELS=9; // smaller than this, the value goes under the label
static const QChar MINUS_SIGN(0x2212);

Knob::Knob(QWidget *parent) :
	QWidget(parent)
{
	setFocusPolicy(Qt::StrongFocus);
	setCursor(Qt::SizeVerCursor);
	setSizePolicy(QSizePolicy::Fixed,QSizePolicy::Fixed);
}

Knob::~Knob()
{
}

void Knob::setRange(double minimum,double maximum)
{
	m_minimum=minimum;
	m_maximum=std::max(minimum,maximum);
	setValue(m_value);
	updateGeometry();
	update();
}

void Knob::setStep(double step)
{
	m_step=std::max(0.0,step);
	updateGeometry();
	update();
}

void Knob::setLogarithmic(bool logarithmic)
{
	m_logarithmic=logarithmic;
	update();
}

void Knob::setOrigin(std::optional<double> origin)
{
	m_origin=origin;
	update();
}

void Knob::setLabel(const QString &label)
{
	m_label=label;
	setAccessibleName(label);
	updateGeometry();
	update();
}

void Knob::setUnit(const QString &unit)
{
	m_unit=unit;
	updateGeometry();
	update();
}

void Knob::setShowPlusSign(bool showPlusSign)
{
	m_showPlusSign=showPlusSign;
	update();
}

void Knob::setValueFormatter(std::function<QString(double)> formatter)
{
	m_formatter=std::move(formatter);
	updateGeometry();
	update();
}

void Knob::setColorScheme(ColorScheme scheme)
{
	m_scheme=scheme;
	update();
}

void Knob::setKnobDiameter(int diameter)
{
	m_diameter=std::max(16,diameter);
	updateGeometry();
	update();
}

void Knob::setValue(double value)
{
	value=std::clamp(value,m_minimum,m_maximum);
	if(value==m_value)
		return;
	m_value=value;
	setAccessibleDescription(valueText()+" "+m_unit);
	update();
	Q_EMIT valueChanged(m_value);
}

void Knob::userSetValue(double value)
{
	const double old=m_value;
	setValue(value);
	showPopup();
	if(m_value!=old)
		Q_EMIT valueEdited(m_value);
}

QString Knob::valueText() const
{
	if(m_formatter)
		return m_formatter(m_value);

	const double v=m_value;
	int decimals;
	if(m_step>0)
		decimals=std::max(0,(int)-std::floor(std::log10(m_step)+1e-9)); // as many as the step has: 0.1 -> 1
	else if(std::fabs(v)>=100)
		decimals=0;
	else if(std::fabs(v)>=10)
		decimals= std::fabs(v-std::round(v))<1e-9 ? 0 : 1;
	else
		decimals=1;

	QString s=QString::number(std::fabs(v),'f',decimals);
	if(QString::number(0.0,'f',decimals)==s)
		return s; // no sign on zero
	if(v<0)
		return MINUS_SIGN+s;
	if(m_showPlusSign)
		return "+"+s;
	return s;
}


// --- mapping between the value and its position around the ring ------------------

static double toFraction(double v,double a,double b,bool logarithmic)
{
	if(b<=a)
		return 0;
	if(logarithmic && a>0 && v>0)
		return std::log(v/a)/std::log(b/a);
	return (v-a)/(b-a);
}

static double fromFraction(double f,double a,double b,bool logarithmic)
{
	if(logarithmic && a>0 && b>0)
		return a*std::pow(b/a,f);
	return a+f*(b-a);
}

double Knob::toPosition(double v) const
{
	v=std::clamp(v,m_minimum,m_maximum);
	if(m_origin && *m_origin>m_minimum && *m_origin<m_maximum)
	{ // the origin is at the top: each side maps its own half
		if(v<=*m_origin)
			return 0.5*toFraction(v,m_minimum,*m_origin,m_logarithmic);
		return 0.5+0.5*toFraction(v,*m_origin,m_maximum,m_logarithmic);
	}
	return toFraction(v,m_minimum,m_maximum,m_logarithmic);
}

double Knob::fromPosition(double p) const
{
	p=std::clamp(p,0.0,1.0);
	double v;
	if(m_origin && *m_origin>m_minimum && *m_origin<m_maximum)
		v= p<=0.5 ? fromFraction(p/0.5,m_minimum,*m_origin,m_logarithmic) : fromFraction((p-0.5)/0.5,*m_origin,m_maximum,m_logarithmic);
	else
		v=fromFraction(p,m_minimum,m_maximum,m_logarithmic);

	if(m_step>0)
		v=std::round(v/m_step)*m_step;
	else if(m_logarithmic && v>0)
	{ // two significant digits, so dragging gives round numbers
		const double p10=std::pow(10.0,std::floor(std::log10(v))-1);
		v=std::round(v/p10)*p10;
	}
	return std::clamp(v,m_minimum,m_maximum);
}


// --- geometry ------------------------------------------------------------------

static QFont labelFont(const QFont &f)
{
	QFont l(f);
	if(l.pointSizeF()>0)
		l.setPointSizeF(l.pointSizeF()*0.9);
	return l;
}

int Knob::labelHeight() const
{
	return QFontMetrics(labelFont(font())).height();
}

QRectF Knob::knobRect() const
{
	return QRectF((width()-m_diameter)/2.0,KNOB_TOP_MARGIN,m_diameter,m_diameter);
}

QSize Knob::sizeHint() const
{
	const QFontMetrics fm(labelFont(font()));
	int w=m_diameter+6;
	if(!m_label.isEmpty())
		w=std::max(w,fm.horizontalAdvance(m_label)+2);
	int h=(int)std::ceil(KNOB_TOP_MARGIN)+m_diameter+2+(m_label.isEmpty() ? 0 : fm.height());
	if(!valueFitsInside())
	{ // the value goes under the label: make room for the widest it gets
		Knob *self=const_cast<Knob *>(this);
		const double v=m_value;
		int widest=0;
		for(double t : {m_minimum,m_maximum,m_defaultValue,v})
		{
			self->m_value=t;
			widest=std::max(widest,fm.horizontalAdvance(valueText()+" "+m_unit));
		}
		self->m_value=v;
		w=std::max(w,widest+2);
		h+=fm.height();
	}
	return QSize(w,h+1);
}

QSize Knob::minimumSizeHint() const
{
	return sizeHint();
}

bool Knob::valueFitsInside(double *valuePixelSize,double *unitPixelSize) const
{
	const double s=m_diameter;
	const double ringW=std::max(2.5,s*0.065);
	const double ringR=s/2-ringW/2-1;
	const double faceR=ringR-ringW/2-std::max(2.0,s*0.05);
	const double avail=faceR*2*0.74;

	// the largest size, up to a quarter of the knob, at which the value fits across the face
	QFont f(font());
	f.setPixelSize(100);
	f.setWeight(QFont::DemiBold);
	const double at100=std::max(1,QFontMetrics(f).horizontalAdvance(valueText()));
	const double valuePx=std::min(s*0.26,avail*100/at100);
	const double unitPx=std::max(7.5,std::min(valuePx*0.72,s*0.17));
	if(valuePixelSize)
		*valuePixelSize=valuePx;
	if(unitPixelSize)
		*unitPixelSize=unitPx;
	return valuePx>=MIN_INSIDE_TEXT_PIXELS && s>=38;
}


// --- painting ------------------------------------------------------------------

namespace {
struct KnobColors
{
	QColor track,arc,pointer,originMark,faceLight,faceMid,faceDark,faceEdge,value,unit,label;
};
}

void Knob::paintEvent(QPaintEvent * /*e*/)
{
	KnobColors c;
	if(m_scheme==MeterColors)
		c={QColor(44,50,56),QColor(94,200,240),QColor(234,246,255),QColor(125,136,148),
		   QColor(61,68,76),QColor(34,39,44),QColor(26,30,34),QColor(0,0,0,150),
		   QColor(241,246,250),QColor(159,176,191),QColor(179,188,198)};
	else
	{
		const QPalette &p=palette();
		const QColor button=p.color(QPalette::Button);
		c={p.color(QPalette::Mid),p.color(QPalette::Highlight),p.color(QPalette::ButtonText),p.color(QPalette::Dark),
		   button.lighter(112),button,button.darker(108),p.color(QPalette::Shadow),
		   p.color(QPalette::ButtonText),p.color(QPalette::PlaceholderText),p.color(QPalette::WindowText)};
		if(!isEnabled())
			c.arc=p.color(QPalette::Disabled,QPalette::Mid);
	}

	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing);

	const QRectF kr=knobRect();
	const double s=m_diameter;
	const QPointF center=kr.center();
	const double ringW=std::max(2.5,s*0.065);
	const double ringR=s/2-ringW/2-1;
	const double faceR=ringR-ringW/2-std::max(2.0,s*0.05);

	const auto pointAt=[&](double r,double degrees) {
		const double a=degrees*M_PI/180;
		return QPointF(center.x()+r*std::cos(a),center.y()+r*std::sin(a));
	};
	// QPainter's arcs go counter-clockwise from 3 o'clock; these angles go clockwise, as on screen
	const auto drawArc=[&](double r,double fromDegrees,double toDegrees) {
		const QRectF rect(center.x()-r,center.y()-r,2*r,2*r);
		p.drawArc(rect,(int)std::lround(-fromDegrees*16),(int)std::lround(-(toDegrees-fromDegrees)*16));
	};

	// the face, with a soft shadow
	p.setPen(Qt::NoPen);
	p.setBrush(QColor(0,0,0,m_scheme==MeterColors ? 110 : 40));
	p.drawEllipse(center+QPointF(0,1.2),faceR+0.6,faceR+0.6);
	QRadialGradient g(center+QPointF(-0.3*faceR,-0.44*faceR),faceR*1.5);
	g.setColorAt(0,c.faceLight);
	g.setColorAt(0.6,c.faceMid);
	g.setColorAt(1,c.faceDark);
	p.setBrush(g);
	p.setPen(QPen(c.faceEdge,m_scheme==MeterColors ? 0.6 : 0.8));
	p.drawEllipse(center,faceR,faceR);

	// the ring: the whole range, then lit from the origin to the value
	const double position=toPosition(m_value);
	const double originPosition= m_origin ? toPosition(*m_origin) : 0;
	const double valueAngle=KNOB_START_ANGLE+position*KNOB_SWEEP;
	const double originAngle=KNOB_START_ANGLE+originPosition*KNOB_SWEEP;
	p.setBrush(Qt::NoBrush);
	p.setPen(QPen(c.track,ringW,Qt::SolidLine,Qt::RoundCap));
	drawArc(ringR,KNOB_START_ANGLE,KNOB_START_ANGLE+KNOB_SWEEP);
	if(std::fabs(valueAngle-originAngle)>0.5)
	{
		p.setPen(QPen(c.arc,ringW,Qt::SolidLine,Qt::RoundCap));
		drawArc(ringR,std::min(originAngle,valueAngle),std::max(originAngle,valueAngle));
	}
	if(originPosition>0 && originPosition<1)
	{ // a tick just outside the ring marks the origin
		p.setPen(QPen(c.originMark,1.5,Qt::SolidLine,Qt::RoundCap));
		p.drawLine(pointAt(ringR+ringW/2+0.5,originAngle),pointAt(ringR+ringW/2+2.5,originAngle));
	}

	// the value, inside or under the label
	double valuePx=0,unitPx=0;
	const bool inside=valueFitsInside(&valuePx,&unitPx);

	// the marker: short when the value is inside, so it stays clear of it
	p.setPen(QPen(c.pointer,std::max(1.5,s*0.04),Qt::SolidLine,Qt::RoundCap));
	p.drawLine(pointAt(faceR*(inside ? 0.80 : 0.55),valueAngle),pointAt(faceR*0.97,valueAngle));

	if(hasFocus())
	{
		p.setPen(QPen(c.arc,1,Qt::DotLine));
		p.setBrush(Qt::NoBrush);
		p.drawEllipse(center,faceR-2,faceR-2);
	}

	const QString text=valueText();
	if(inside)
	{
		QFont vf(font());
		vf.setPixelSize(std::max(1,(int)std::floor(valuePx)));
		vf.setWeight(QFont::DemiBold);
		QFont uf(font());
		uf.setPixelSize(std::max(1,(int)std::round(unitPx)));
		const QFontMetricsF vm(vf),um(uf);
		const double vh=vm.ascent()+vm.descent()*0.3,uh=m_unit.isEmpty() ? 0 : um.ascent()+1;
		const double top=center.y()-(vh+uh)/2;
		p.setFont(vf);
		p.setPen(c.value);
		p.drawText(QPointF(center.x()-vm.horizontalAdvance(text)/2,top+vm.ascent()),text);
		if(!m_unit.isEmpty())
		{
			p.setFont(uf);
			p.setPen(c.unit);
			p.drawText(QPointF(center.x()-um.horizontalAdvance(m_unit)/2,top+vh+um.ascent()),m_unit);
		}
	}

	const QFont lf=labelFont(font());
	const QFontMetrics lm(lf);
	double y=kr.bottom()+2;
	if(!m_label.isEmpty())
	{
		p.setFont(lf);
		p.setPen(c.label);
		p.drawText(QRectF(0,y,width(),lm.height()),Qt::AlignHCenter|Qt::AlignTop,m_label);
		y+=lm.height();
	}
	if(!inside)
	{
		QFont bf(lf);
		bf.setWeight(QFont::DemiBold);
		p.setFont(bf);
		p.setPen(c.value);
		p.drawText(QRectF(0,y,width(),lm.height()),Qt::AlignHCenter|Qt::AlignTop,m_unit.isEmpty() ? text : text+" "+m_unit);
	}
}


// --- interaction ---------------------------------------------------------------

void Knob::showPopup()
{
	QString text=valueText();
	if(!m_unit.isEmpty())
		text+=" "+m_unit;
	if(!m_label.isEmpty())
		text=m_label+": "+text;
	const QRectF kr=knobRect();
	QToolTip::showText(mapToGlobal(QPoint((int)kr.right()+4,(int)kr.top())),text,this,QRect(),1500);
}

void Knob::mousePressEvent(QMouseEvent *e)
{
	if(e->button()==Qt::RightButton)
	{ // back to the default
		m_dragging=false;
		userSetValue(m_defaultValue);
		e->accept();
		return;
	}
	if(e->button()!=Qt::LeftButton)
	{
		QWidget::mousePressEvent(e);
		return;
	}
	m_dragging=true;
	m_dragStartY=e->position().y();
	m_dragStartPosition=toPosition(m_value);
	showPopup();
	e->accept();
}

void Knob::mouseMoveEvent(QMouseEvent *e)
{
	if(m_dragging && !(e->buttons()&Qt::LeftButton))
		m_dragging=false; // the release went elsewhere (e.g. a pointer grab): don't keep following the mouse
	if(!m_dragging)
	{
		QWidget::mouseMoveEvent(e);
		return;
	}
	const double pixels= (e->modifiers()&Qt::ShiftModifier) ? FINE_DRAG_PIXELS : DRAG_PIXELS;
	const double y=e->position().y();
	if(e->modifiers()&Qt::ShiftModifier)
	{ // restart from here, so pressing or releasing Shift mid-drag doesn't jump
		m_dragStartPosition=std::clamp(m_dragStartPosition+(m_dragStartY-y)/pixels,0.0,1.0);
		m_dragStartY=y;
		userSetValue(fromPosition(m_dragStartPosition));
	}
	else
		userSetValue(fromPosition(m_dragStartPosition+(m_dragStartY-y)/pixels));
	e->accept();
}

void Knob::mouseReleaseEvent(QMouseEvent *e)
{
	if(e->button()==Qt::LeftButton)
		m_dragging=false;
	QWidget::mouseReleaseEvent(e);
}

void Knob::mouseDoubleClickEvent(QMouseEvent *e)
{
	if(e->button()==Qt::LeftButton)
	{
		m_dragging=false;
		userSetValue(m_defaultValue);
		e->accept();
		return;
	}
	QWidget::mouseDoubleClickEvent(e);
}

void Knob::wheelEvent(QWheelEvent *e)
{
	// a notch is 120; a high-resolution wheel or touchpad sends it in pieces
	const QPoint angle=e->angleDelta();
	m_wheelRemainder+= angle.y()!=0 ? angle.y() : -angle.x();
	const int notches=m_wheelRemainder/120;
	m_wheelRemainder-=notches*120;
	if(notches!=0)
	{
		if(m_step>0)
			userSetValue(m_value+notches*m_step);
		else
			userSetValue(fromPosition(toPosition(m_value)+notches/30.0));
	}
	e->accept();
}

void Knob::keyPressEvent(QKeyEvent *e)
{
	int steps=0;
	switch(e->key())
	{
	case Qt::Key_Up: case Qt::Key_Right: steps=1; break;
	case Qt::Key_Down: case Qt::Key_Left: steps=-1; break;
	case Qt::Key_Home: userSetValue(m_minimum); return;
	case Qt::Key_End: userSetValue(m_maximum); return;
	default:
		QWidget::keyPressEvent(e);
		return;
	}
	if(m_step>0)
		userSetValue(m_value+steps*m_step);
	else
		userSetValue(fromPosition(toPosition(m_value)+steps/30.0));
}

#include "MeterStyle.h"

#include <cmath>
#include <algorithm>

#include <QPainter>
#include <QLinearGradient>
#include <QFontMetricsF>

#include "Knob.h"

namespace MeterStyle
{

static const struct { double dB; QColor color; } COLOR_ZONES[]={
	{-60,QColor(31,140,64)},
	{-24,QColor(60,207,78)},
	{-15,QColor(168,210,58)},
	{-9,QColor(232,196,52)},
	{-4,QColor(240,138,44)},
	{-1,QColor(239,59,51)},
	{0,QColor(239,59,51)}
};

QColor colorAtDB(double dB)
{
	const size_t n=sizeof(COLOR_ZONES)/sizeof(*COLOR_ZONES);
	if(!(dB>COLOR_ZONES[0].dB)) // (and NaN)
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

QString formatWholeDB(double dB)
{
	const long rounded=std::lround(dB);
	if(rounded==0)
		return "0";
	return (rounded<0 ? QString(MINUS_SIGN) : QString("+"))+QString::number(std::labs(rounded));
}

QFont smallFont(const QFont &f)
{
	QFont s(f);
	if(s.pointSizeF()>0)
		s.setPointSizeF(s.pointSizeF()*0.9);
	return s;
}

void paintBed(QPainter &p,const QRectF &bed)
{
	QLinearGradient bg(0,bed.top(),0,bed.bottom());
	bg.setColorAt(0,BED_TOP);
	bg.setColorAt(1,BED_BOTTOM);
	p.setPen(QPen(BED_EDGE,1));
	p.setBrush(bg);
	p.drawRoundedRect(bed,8,8);
}

void paintBubble(QPainter &p,const QString &text,const QFont &font,double x,double top,double left,double right)
{
	QFont bf(font);
	bf.setWeight(QFont::DemiBold);
	const QFontMetricsF fm(bf);
	const QSizeF size=fm.boundingRect(QRectF(0,0,10000,10000),Qt::AlignCenter,text).size(); // (it may have several lines)
	const double w=size.width()+12;
	const double bx=std::clamp(x-w/2,left,max(left,right-w));
	const QRectF bubble(bx,top,w,size.height()+2);
	p.save();
	p.setPen(Qt::NoPen);
	p.setBrush(QColor(242,246,250));
	p.drawRoundedRect(bubble,4,4);
	p.setFont(bf);
	p.setPen(QColor(15,17,19));
	p.drawText(bubble,Qt::AlignCenter,text);
	p.restore();
}

double layoutKnobs(const vector<Knob *> &ks,const QRectF &inner)
{
	if(ks.empty())
		return 0;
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
			return widest;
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
	int total=0;
	for(Knob *k : ks)
	{
		k->setKnobDiameter(diameter);
		total+=k->sizeHint().width();
	}
	total+=KNOB_GAP*(ks.size()-1);
	double x=inner.right()-total;
	for(Knob *k : ks)
	{
		const QSize s=k->sizeHint();
		k->setGeometry((int)std::round(x),(int)std::round(inner.top()+(available-s.height())/2),s.width(),s.height());
		x+=s.width()+KNOB_GAP;
	}
	return total;
}

int knobsMinimumHeight(const vector<Knob *> &ks)
{
	int tallest=0;
	for(Knob *k : ks)
	{
		const int d=k->knobDiameter();
		k->setKnobDiameter(28);
		tallest=max(tallest,k->sizeHint().height());
		k->setKnobDiameter(d);
	}
	return tallest;
}

} // namespace MeterStyle

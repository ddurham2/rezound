#ifndef MeterStyle_H__
#define MeterStyle_H__

#include "../../config/common.h"

#include <vector>
using namespace std;

#include <QColor>
#include <QFont>
#include <QRectF>
#include <QString>

class QPainter;
class Knob;

/*
 * What the level meters and the frequency analyzer share, so they look alike: the dark panel, the colors levels are
 * drawn in (set in dB), the text colors, the bubble that shows the value under the mouse, and the layout of the knobs
 * on the right.
 */
namespace MeterStyle
{
	inline const QChar MINUS_SIGN(0x2212);

	inline const QColor BED_TOP(29,33,37),BED_BOTTOM(21,24,27),BED_EDGE(42,48,55);
	inline const QColor SCALE_TEXT(179,188,198),NAME_TEXT(154,164,175),READOUT_TEXT(227,233,239),CLIP_TEXT(255,90,79);
	inline const QColor MAJOR_TICK(170,180,191),MINOR_TICK(93,102,112);

	inline constexpr double BED_PADDING=8;
	inline constexpr int KNOB_GAP=6;

	// the meters' colors, from dark green (-60 dB and below) through yellow to red (0 dB and above)
	QColor colorAtDB(double dB);

	// a whole number of dB with a real minus sign, or a + above 0: "-12", "0", "+6"
	QString formatWholeDB(double dB);

	// the font for scales and names: a little smaller than f
	QFont smallFont(const QFont &f);

	// the rounded dark panel
	void paintBed(QPainter &p,const QRectF &bed);

	// a light, rounded bubble holding text (of one line or more), centered on x (kept within [left,right]) with its top at top
	void paintBubble(QPainter &p,const QString &text,const QFont &font,double x,double top,double left,double right);

	// Places the knobs at the right of inner: stacked and centered vertically at the largest size that fits, otherwise
	// side by side.  Returns the width they take.
	double layoutKnobs(const vector<Knob *> &knobs,const QRectF &inner);

	// the least height layoutKnobs() needs (side by side, at the smallest size)
	int knobsMinimumHeight(const vector<Knob *> &knobs);
}

#endif

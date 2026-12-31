#ifndef Knob_H__
#define Knob_H__

#include "../../config/common.h"

#include <functional>
#include <optional>

#include <QWidget>
#include <QString>

/*
 * A round knob: like a QSlider, it has a range and a value.
 *
 * - A ring shows the range, lit from the knob's origin to its value, and a marker points at the value.  The
 *   origin is normally the minimum; a knob given another one (setOrigin()) draws it at the top and lights the ring
 *   to the left of it for smaller values and to the right for larger ones.  Each side of the origin then maps
 *   its own half of the range, so a logarithmic knob stays logarithmic on both sides.
 * - The value (and its unit) is drawn inside the knob when it fits at a legible size, and otherwise under the
 *   label.
 * - Drag up or down (Shift for fine steps), use the mouse wheel or the arrow keys to change it; right-click or
 *   double-click puts it back to its default.  While it is changing, a popup shows the label, value and unit.
 * - Its colors come from the palette (the theme) unless setColorScheme(MeterColors) is called, for a knob
 *   placed in the dark meters.
 */
class Knob : public QWidget
{
	Q_OBJECT
public:
	enum ColorScheme { ThemeColors, MeterColors };

	Knob(QWidget *parent=nullptr);
	~Knob() override;

	void setRange(double minimum,double maximum);
	double minimum() const { return m_minimum; }
	double maximum() const { return m_maximum; }

	// 0 means continuous (a logarithmic knob then rounds to two significant digits)
	void setStep(double step);
	void setLogarithmic(bool logarithmic); // the range must then be above 0 (on each side of the origin)
	void setOrigin(std::optional<double> origin);
	void setDefaultValue(double defaultValue) { m_defaultValue=defaultValue; }
	double defaultValue() const { return m_defaultValue; }

	void setLabel(const QString &label);
	void setUnit(const QString &unit);
	void setShowPlusSign(bool showPlusSign); // e.g. "+6" for a gain above 0
	void setValueFormatter(std::function<QString(double)> formatter); // replaces the default formatting of the value

	void setColorScheme(ColorScheme scheme);
	void setKnobDiameter(int diameter); // in pixels
	int knobDiameter() const { return m_diameter; }

	double value() const { return m_value; }
	QString valueText() const;

	QSize sizeHint() const override;
	QSize minimumSizeHint() const override;

public Q_SLOTS:
	void setValue(double value); // emits valueChanged() if it changes, but not valueEdited()

Q_SIGNALS:
	void valueChanged(double value);
	void valueEdited(double value); // only when the user changed it

protected:
	void paintEvent(QPaintEvent *e) override;
	void mousePressEvent(QMouseEvent *e) override;
	void mouseMoveEvent(QMouseEvent *e) override;
	void mouseReleaseEvent(QMouseEvent *e) override;
	void mouseDoubleClickEvent(QMouseEvent *e) override;
	void wheelEvent(QWheelEvent *e) override;
	void keyPressEvent(QKeyEvent *e) override;

private:
	double toPosition(double value) const; // 0..1 around the ring
	double fromPosition(double position) const; // rounded to the step
	void userSetValue(double value);
	void showPopup();
	bool valueFitsInside(double *valuePixelSize=nullptr,double *unitPixelSize=nullptr) const;
	QRectF knobRect() const;
	int labelHeight() const;

	double m_minimum=0,m_maximum=1,m_value=0,m_defaultValue=0,m_step=0;
	bool m_logarithmic=false,m_showPlusSign=false;
	std::optional<double> m_origin;
	QString m_label,m_unit;
	std::function<QString(double)> m_formatter;
	ColorScheme m_scheme=ThemeColors;
	int m_diameter=44;

	bool m_dragging=false;
	double m_dragStartY=0,m_dragStartPosition=0;
	int m_wheelRemainder=0;
};

#endif

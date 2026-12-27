#ifndef DurationSpinBox_H__
#define DurationSpinBox_H__

#include <QSpinBox>
#include "../backend/unit_conv.h"

class DurationSpinBox : public QSpinBox
{
	Q_OBJECT
public:
    DurationSpinBox(QWidget *parent) :
		QSpinBox(parent)
	{
	}

    ~DurationSpinBox() override
	{
	}

protected:
	// 1000ths of a second to text
	QString textFromValue(int value) const override
	{
		return seconds_to_string((sample_fpos_t)value/1000.0, 3,true).c_str();
	}

	// text to 1000ths of a second
	int valueFromText(const QString &text) const override
	{
		return (int)(string_to_seconds(text.toStdString())*1000);
	}
};

#endif

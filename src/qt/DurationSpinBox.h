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
		double seconds=0;
		parse(text,seconds);
		return (int)(seconds*1000+0.5);
	}

	QValidator::State validate(QString &text,int &/*pos*/) const override
	{
		double seconds;
		if(!parse(text,seconds))
			return QValidator::Intermediate;
		const double ms=seconds*1000;
		return (ms>=minimum() && ms<=maximum()) ? QValidator::Acceptable : QValidator::Intermediate;
	}

private:
	// accepts SS.sss, MM:SS.sss or HH:MM:SS.sss, with an optional trailing 's', as CSound::getPositionFromTime() does
	static bool parse(QString text,double &seconds)
	{
		text=text.trimmed();
		if(text.endsWith('s'))
			text.chop(1);
		const QStringList fields=text.split(':');
		if(fields.size()>3)
			return false;

		seconds=0;
		for(int t=0;t<fields.size();t++)
		{
			bool ok;
			const bool last= t==fields.size()-1;
			const double v= last ? fields[t].toDouble(&ok) : fields[t].toUInt(&ok);
			if(!ok || v<0)
				return false;
			seconds=seconds*60+v;
		}
		return true;
	}
};

#endif

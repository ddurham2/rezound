/* 
 * Copyright (C) 2026 - David W. Durham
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

#ifndef TrimmedDoubleSpinBox_H__
#define TrimmedDoubleSpinBox_H__

#include "../../../config/common.h"
#include "../qt_compat.h"

#include <QDoubleSpinBox>

// a QDoubleSpinBox that leaves off trailing zeros (shows 4 rather than 4.0000, and 0.75 rather than 0.7500), as FOX's text entries did
class TrimmedDoubleSpinBox : public QDoubleSpinBox
{
public:
	TrimmedDoubleSpinBox(QWidget *parent=nullptr) :
		QDoubleSpinBox(parent)
	{
	}

	QString textFromValue(double value) const override
	{
		QString text=QDoubleSpinBox::textFromValue(value);
		const QString point=locale().decimalPoint();
		if(text.contains(point))
		{
			while(text.endsWith('0'))
				text.chop(1);
			if(text.endsWith(point))
				text.chop(point.size());
		}
		return text;
	}
};

#endif

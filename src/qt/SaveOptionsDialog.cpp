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

#include "SaveOptionsDialog.h"

#include <stdexcept>

#include "ActionParam/ComboTextParamValue.h"
#include "../backend/CActionParameters.h"

SaveOptionsDialog::SaveOptionsDialog(QWidget *mainWindow,const SoundFormat &format,const SaveOptions &options) :
	ActionParamDialog(mainWindow,false),
	builtWith(options)
{
	setTitle(format.name+" "+_("Save Parameters"));

	QWidget *p=newVertPanel(nullptr);
	for(const SaveOption &o:options)
	{
		switch(o.type)
		{
		case SaveOption::tChoice:
			addComboTextEntry(p,o.label,o.choices,ActionParamDialog::cpvtAsInteger,o.tip);
			break;
		case SaveOption::tInteger:
			addNumericTextEntry(p,o.label,o.units,o.value,o.minValue,o.maxValue,o.tip)->setDecimals(0);
			break;
		case SaveOption::tBoolean:
			addCheckBoxEntry(p,o.label,o.value!=0,o.tip);
			break;
		}
	}
}

bool SaveOptionsDialog::show(SaveOptions &options)
{
	if(options.size()!=builtWith.size())
		throw runtime_error(string(__func__)+" -- internal error -- the options changed since the dialog was created");

	for(size_t t=0;t<options.size();t++)
	{
		const SaveOption &o=options[t];
		if(o.type==SaveOption::tChoice && o.choices!=builtWith[t].choices)
		{
			getComboText(o.label)->setItems(o.choices);
			builtWith[t].choices=o.choices;
		}
		setValue(t,o.value);
	}

	CActionParameters actionParameters(nullptr);
	if(!ActionParamDialog::show(nullptr,&actionParameters))
		return false;

	for(SaveOption &o:options)
	{
		switch(o.type)
		{
		case SaveOption::tChoice:
			o.value=(int)actionParameters.getValue<unsigned>(o.label);
			break;
		case SaveOption::tInteger:
			o.value=(int)(actionParameters.getValue<double>(o.label)+0.5);
			if(o.value<o.minValue) o.value=o.minValue;
			if(o.value>o.maxValue) o.value=o.maxValue;
			break;
		case SaveOption::tBoolean:
			o.value=actionParameters.getValue<bool>(o.label) ? 1 : 0;
			break;
		}
	}
	return true;
}

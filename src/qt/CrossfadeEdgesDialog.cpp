/* 
 * Copyright (C) 2008 - David W. Durham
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

#include "CrossfadeEdgesDialog.h"

#include "settings.h"

#include "../backend/CActionParameters.h"

CrossfadeEdgesDialog *gCrossfadeEdgesDialog=nullptr;


CrossfadeEdgesDialog::CrossfadeEdgesDialog(QWidget *mainWindow) :
    ActionParamDialog(mainWindow)
{
    ActionParamDialog::setTitle(N_("Crossfade Edges Settings"));

	setMargin(130);

	QWidget *p=newVertPanel(nullptr);
		addNumericTextEntry(p,N_("Crossfade Start Edge"),"ms",gCrossfadeStartTime,0,10000,_("milliseconds"));
		addNumericTextEntry(p,N_("Crossfade Stop Edge"),"ms",gCrossfadeStopTime,0,10000,_("milliseconds"));
		
		vector<string> fadeMethods;
			fadeMethods.push_back(N_("Linear Fade"));
			fadeMethods.push_back(N_("Parabolic Fade")); // a more industry standard term for this??? it means a gain x^2 where 0<=x<=1
			fadeMethods.push_back(N_("Equal Power Fade"));
        auto c = addComboTextEntry(p,N_("Crossfade Fade Method"),fadeMethods,ActionParamDialog::cpvtAsInteger,_("Linear will maintain a constant gain of 1.0\nParabolic sounds a bit more natural\nFor very quick fades (less than 250ms) linear is recommended"));
		c->setCurrentItem(2);
}

CrossfadeEdgesDialog::~CrossfadeEdgesDialog()
{
}

void CrossfadeEdgesDialog::showIt()
{
	CActionParameters actionParameters(nullptr);
	setValue(0,gCrossfadeStartTime);
	setValue(1,gCrossfadeStopTime);
	setValue(2,gCrossfadeFadeMethod);
    if(ActionParamDialog::show(nullptr,&actionParameters))
	{
		gCrossfadeStartTime=actionParameters.require<double>("Crossfade Start Edge");
		gCrossfadeStopTime=actionParameters.require<double>("Crossfade Stop Edge");
		gCrossfadeFadeMethod=(CrossfadeFadeMethods)actionParameters.require<unsigned>("Crossfade Fade Method");
		saveSettingsNow();
	}
}


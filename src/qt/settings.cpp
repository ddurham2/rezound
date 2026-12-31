/* 
 * Copyright (C) 2006 - David W. Durham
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

#include "settings.h"
#include "../backend/settings.h"

#include <config/CDataTree.h>


bool gDrawVerticalCuePositions=true;
bool gSnapToCues=true;
unsigned gSnapToCueDistance=5;

bool gFollowPlayPosition=true;

bool gRenderClippingWarning=true;

double gInitialLengthToShow=120.0; // default 120 seconds

// the subscript into this vector is the enum TimeUnits
vector<bool> gShowTimeUnits;

void readFrontendSettings()
{
	GET_SETTING("Qt" DOT "drawVerticalCuePositions",gDrawVerticalCuePositions,bool)
	GET_SETTING("Qt" DOT "snapToCues",gSnapToCues,bool)
	GET_SETTING("Qt" DOT "snapToCueDistance",gSnapToCueDistance,unsigned)

	GET_SETTING("Qt" DOT "followPlayPosition",gFollowPlayPosition,bool)

	GET_SETTING("Qt" DOT "renderClippingWarning",gRenderClippingWarning,bool)

	GET_SETTING("Qt" DOT "initialLengthToShow",gInitialLengthToShow,double)

	GET_SETTING("Qt" DOT "showTimeUnits",gShowTimeUnits,vector<bool>)
	if(gShowTimeUnits.size()!=TIME_UNITS_COUNT)
	{	// default it
		gShowTimeUnits.clear();
		gShowTimeUnits.push_back(true);
		gShowTimeUnits.push_back(false);
		gShowTimeUnits.push_back(false);
	}
}

void writeFrontendSettings()
{
	CConfigFile::Writer w=gSettingsRegistry->edit();

	w.set<bool>("Qt" DOT "drawVerticalCuePositions",gDrawVerticalCuePositions);
	w.set<bool>("Qt" DOT "snapToCues",gSnapToCues);
	w.set<unsigned>("Qt" DOT "snapToCueDistance",gSnapToCueDistance);

	w.set<bool>("Qt" DOT "followPlayPosition",gFollowPlayPosition);

	w.set<bool>("Qt" DOT "renderClippingWarning",gRenderClippingWarning);

	w.set<double>("Qt" DOT "initialLengthToShow",gInitialLengthToShow);

	w.set<vector<bool> >("Qt" DOT "showTimeUnits",gShowTimeUnits);
}


void saveSettingsNow()
{
	writeFrontendSettings();
	writeBackendSettings();
}


const QIcon loadIcon(const string baseFilename)
{
	return QIcon(loadPixmap(baseFilename));
}

const QPixmap loadPixmap(const string baseFilename)
{
	// the images in src/qt/images are compiled in by resources.qrc
	const QPixmap pixmap(QString::fromStdString(":/images/"+baseFilename));
	if(pixmap.isNull())
		fprintf(stderr,"%s -- no image named '%s' in resources.qrc\n",__func__,baseFilename.c_str());
	return pixmap;
}

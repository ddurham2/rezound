/* 
 * Copyright (C) 2007 - David W. Durham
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

/*
 * I would take the windowTitle from FXTopWindow::getTitle() except it might be translated 
 * but I want to store the untranslated value in the registry of window positions, or
 * the title may contain some more informative message containing perhaps a filename
 * that we wouldn't want in the registry (since it would be different next time)
 */

#include "rememberShow.h"

#include <stdlib.h>

#include <string>
#include <algorithm>

#include <CNestedDataFile/CNestedDataFile.h>

#include "settings.h"

#include <QWidget>
#include <QScreen>


bool rememberShow(QWidget *window,const string windowTitle)
{
	// .- isn't reliable with all window managers behaving differently 
	// |
	// V
	//determineDecorSize(window);

	// using this mechanism because FXToolBarShell's position method calls show which causes infinite recursion
	static bool inThis=false;
	if(inThis)
		return false;
	inThis=true;

	const string title="Qt4" DOT "WindowDimensions" DOT windowTitle;
	if(!gSettingsRegistry->keyExists(title+"_X"))
	{
		inThis=false;
		return false;
	}
	else
	{
		[[maybe_unused]] int x=gSettingsRegistry->getValue<int>(title+"_X");
		[[maybe_unused]] int y=gSettingsRegistry->getValue<int>(title+"_Y");
		int width=gSettingsRegistry->getValue<int>(title+"_W");
		int height=gSettingsRegistry->getValue<int>(title+"_H");

		//x+=decorWidth;
		//y+=decorHeight;

		//printf("window: %s X:%d Y:%d W:%d H:%d\n", title.c_str(),x,y,width,height);

#ifdef QT_RESTORE_WINDOW_POSITIONS
			// ??? UNTESTED CODE (probably is very wrong with multi heads)
		QDesktopWidget root;
		window->setGeometry(
			// make sure x,y are in visible range
			min(max(0,x),root.availableGeometry(root.screenNumber(window)).width()),
			min(max(0,y),root.availableGeometry(root.screenNumber(window)).height()),

			// no less than an window with 50 height or width
			max(50,width),
			max(50,height)
		);
#else
		// just restore the window's size
		if(window->width()!=width || window->height()!=height)
			window->resize( max(50,width), max(50,height) );
		else 
		{
			inThis=false;
			return false;
		}
#endif

	}
	inThis=false;
	return true;
}

void rememberHide(QWidget *window,const string windowTitle)
{
	const string title="Qt4" DOT "WindowDimensions" DOT windowTitle;
	//printf("closing window: %s %d %d\n",window->title().toStdString().c_str(),window->x(),window->y());
	gSettingsRegistry->setValue<int>(title+"_X",window->x()/*-decorWidth*/);
	gSettingsRegistry->setValue<int>(title+"_Y",window->y()/*-decorHeight*/);
	gSettingsRegistry->setValue<int>(title+"_W",window->width());
	gSettingsRegistry->setValue<int>(title+"_H",window->height());
}


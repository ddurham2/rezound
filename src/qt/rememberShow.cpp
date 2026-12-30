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

#include <config/CDataTree.h>

#include "settings.h"

#include <QWidget>
#include <QScreen>
#include <QGuiApplication>


// call before the window is shown: Qt centers a dialog on its parent only if it hasn't been moved
bool rememberShow(QWidget *window,const string windowTitle)
{
	const string title="Qt" DOT "WindowDimensions" DOT windowTitle;
	if(!gSettingsRegistry->exists(title+"_X"))
		return false;

	const int x=gSettingsRegistry->get<int>(title+"_X",{});
	const int y=gSettingsRegistry->get<int>(title+"_Y",{});
	const int width=max(50,gSettingsRegistry->get<int>(title+"_W",{}));
	const int height=max(50,gSettingsRegistry->get<int>(title+"_H",{}));

	window->resize(width,height);

	// put it back where it was, as long as that's still on a screen (one may have been unplugged since);
	// otherwise leave it where Qt puts it.  Keep it all on that screen, if it fits.
	if(const QScreen *screen=QGuiApplication::screenAt(QPoint(x+min(width,100)/2,y+10)))
	{
		const QRect avail=screen->availableGeometry();
		window->move(
			max(avail.left(),min(x,avail.right()+1-width)),
			max(avail.top(),min(y,avail.bottom()+1-height))
		);
	}
	return true;
}

void rememberHide(QWidget *window,const string windowTitle)
{
	const string title="Qt" DOT "WindowDimensions" DOT windowTitle;
	//printf("closing window: %s %d %d\n",window->title().toStdString().c_str(),window->x(),window->y());
	CConfigFile::Writer w=gSettingsRegistry->edit();
	w.set<int>(title+"_X",window->x()/*-decorWidth*/);
	w.set<int>(title+"_Y",window->y()/*-decorHeight*/);
	w.set<int>(title+"_W",window->width());
	w.set<int>(title+"_H",window->height());
}


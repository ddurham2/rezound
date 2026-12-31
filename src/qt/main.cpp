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

#include "../../config/common.h"

#include <QApplication>
#include <QUrl>

#include "qt_compat.h"

#include "MainWindow.h"
#include "StatusComm.h"
#include "SoundFileManager.h"
#include "FrontendHooks.h"
#include "../backend/initialize.h"
#include "settings.h"

#include <CPath.h>

#include "AboutDialog.h"
#include "SingleInstance.h"

#include <vector>

static void setupWindows(MainWindow *mainWindow);

int main(int _argc, char** _argv)
{
	QApplication a( _argc, _argv );

	// desktop files can pass file:// URLs (%U); make them filenames
	vector<string> args;
	for(int t=0;t<_argc;t++)
	{
		const QString arg=QString::fromLocal8Bit(_argv[t]);
		args.push_back(arg.startsWith("file://") ? QUrl(arg).toLocalFile().toLocal8Bit().toStdString() : string(_argv[t]));
	}
	vector<char *> argvs;
	for(string &s : args)
		argvs.push_back(s.data());
	argvs.push_back(nullptr);
	const int argc=(int)args.size();
	char **argv=argvs.data();

	// if ReZound is already running, give it the files to open instead of starting another one
	SingleInstance singleInstance;
	if(!SingleInstance::shouldRunSeparately(argc,argv) && singleInstance.start(argc,argv))
		return 0;

	try
	{
		MainWindow mainWindow;

		// unfortunately we have to create main window before we can pop up error messages
		// which means we will have to load plugins and add their buttons to an already
		// created window... because there could be errors while loading
		// ??? I could fix this by delaying the creation of buttons after the creation of the main window.. and I should do this, since if I ever support loading plugins, I need to be able to popup error dialogs while loading them
		gStatusComm=new StatusComm(&mainWindow);
		gFrontendHooks=new FrontendHooks(&mainWindow);

		// from here on we can create error messages
		//   ??? I suppose I could atleast print to strerr if gStatusComm was not created yet

		ASoundPlayer *soundPlayer=nullptr;
		if(!initializeBackend(soundPlayer,argc,argv))
			return 0;

		mainWindow.backendInitialized();

		// the backend needed to be setup before this stuff was done
		static_cast<FrontendHooks *>(gFrontendHooks)->doSetupAfterBackendIsSetup();

		gSoundFileManager=new SoundFileManager(&mainWindow,soundPlayer,gSettingsRegistry);

		mainWindow.setSoundPlayerForMeters(soundPlayer);

		// create all the dialogs and stuff
		setupWindows(&mainWindow);

		// show the window before loading, so that each sound appears (with its tab) as it is loaded
		mainWindow.show();
		a.connect(&a,&QGuiApplication::lastWindowClosed,&a,&QCoreApplication::quit );

		// load any sounds that were from the previous session
		const vector<string> errors=gSoundFileManager->loadFilesInRegistry();
		for(size_t t=0;t<errors.size();t++)
			Error(errors[t]);

		// give the backend another oppertunity to handle arguments (like loading files)
		if(!handleMoreBackendArgs(gSoundFileManager,argc,argv))
			return 0;

		AboutDialog::showOnStartup(&mainWindow);

		// open what ReZounds started from now on were given, and come to the front
		singleInstance.setHandler([&mainWindow](const QStringList &received){
			vector<string> strings;
			for(const QString &arg : received)
				strings.push_back(arg.toLocal8Bit().toStdString());
			vector<char *> pointers;
			for(string &s : strings)
				pointers.push_back(s.data());
			pointers.push_back(nullptr);
			handleMoreBackendArgs(gSoundFileManager,(int)strings.size(),pointers.data());

			mainWindow.setWindowState((mainWindow.windowState() & ~Qt::WindowMinimized) | Qt::WindowActive);
			mainWindow.show();
			mainWindow.raise();
			mainWindow.activateWindow();
		});

		int r=a.exec();

		delete gSoundFileManager;

		deinitializeBackend();

		return r;
	}
	catch(exception &e)
	{
// ??? I think it does no good to use statuscomm here
		if(gStatusComm!=nullptr)
		{
			((StatusComm*)gStatusComm)->noMainWindow();
			Error(e.what());
		}
		else
			fprintf(stderr,"exception -- %s\n",e.what());

		return 1;
	}
	catch(...)
	{
		if(gStatusComm!=nullptr)
		{
			((StatusComm*)gStatusComm)->noMainWindow();
			Error("unknown exception caught\n");
		}
		else
			fprintf(stderr,"unknown exception caught\n");

		return 1;
	}
}

#include "ActionParam/ChannelSelectDialog.h"
#include "ActionParam/PasteChannelsDialog.h"
#include "UserNotesDialog.h"
UserNotesDialog *gUserNotesDialog;
#include "KeyBindingsDialog.h"
KeyBindingsDialog *gKeyBindingsDialog;
#include "CueDialog.h"
#include "CueListDialog.h"
#include "CrossfadeEdgesDialog.h"

void setupWindows(MainWindow *mainWindow)
{
		// create the channel select dialog that AActionFactory is given to use often
		gChannelSelectDialog=new ChannelSelectDialog(mainWindow);

		// create the channel select dialog that AActionFactory uses for selecting channels to paste to
		gPasteChannelsDialog=new PasteChannelsDialog(mainWindow);

		// create the dialog used to obtain the name for a new cue
		gCueDialog=new CueDialog(mainWindow);

		// create the dialog used to manipulate a list of cues (uses gCueDialog)
		gCueListDialog=new CueListDialog(mainWindow);

		// create the dialog used to make user notes saved with the sound
		gUserNotesDialog=new UserNotesDialog(mainWindow);

		// create the dialog use for the user to re-bind keys to actions
		gKeyBindingsDialog=new KeyBindingsDialog(mainWindow);

		// create the dialog used to set the length of the crossfade on the edges
		gCrossfadeEdgesDialog=new CrossfadeEdgesDialog(mainWindow);

		// create the tool bars in MainWindow
		mainWindow->createMenus();
}

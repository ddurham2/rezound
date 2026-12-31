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

#ifndef SingleInstance_H__
#define SingleInstance_H__

#include "../../config/common.h"

#include <functional>

#include <QObject>
#include <QString>
#include <QStringList>
#include <QList>

class QLocalServer;
class QLocalSocket;

/*
 * Keeps one ReZound running per user (and settings folder).  A ReZound started while another is running hands its
 * command line (with filenames made absolute) to the running one, which opens the files and comes to the front, and
 * then exits.  The running one listens on a local socket only the user can connect to, named for the settings folder
 * so that ReZounds using different settings folders stay separate.
 *
 * In main(): call start() early, and exit if it returns true; otherwise call setHandler() once ReZound is ready to
 * open files.  Command lines received before then, or while a modal dialog is up, wait until it can handle them.
 *
 * ReZounds started at the same moment (e.g. a file manager opening several files, one ReZound each) take turns
 * through a lock file, so that exactly one of them becomes the running one and the others hand it their files.
 */
class SingleInstance : public QObject
{
	Q_OBJECT
public:
	// the args are the whole command line (argv[0] included)
	using Handler=std::function<void(const QStringList &args)>;

	SingleInstance(QObject *parent=nullptr);
	~SingleInstance() override;

	// gives the command line to the ReZound already running and returns true; or, if there is none, starts taking
	// command lines from ReZounds started later and returns false
	bool start(int argc,char *argv[]);

	void setHandler(Handler handler);

	// true if the command line asks not to be handed to a running ReZound (--new-instance), or is for something that
	// doesn't start the GUI (--help, --version)
	static bool shouldRunSeparately(int argc,char *argv[]);

private:
	const QString serverName;
	QLocalServer *server=nullptr;
	Handler handler;
	QList<QStringList> pending; // command lines not yet handled

	bool sendToRunningInstance(int argc,char *argv[]);
	void listen();
	void onNewConnection();
	void handlePending();
};

#endif

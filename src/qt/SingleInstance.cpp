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

#include "SingleInstance.h"

#include <string.h>
#include <unistd.h>

#include <QApplication>
#include <QCryptographicHash>
#include <QDataStream>
#include <QDir>
#include <QFileInfo>
#include <QLocalServer>
#include <QLocalSocket>
#include <QLockFile>
#include <QTimer>

#define CONNECT_TIMEOUT_MS 1000
#define REPLY_TIMEOUT_MS 30000 // the running one may still be starting up
#define LOCK_TIMEOUT_MS 10000

// the same folder readBackendSettings() uses for the user's settings
static QString userConfigDirectory()
{
	const char *xdgConfigHome=getenv("XDG_CONFIG_HOME");
	const QString configHome=(xdgConfigHome!=nullptr && xdgConfigHome[0]=='/') ? QString::fromLocal8Bit(xdgConfigHome) : QDir::homePath()+"/.config";
	return QDir::cleanPath(configHome+"/rezound");
}

static QString makeServerName()
{
	const QByteArray hash=QCryptographicHash::hash(userConfigDirectory().toUtf8(),QCryptographicHash::Sha1).toHex().left(16);
	return QString("rezound-%1-%2").arg(getuid()).arg(QString::fromLatin1(hash));
}

SingleInstance::SingleInstance(QObject *parent) :
	QObject(parent),
	serverName(makeServerName())
{
}

SingleInstance::~SingleInstance()
{
}

bool SingleInstance::shouldRunSeparately(int argc,char *argv[])
{
	for(int t=1;t<argc;t++)
	{
		if(strcmp(argv[t],"--")==0)
			break;
		if(strcmp(argv[t],"--new-instance")==0 || strcmp(argv[t],"--help")==0 || strcmp(argv[t],"--version")==0)
			return true;
	}
	return false;
}

bool SingleInstance::start(int argc,char *argv[])
{
	// one at a time: otherwise two ReZounds started together could both find none running and both listen
	QLockFile lock(QDir::tempPath()+"/"+serverName+".lock"); // a lock left by a ReZound that crashed is taken over
	if(!lock.tryLock(LOCK_TIMEOUT_MS))
		fprintf(stderr,"cannot lock %s -- %d\n",lock.fileName().toLocal8Bit().constData(),(int)lock.error());

	if(sendToRunningInstance(argc,argv))
		return true;
	listen(); // before unlocking, so the next one finds this one
	return false;
}

bool SingleInstance::sendToRunningInstance(int argc,char *argv[])
{
	QLocalSocket socket;
	socket.connectToServer(serverName);
	if(!socket.waitForConnected(CONNECT_TIMEOUT_MS))
		return false; // none running

	// make the filenames absolute, since the running ReZound has its own current directory
	QStringList args;
	args.append(QString::fromLocal8Bit(argv[0]));
	bool forceFilenames=false;
	for(int t=1;t<argc;t++)
	{
		const QString arg=QString::fromLocal8Bit(argv[t]);
		const bool isFilename= forceFilenames || !arg.startsWith('-') || (t>1 && strcmp(argv[t-1],"--raw")==0);
		if(!forceFilenames && arg=="--")
			forceFilenames=true;
		args.append(isFilename && !arg.isEmpty() ? QFileInfo(arg).absoluteFilePath() : arg);
	}

	QByteArray message;
	{
		QDataStream s(&message,QIODevice::WriteOnly);
		s<<args;
	}
	QDataStream s(&socket);
	s<<(quint32)message.size();
	socket.write(message);
	socket.flush();

	// wait for it to say that it has the command line, so that it isn't lost if this one exits first
	while(socket.bytesAvailable()<1)
	{
		if(!socket.waitForReadyRead(REPLY_TIMEOUT_MS))
		{
			fprintf(stderr,"ReZound is already running, but didn't respond; starting another\n");
			return false;
		}
	}
	return true;
}

void SingleInstance::listen()
{
	server=new QLocalServer(this);
	server->setSocketOptions(QLocalServer::UserAccessOption);
	if(!server->listen(serverName))
	{ // a socket left behind by a ReZound that crashed (nothing answered it, and the lock keeps others from listening meanwhile)
		QLocalServer::removeServer(serverName);
		if(!server->listen(serverName))
		{
			fprintf(stderr,"cannot listen for other ReZounds started later -- %s\n",server->errorString().toLocal8Bit().constData());
			return;
		}
	}
	connect(server,&QLocalServer::newConnection,this,&SingleInstance::onNewConnection);
}

void SingleInstance::onNewConnection()
{
	while(QLocalSocket *socket=server->nextPendingConnection())
	{
		connect(socket,&QLocalSocket::disconnected,socket,&QObject::deleteLater);
		connect(socket,&QLocalSocket::readyRead,this,[this,socket]{
			QDataStream s(socket);
			quint32 size=0;
			if(socket->property("size").isValid())
				size=socket->property("size").toUInt();
			else
			{
				if(socket->bytesAvailable()<(qint64)sizeof(size))
					return;
				s>>size;
				socket->setProperty("size",size);
			}
			if(socket->bytesAvailable()<size)
				return;

			QStringList args;
			QDataStream m(socket->read(size));
			m>>args;
			socket->write("1"); // got it
			socket->flush();
			socket->disconnectFromServer();

			if(m.status()==QDataStream::Ok && !args.isEmpty())
			{
				pending.append(args);
				// out of this socket's signal (opening a file runs its own event loops)
				QTimer::singleShot(0,this,&SingleInstance::handlePending);
			}
		});
	}
}

void SingleInstance::setHandler(Handler _handler)
{
	handler=_handler;
	handlePending();
}

void SingleInstance::handlePending()
{
	if(!handler || pending.isEmpty())
		return;

	// not while a dialog is up (e.g. an action's parameters, or the progress of one running); try again shortly
	if(QApplication::activeModalWidget()!=nullptr)
	{
		QTimer::singleShot(250,this,&SingleInstance::handlePending);
		return;
	}

	while(!pending.isEmpty())
		handler(pending.takeFirst());
}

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

#include "LoadedSoundsTabBar.h"

#include <QHBoxLayout>
#include <QMenu>
#include <QMouseEvent>
#include <QToolButton>

#include "../misc/CPath.h"

#include "SoundFileManager.h"
#include "SoundWindow.h"
#include "settings.h"
#include "../backend/AAction.h"
#include "../backend/AStatusComm.h"
#include "../backend/CLoadedSound.h"
#include "../backend/CSound.h"
#include "../backend/CSoundPlayerChannel.h"

Q_DECLARE_METATYPE(SoundWindow*)

#define BLINK_MS 500

class LoadedSoundsTabBar::TabBar : public QTabBar
{
public:
	using QTabBar::QTabBar;

protected:
	void mouseReleaseEvent(QMouseEvent *e) override
	{
		if(e->button()==Qt::MiddleButton)
		{
			const int index=tabAt(e->position().toPoint());
			if(index>=0)
			{
				Q_EMIT tabCloseRequested(index);
				return;
			}
		}
		QTabBar::mouseReleaseEvent(e);
	}
};

LoadedSoundsTabBar::LoadedSoundsTabBar(QWidget *parent) :
	QWidget(parent),
	m_tabs(new TabBar(this)),
	m_listButton(new QToolButton(this))
{
	setLayout(new QHBoxLayout);
	layout()->setContentsMargins(0,0,0,0);
	layout()->setSpacing(0);

	m_tabs->setDocumentMode(true);
	m_tabs->setTabsClosable(true);
	m_tabs->setMovable(true);
	m_tabs->setExpanding(false);
	m_tabs->setUsesScrollButtons(true);
	m_tabs->setElideMode(Qt::ElideMiddle);
	m_tabs->setFocusPolicy(Qt::NoFocus); // keys belong to the sound window
	layout()->addWidget(m_tabs);
	static_cast<QHBoxLayout *>(layout())->addStretch(1);

	m_listButton->setArrowType(Qt::DownArrow);
	m_listButton->setAutoRaise(true);
	m_listButton->setPopupMode(QToolButton::InstantPopup);
	m_listButton->setToolTip(_("All loaded sounds"));
	m_listButton->setMenu(new QMenu(m_listButton));
	connect(m_listButton->menu(),&QMenu::aboutToShow,this,[this]{
		QMenu *menu=m_listButton->menu();
		menu->clear();
		for(int t=0;t<m_tabs->count();t++)
		{
			QAction *a=menu->addAction(m_tabs->tabIcon(t),m_tabs->tabText(t));
			a->setToolTip(m_tabs->tabToolTip(t));
			a->setCheckable(true);
			a->setChecked(t==m_tabs->currentIndex());
			connect(a,&QAction::triggered,this,[this,t]{ m_tabs->setCurrentIndex(t); });
		}
	});
	layout()->addWidget(m_listButton);

	connect(m_tabs,&QTabBar::currentChanged,this,[this](int index){
		if(SoundWindow *win=windowAt(index))
			gSoundFileManager->setActiveSoundWindow(win);
	});
	connect(m_tabs,&QTabBar::tabMoved,this,[this](int from,int to){
		gSoundFileManager->moveSoundWindow(from,to);
		rebuild(); // renumber
	});
	connect(m_tabs,&QTabBar::tabCloseRequested,this,&LoadedSoundsTabBar::closeTab);

	connect(&m_blinkTimer,&QTimer::timeout,this,&LoadedSoundsTabBar::onBlink);
	m_blinkTimer.setInterval(BLINK_MS);

	rebuild();
}

SoundWindow *LoadedSoundsTabBar::windowAt(int index) const
{
	if(index<0 || index>=m_tabs->count())
		return nullptr;
	return m_tabs->tabData(index).value<SoundWindow *>();
}

void LoadedSoundsTabBar::rebuild()
{
	const size_t count=gSoundFileManager ? gSoundFileManager->getOpenedCount() : 0;

	const QSignalBlocker blocker(m_tabs); // these changes don't come from the user
	while((size_t)m_tabs->count()>count)
		m_tabs->removeTab(m_tabs->count()-1);
	while((size_t)m_tabs->count()<count)
		m_tabs->addTab(QString());

	SoundWindow *active=gSoundFileManager ? gSoundFileManager->getActiveWindow() : nullptr;
	for(size_t t=0;t<count;t++)
	{
		SoundWindow *win=gSoundFileManager->getSoundWindow(t);
		const CPath path(win->loadedSound->getFilename());

		m_tabs->setTabData(t,QVariant::fromValue(win));
		m_tabs->setTabText(t,QString("%1  %2%3").arg(t+1).arg(win->loadedSound->sound->isModified() ? "*" : "").arg(QString::fromStdString(path.baseName())));
		m_tabs->setTabToolTip(t,QString::fromStdString(path.realPath()));
		setTabIcon(t);
		if(win==active)
			m_tabs->setCurrentIndex(t);
	}

	m_listButton->setEnabled(count>0);
	updateBlinkTimer();
}

LoadedSoundsTabBar::PlayStates LoadedSoundsTabBar::playState(const SoundWindow *window)
{
	const CSoundPlayerChannel *channel=window->loadedSound->channel;
	if(!channel->isPlaying())
		return psStopped;
	return channel->isPaused() ? psPaused : psPlaying;
}

void LoadedSoundsTabBar::setTabIcon(int index)
{
	SoundWindow *win=windowAt(index);
	if(!win)
		return;

	const char *image="OffLED1.png";
	switch(playState(win))
	{
		case psStopped: image="OffLED1.png"; break;
		case psPlaying: image="GreenLED1.png"; break;
		case psPaused: image=m_blinkOn ? "YellowLED1.png" : "OffLED1.png"; break;
	}
	m_tabs->setTabIcon(index,loadIcon(image));
}

void LoadedSoundsTabBar::updatePlayState(SoundWindow *window)
{
	for(int t=0;t<m_tabs->count();t++)
		if(windowAt(t)==window)
			setTabIcon(t);
	updateBlinkTimer();
}

void LoadedSoundsTabBar::updateBlinkTimer()
{
	bool anyPaused=false;
	for(int t=0;t<m_tabs->count() && !anyPaused;t++)
		anyPaused=(playState(windowAt(t))==psPaused);

	if(anyPaused && !m_blinkTimer.isActive())
	{ // start a blink cycle, lit
		m_blinkOn=true;
		m_blinkTimer.start();
		for(int t=0;t<m_tabs->count();t++)
			setTabIcon(t);
	}
	else if(!anyPaused && m_blinkTimer.isActive())
		m_blinkTimer.stop();
}

void LoadedSoundsTabBar::onBlink()
{
	m_blinkOn=!m_blinkOn;
	for(int t=0;t<m_tabs->count();t++)
		if(playState(windowAt(t))==psPaused)
			setTabIcon(t);
	updateBlinkTimer();
}

void LoadedSoundsTabBar::switchToWindow(int index)
{
	if(index>=0 && index<m_tabs->count())
		m_tabs->setCurrentIndex(index);
}

void LoadedSoundsTabBar::switchToWindow(SoundWindow *window)
{
	for(int t=0;t<m_tabs->count();t++)
		if(windowAt(t)==window)
			m_tabs->setCurrentIndex(t);
}

void LoadedSoundsTabBar::closeTab(int index)
{
	SoundWindow *win=windowAt(index);
	if(!win)
		return;

	// as File > Close does, but for this tab's sound, which need not be the active one
	if(AActionFactory::macroRecorder.isRecording())
	{
		Message(_("Cannot close a file while recording a macro"));
		return;
	}
	try
	{
		gSoundFileManager->close(ASoundFileManager::ctSaveYesNoCancel,win->loadedSound);
	}
	catch(exception &e)
	{
		Error(e.what());
	}
}

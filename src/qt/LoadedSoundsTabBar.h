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

#ifndef LoadedSoundsTabBar_H__
#define LoadedSoundsTabBar_H__

#include "../../config/common.h"

#include <QWidget>
#include <QTabBar>
#include <QTimer>

class SoundWindow;
class QToolButton;

/*
 * One tab per loaded sound, above the sound windows; the current tab is the
 * active sound.  A tab shows the sound's number (what View > Switch to Loaded
 * File N uses), '*' if it is modified, and its file name, with the whole path
 * as its tooltip.  Its icon shows whether the sound is stopped (grey), playing
 * (green) or paused (yellow, blinking).  Tabs can be closed (also with a middle
 * click), and dragged to reorder the sounds, which renumbers them.  The button
 * at the end lists all of them, for when there are too many tabs to see.
 */
class LoadedSoundsTabBar : public QWidget
{
	Q_OBJECT

public:
	LoadedSoundsTabBar(QWidget *parent=nullptr);

	// makes the tabs match the sound file manager's sound windows (order, names, modified flags, active one)
	void rebuild();

	// call when the sound in this window may have started, stopped, paused or resumed playing
	void updatePlayState(SoundWindow *window);

	void switchToWindow(int index);	// index is the sound's number less one
	void switchToWindow(SoundWindow *window);

private:
	enum PlayStates { psStopped,psPlaying,psPaused };

	class TabBar;
	TabBar *m_tabs;
	QToolButton *m_listButton;

	// one timer, so that every paused sound blinks in step
	QTimer m_blinkTimer;
	bool m_blinkOn=true;

	static PlayStates playState(const SoundWindow *window);
	void setTabIcon(int index);
	void updateBlinkTimer();
	SoundWindow *windowAt(int index) const;
	void closeTab(int index);
	void onBlink();
};

#endif

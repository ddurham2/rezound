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

#include "AboutDialog.h"

#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QTabWidget>
#include <QTextBrowser>
#include <QVBoxLayout>

#include <config/CDataTree.h>

#include "settings.h"
#include "../backend/license.h"

static QLabel *makeLink(const char *url)
{
	QLabel *l=new QLabel(QString("<a href=\"%1\">%1</a>").arg(url));
	l->setOpenExternalLinks(true);
	l->setTextInteractionFlags(Qt::TextBrowserInteraction);
	return l;
}

AboutDialog::AboutDialog(QWidget *parent) :
	QDialog(parent)
{
	setWindowTitle(_("About ReZound"));
	resize(640,452);

	QVBoxLayout *layout=new QVBoxLayout(this);

	QHBoxLayout *upper=new QHBoxLayout;
	QLabel *logo=new QLabel;
	logo->setPixmap(loadIcon("logo.png").pixmap(QSize(1000,1000)));
	upper->addWidget(logo);
	upper->addWidget(new QLabel(QString(REZOUND_PACKAGE " v" REZOUND_VERSION)),1,Qt::AlignCenter);
	layout->addLayout(upper);

	QTabWidget *tabs=new QTabWidget;
	layout->addWidget(tabs,1);

	{
		QTextBrowser *t=new QTextBrowser;
		t->setOpenExternalLinks(true);
		t->setHtml(_(
"<h3>Getting around</h3>"
"<ul>"
"<li>Most sliders and the wave view respond to the <b>mouse wheel</b>. In the wave view it scrolls: hold <b>Ctrl</b> to scroll faster, <b>Shift</b> for small steps.</li>"
"<li><b>Alt+1</b> to <b>Alt+0</b> switch between open sounds, and <b>Alt+`</b> goes back to the previous one.</li>"
"<li>Any menu item can be given a key in <b>File &rarr; Setup Hotkeys</b>.</li>"
"</ul>"
"<h3>Selecting and playing</h3>"
"<ul>"
"<li>The <b>left</b> button sets the start position and the <b>right</b> button sets the stop position.</li>"
"<li><b>Ctrl+left click</b> plays from the pointer; <b>Ctrl+right</b> plays only while the button is held.</li>"
"<li><b>a</b> plays from the start position and <b>s</b> stops.</li>"
"<li>While playing, hold <b>1</b> to rewind or <b>3</b> to fast-forward, and let go to return to normal speed. Each press of <b>2</b> while holding one of them goes a step faster.</li>"
"<li>Selection edges snap to cues. Hold <b>Shift</b> while dragging to turn snapping, and scrolling at the edges, off.</li>"
"</ul>"
"<h3>Loaded sounds</h3>"
"<ul>"
"<li>Each loaded sound has a tab above the wave view, numbered for <b>Alt+1</b>..<b>Alt+0</b>; <b>*</b> marks a modified sound. Its light is green while playing and blinks yellow while paused.</li>"
"<li>Drag a tab to reorder the sounds, and <b>middle-click</b> it or click its <b>X</b> to close it. The arrow at the right lists them all.</li>"
"</ul>"
"<h3>Cues</h3>"
"<ul>"
"<li><b>Shift+click</b> in the wave view adds a cue, and <b>c</b> adds one at the play position while playing.</li>"
"<li><b>Right-click</b> the ruler for cue commands, and <b>double-click</b> it for the cue list. Drag a cue to move it (<b>Esc</b> cancels).</li>"
"<li>Click a cue, then <b>Delete</b> removes it, <b>Left</b>/<b>Right</b> go to the neighboring cue and <b>Return</b> edits it.</li>"
"</ul>"
"<h3>Meters</h3>"
"<ul>"
"<li>Point at the level meters to read the level under the pointer, at the analyzer to read the frequency and its level, or at the stereo phase meter to read the direction (from center toward L or R) and level; click the numbers on the right of the level meters to reset the highest peaks.</li>"
"<li>Drag a knob up or down, or use the mouse wheel on it, and right-click it to put it back. <b>Scale</b> moves the top of the scale, e.g. down to read a quiet noise floor.</li>"
"</ul>"
"<h3>Actions</h3>"
"<ul>"
"<li>Hold <b>Shift</b> when choosing an action from a menu to pick which channels it applies to.</li>"
"<li>In a graph parameter, click to add a node, drag to move it and right-click to remove it. <b>Shift</b> or <b>Ctrl</b> while dragging keeps it from moving horizontally or vertically.</li>"
"</ul>"
"<p>More in <a href=\"https://github.com/ddurham2/rezound/blob/master/docs/FrontendFeatures.txt\">FrontendFeatures.txt</a>.</p>"
		));
		tabs->addTab(t,_("Tips"));
	}

	{
		QWidget *w=new QWidget;
		QFormLayout *f=new QFormLayout(w);
		f->addRow(_("Author"),new QLabel(QString("Davy Durham, ddurham@users.sourceforge.net\n")+_("and now with the help of Claude")));
		f->addRow(_("Source Code"),makeLink("https://github.com/ddurham2/rezound"));
		f->addRow(_("Bugs and Feature Requests"),makeLink(PACKAGE_BUGREPORT));
		f->addRow(_("Mailing List"),makeLink("https://sourceforge.net/projects/rezound/lists/rezound-users"));
		tabs->addTab(w,_("About"));
	}

	{
		QWidget *w=new QWidget;
		QFormLayout *f=new QFormLayout(w);
		const pair<const char *,const char *> thanks[]={
			{"Marc Brevoort",N_("Additional Programming")},
			{"Will Jayroe",N_("Artistic Consultant")},
			{"Alexandre Prokoudine",N_("Russian Translation")},
			{"Joost Andrae",N_("German Translation")},
			{"Bernardo Arlandis Mañó",N_("Spanish Translation")},
			{"Uffek",N_("Finnish Translation")},
			{"europeen",N_("French Translation")},
			{"Guenter Geiger",N_("Testing/Porting")},
			{"Richard Lovison",N_("Bug Finding")},
			{"Veres Imre",N_("Bug Finding")},
			{"Götz Waschk",N_("Bug Finding")},
			{"Heiko Irrgang",N_("Bug Finding")},
			{"Jason Lyons",N_("Bug Finding")},
			{"Stakker",N_("Feature Suggestions")},
			{"Dave Phillips",N_("Bug Finding/Fixing")},
			{"Pilagá",N_("Bug Finding")},
			{"Gerhard Zintel",N_("Semitones Shuttle Wheel Feature Patch")},
			{"L.Andrew Somerville",N_("Bug Finding")},
			{"Michael Deiss",N_("Bug Finding")},
			{"Vladimir Savic",N_("Bug Finding")},
			{"John Ouzts",N_("Bug Finding")},
		};
		for(const auto &[name,what] : thanks)
			f->addRow(QString::fromUtf8(name),new QLabel(gettext(what)));
		QScrollArea *s=new QScrollArea;
		s->setWidget(w);
		s->setWidgetResizable(true);
		tabs->addTab(s,_("Thanks To"));
	}

	{
		QPlainTextEdit *t=new QPlainTextEdit;
		t->setReadOnly(true);
		t->setPlainText(gLicense);
		tabs->addTab(t,_("License"));
	}

	QDialogButtonBox *buttons=new QDialogButtonBox(QDialogButtonBox::Close);
	buttons->button(QDialogButtonBox::Close)->setText(_("&Close"));
	buttons->button(QDialogButtonBox::Close)->setIcon(loadIcon("GreenCheck1.png"));
	connect(buttons,&QDialogButtonBox::rejected,this,&QDialog::reject);
	layout->addWidget(buttons,0,Qt::AlignCenter);
}

void AboutDialog::showOnStartup(QWidget *parent)
{
	// show the dialog some fixed number of times every time the version changes
	const string version=gSettingsRegistry->get<string>("SeenAboutDialogVersion",{});
	const int count=gSettingsRegistry->get<int>("SeenAboutDialogCount",{});
	if(version!=REZOUND_VERSION)
	{ // different version
		CConfigFile::Writer w=gSettingsRegistry->edit();
		w.set<string>("SeenAboutDialogVersion",REZOUND_VERSION);
		w.set<int>("SeenAboutDialogCount",1);

		// if the version has changed from the previous run, then forget all window positions/sizes and splitter positions
		w.remove("Qt" DOT "SplitterPositions");
		w.remove("Qt" DOT "WindowDimensions");
	}
	else
	{ // same version, now check count or increment count
		if(count>2)
			return; // been seen 3 times already
		gSettingsRegistry->edit().set<int>("SeenAboutDialogCount",count+1);
	}

	AboutDialog dialog(parent);
	dialog.exec();
}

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

#include "../../config/common.h"
#include "qt_compat.h"

#include "AboutDialog.h"

#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QTabWidget>
#include <QVBoxLayout>

#include <CNestedDataFile/CNestedDataFile.h>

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
		QPlainTextEdit *t=new QPlainTextEdit;
		t->setReadOnly(true);
		t->setPlainText(_("*** PLEASE READ ***\n\
\n\
   Welcome to this beta stage release of ReZound.  The primary goal for this beta stage is to get feedback on what problems ReZound has running as well as adding a (not-so-well) defined list of features that I would like ReZound to have before calling it '1.0'.  Please report any problems you may have with the configure/compiling/running process to me through the bug report link on the next tab in this about dialog.\n\
   Features are growing.  I plan eventually to write a brief document on how to implement new actions/effects/edits.  I specifically designed ReZound so that it would be easy to create new actions.\n\
   If you have any suggestions about the UI or other functionality then please report them also to me through either the support link or feature request link on the next tab.  Thank you for giving ReZound a try.  I hope your experience is a good one and that you will find this application useful when you need to edit audio as I find it useful.\n\
\n\
   -- Davy\n\
		"));
		tabs->addTab(t,_("Please Read"));
	}

	{
		QWidget *w=new QWidget;
		QFormLayout *f=new QFormLayout(w);
		f->addRow(_("Author"),new QLabel("Davy Durham, ddurham@users.sourceforge.net"));
		f->addRow(_("Original Autoconfiscation"),new QLabel("Anthony Ventimiglia"));
		f->addRow(_("Additional Programming"),new QLabel("Marc Brevoort"));
		f->addRow(_("Artistic Consultant"),new QLabel("Will Jayroe"));
		f->addRow(_("Home Page"),makeLink("http://rezound.sourceforge.net"));
		f->addRow(_("Mailing List"),makeLink("http://lists.sourceforge.net/lists/listinfo/rezound-users"));
		f->addRow(_("Bug Reports"),makeLink(PACKAGE_BUGREPORT));
		f->addRow(_("Support Requests"),makeLink("http://sourceforge.net/tracker/?atid=205056&group_id=5056"));
		f->addRow(_("Feature Requests"),makeLink("http://sourceforge.net/tracker/?atid=355056&group_id=5056"));
		f->addRow(_("Also Please Read"),makeLink("http://sourceforge.net/docman/display_doc.php?docid=9886&group_id=5056"));
		tabs->addTab(w,_("About"));
	}

	{
		QWidget *w=new QWidget;
		QFormLayout *f=new QFormLayout(w);
		const pair<const char *,const char *> thanks[]={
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
	const string version=gSettingsRegistry->getValue<string>("SeenAboutDialogVersion");
	const int count=gSettingsRegistry->getValue<int>("SeenAboutDialogCount");
	if(version!=REZOUND_VERSION)
	{ // different version
		gSettingsRegistry->setValue<string>("SeenAboutDialogVersion",REZOUND_VERSION);
		gSettingsRegistry->setValue<int>("SeenAboutDialogCount",1);

		// if the version has changed from the previous run, then forget all window positions/sizes and splitter positions
		gSettingsRegistry->removeKey("SplitterPositions");
		gSettingsRegistry->removeKey("WindowDimensions");
	}
	else
	{ // same version, now check count or increment count
		if(count>2)
			return; // been seen 3 times already
		gSettingsRegistry->setValue<int>("SeenAboutDialogCount",count+1);
	}

	AboutDialog dialog(parent);
	dialog.exec();
}

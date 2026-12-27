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

#include "CueListDialog.h"

#include <map>

#include <QDialogButtonBox>
#include <QFontDatabase>
#include <QListWidget>
#include <QPushButton>
#include <QVBoxLayout>

#include <istring>

#include "CueDialog.h"
#include "rememberShow.h"
#include "settings.h"
#include "../backend/CActionParameters.h"
#include "../backend/CLoadedSound.h"
#include "../backend/CSound.h"
#include "../backend/Edits/CCueAction.h"

CueListDialog *gCueListDialog=nullptr;

static constexpr size_t NO_CUE=~size_t(0);

CueListDialog::CueListDialog(QWidget *mainWindow) :
	QDialog(mainWindow),
	m_cueList(new QListWidget),
	m_addCueActionFactory(new CAddCueActionFactory(gCueDialog)),
	m_removeCueActionFactory(new CRemoveCueActionFactory),
	m_replaceCueActionFactory(new CReplaceCueActionFactory(gCueDialog))
{
	setWindowTitle(_("Cue List"));
	resize(350,350);

	QVBoxLayout *layout=new QVBoxLayout(this);
	m_cueList->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
	layout->addWidget(m_cueList);
	connect(m_cueList,&QListWidget::itemDoubleClicked,this,&CueListDialog::onEditCue);

	QDialogButtonBox *buttons=new QDialogButtonBox;
	QPushButton *b;
	b=buttons->addButton(_("&Close"),QDialogButtonBox::AcceptRole);
	b->setIcon(loadIcon("GreenCheck1.png"));
	b->setDefault(true);
	connect(buttons,&QDialogButtonBox::accepted,this,&QDialog::accept);
	b=buttons->addButton(_("&Add"),QDialogButtonBox::ActionRole);
	connect(b,&QPushButton::clicked,this,&CueListDialog::onAddCue);
	b=buttons->addButton(_("&Remove"),QDialogButtonBox::ActionRole);
	connect(b,&QPushButton::clicked,this,&CueListDialog::onRemoveCue);
	b=buttons->addButton(_("&Edit"),QDialogButtonBox::ActionRole);
	connect(b,&QPushButton::clicked,this,&CueListDialog::onEditCue);
	layout->addWidget(buttons,0,Qt::AlignCenter);
}

CueListDialog::~CueListDialog()
{
}

int CueListDialog::exec(CLoadedSound *loadedSound)
{
	m_loadedSound=loadedSound;
	rebuildCueList();
	if(m_cueList->count()>0)
		m_cueList->setCurrentRow(0);

	rememberShow(this,"Cue List");
	const int ret=QDialog::exec();
	rememberHide(this,"Cue List");

	m_loadedSound=nullptr;
	return ret;
}

size_t CueListDialog::currentCueIndex() const
{
	const QListWidgetItem *item=m_cueList->currentItem();
	return item ? item->data(Qt::UserRole).value<qulonglong>() : NO_CUE;
}

void CueListDialog::onAddCue()
{
	CActionParameters actionParameters(nullptr);
	const size_t cueIndex=currentCueIndex();
	if(cueIndex!=NO_CUE)
	{ // start from the selected cue
		actionParameters.setValue<string>("name",m_loadedSound->sound->getCueName(cueIndex));
		actionParameters.setValue<sample_pos_t>("position",m_loadedSound->sound->getCueTime(cueIndex));
		actionParameters.setValue<bool>("isAnchored",m_loadedSound->sound->isCueAnchored(cueIndex));
	}
	else
	{
		actionParameters.setValue<string>("name","Cue1");
		actionParameters.setValue<sample_pos_t>("position",0);
		actionParameters.setValue<bool>("isAnchored",false);
	}

	m_addCueActionFactory->performAction(m_loadedSound,&actionParameters,false);
	rebuildCueList();
}

void CueListDialog::onRemoveCue()
{
	const size_t cueIndex=currentCueIndex();
	if(cueIndex==NO_CUE)
		return;

	CActionParameters actionParameters(nullptr);
	actionParameters.setValue<unsigned>("index",cueIndex);
	m_removeCueActionFactory->performAction(m_loadedSound,&actionParameters,false);
	rebuildCueList();
}

void CueListDialog::onEditCue()
{
	const size_t cueIndex=currentCueIndex();
	if(cueIndex==NO_CUE)
		return;

	CActionParameters actionParameters(nullptr);
	actionParameters.setValue<unsigned>("index",cueIndex);
	actionParameters.setValue<string>("name",m_loadedSound->sound->getCueName(cueIndex));
	actionParameters.setValue<sample_pos_t>("position",m_loadedSound->sound->getCueTime(cueIndex));
	actionParameters.setValue<bool>("isAnchored",m_loadedSound->sound->isCueAnchored(cueIndex));
	m_replaceCueActionFactory->performAction(m_loadedSound,&actionParameters,false);
	rebuildCueList();
}

void CueListDialog::rebuildCueList()
{
	const int currentRow=m_cueList->currentRow();
	m_cueList->clear();

	// list the cues in time order
	const CSound *sound=m_loadedSound->sound;
	multimap<sample_pos_t,size_t> cues;
	for(size_t t=0;t<sound->getCueCount();t++)
		cues.insert({sound->getCueTime(t),t});

	unsigned c=1;
	for(const auto &[time,index] : cues)
	{
		const string str=istring(c++,3,true)+": "+sound->getTimePosition(time,5)+(sound->isCueAnchored(index) ? " + " : " - ")+sound->getCueName(index);
		QListWidgetItem *item=new QListWidgetItem(QString::fromStdString(str),m_cueList);
		item->setData(Qt::UserRole,QVariant::fromValue<qulonglong>(index));
	}

	// restore the selected row
	if(currentRow<m_cueList->count())
		m_cueList->setCurrentRow(currentRow);
	else
		m_cueList->setCurrentRow(m_cueList->count()-1);
}

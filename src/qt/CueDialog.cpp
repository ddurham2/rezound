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

#include "CueDialog.h"

#include <QCheckBox>
#include <QFormLayout>
#include <QLineEdit>

#include <istring>

#include "StatusComm.h"
#include "../backend/CActionParameters.h"
#include "../backend/CActionSound.h"
#include "../backend/CSound.h"

CueDialog *gCueDialog=nullptr;

CueDialog::CueDialog(QWidget *mainWindow) :
	ModalDialog(mainWindow,_("Cue Properties"),ftVertical),
	m_cueName(new QLineEdit),
	m_cueTime(new QLineEdit),
	m_isAnchored(new QCheckBox(_("Anchored in Time")))
{
	QFormLayout *layout=new QFormLayout(getFrame());
	layout->addRow(_("Cue Name:"),m_cueName);
	layout->addRow(_("Cue Time:"),m_cueTime);
	m_isAnchored->setToolTip(_("Meaning That This Cue's Position Will Not Be Affected by Adding and Removing Space Within the Audio"));
	layout->addRow(m_isAnchored);
}

bool CueDialog::show(CActionSound *actionSound,CActionParameters *actionParameters)
{
	m_actionSound=actionSound;

	m_cueName->setText(QString::fromStdString(actionParameters->getValue<string>("name")));
	m_cueTime->setText(QString::fromStdString(actionSound->sound->getTimePosition(actionParameters->getValue<sample_pos_t>("position"),5,false)));
	m_isAnchored->setChecked(actionParameters->getValue<bool>("isAnchored"));
	m_cueName->setFocus();
	m_cueName->selectAll();

	if(exec())
	{
		actionParameters->setValue<string>("name",m_cueNameValue);
		actionParameters->setValue<sample_pos_t>("position",m_cueTimeValue);
		actionParameters->setValue<bool>("isAnchored",m_isAnchoredValue);
		return true;
	}
	return false;
}

void CueDialog::hide()
{
	ModalDialog::hide();
}

bool CueDialog::validateOnOkay()
{
	m_cueNameValue=istring(m_cueName->text().toStdString()).trim();
	if(m_cueNameValue=="")
		return false;

	if(m_cueNameValue.size()>=MAX_SOUND_CUE_NAME_LENGTH-1)
	{
		Error(_("Cue Name Too Long"));
		return false;
	}

	bool wasInvalid;
	m_cueTimeValue=m_actionSound->sound->getPositionFromTime(m_cueTime->text().toStdString(),wasInvalid);
	if(wasInvalid)
	{
		Error(_("Invalid Cue Time.  Format: HH:MM:SS.sssss or MM:SS.sssss"));
		return false;
	}

	m_isAnchoredValue=m_isAnchored->isChecked();
	return true;
}

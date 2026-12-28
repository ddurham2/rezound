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

#ifndef CueDialog_H__
#define CueDialog_H__

#include "../../config/common.h"
#include "qt_compat.h"

#include "ModalDialog.h"
#include "../backend/AActionDialog.h"
#include "../backend/CSound_defs.h"

class QCheckBox;
class QLineEdit;

// gets the name, time and anchoring of a cue being added or edited
class CueDialog : public ModalDialog, public AActionDialog
{
	Q_OBJECT
public:
	CueDialog(QWidget *mainWindow);

	bool show(CActionSound *actionSound,CActionParameters *actionParameters) override;
	void hide() override;
	void setTitle(const string /*title*/) override { }

protected:
	bool validateOnOkay() override;

private:
	QLineEdit *m_cueName;
	QLineEdit *m_cueTime;
	QCheckBox *m_isAnchored;

	CActionSound *m_actionSound=nullptr;
	string m_cueNameValue;
	sample_pos_t m_cueTimeValue=0;
	bool m_isAnchoredValue=false;
};

extern CueDialog *gCueDialog;

#endif

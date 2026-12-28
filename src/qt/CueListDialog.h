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

#ifndef CueListDialog_H__
#define CueListDialog_H__

#include "../../config/common.h"
#include "qt_compat.h"

#include <memory>

#include <QDialog>

class QListWidget;
class CLoadedSound;
class CAddCueActionFactory;
class CRemoveCueActionFactory;
class CReplaceCueActionFactory;

// lists a sound's cues in time order, to add, remove and edit them
class CueListDialog : public QDialog
{
	Q_OBJECT
public:
	CueListDialog(QWidget *mainWindow);
	~CueListDialog() override;

	using QDialog::exec; // this overload is in addition to the inherited one
	int exec(CLoadedSound *loadedSound);

private Q_SLOTS:
	void onAddCue();
	void onRemoveCue();
	void onEditCue();

private:
	void rebuildCueList();
	size_t currentCueIndex() const; // NIL_CUE_INDEX if none

	QListWidget *m_cueList;
	CLoadedSound *m_loadedSound=nullptr;

	unique_ptr<CAddCueActionFactory> m_addCueActionFactory;
	unique_ptr<CRemoveCueActionFactory> m_removeCueActionFactory;
	unique_ptr<CReplaceCueActionFactory> m_replaceCueActionFactory;
};

extern CueListDialog *gCueListDialog;

#endif

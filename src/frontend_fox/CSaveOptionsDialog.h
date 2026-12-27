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

#ifndef __CSaveOptionsDialog_H__
#define __CSaveOptionsDialog_H__

#include "../../config/common.h"
#include "fox_compat.h"

#include "CActionParamDialog.h"

#include "../backend/ASoundTranslator.h"

/*
 * Renders the SaveOptions a translator describes for one format.  One of
 * these is created for each format the first time it is saved.
 */
class CSaveOptionsDialog : public CActionParamDialog
{
	FXDECLARE(CSaveOptionsDialog);
public:
	CSaveOptionsDialog(FXWindow *mainWindow,const SoundFormat &format,const SaveOptions &options);
	virtual ~CSaveOptionsDialog(){}

	// options holds the values to show on entry and the user's choices on return
	bool show(SaveOptions &options);

protected:
	CSaveOptionsDialog() {}

private:
	SaveOptions builtWith; // the options the controls were created for
};

#endif

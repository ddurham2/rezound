/* 
 * Copyright (C) 2006 - David W. Durham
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

#ifndef FileActionDialogs_H__
#define FileActionDialogs_H__

#include "../../config/common.h"

#include "qt_compat.h"

#include "ActionParam/ActionParamDialog.h"

// --- new audio file --------------------

class NewAudioFileActionDialog : public ActionParamDialog
{
public:
    NewAudioFileActionDialog(QWidget *mainWindow);
    ~NewAudioFileActionDialog() override{}

	bool show(CActionSound *actionSound,CActionParameters *actionParameters) override;
};


// --- open audio file --------------------

class OpenAudioFileActionDialog : public ActionParamDialog
{
public:
    OpenAudioFileActionDialog(QWidget *mainWindow);
    ~OpenAudioFileActionDialog() override{}

	bool show(CActionSound *actionSound,CActionParameters *actionParameters) override;
};

// --- save as -----------------

class SaveAsAudioFileActionDialog : public ActionParamDialog
{
public:
    SaveAsAudioFileActionDialog(QWidget *mainWindow);
    ~SaveAsAudioFileActionDialog() override{}

	bool show(CActionSound *actionSound,CActionParameters *actionParameters) override;
};

// --- save as multiple filenames --------

class SaveAsMultipleFilesDialog : public ActionParamDialog
{
public:
    SaveAsMultipleFilesDialog(QWidget *mainWindow);
    ~SaveAsMultipleFilesDialog() override{}

protected:
	const string getExplanation() const override;
};

// --- burn to CD ------------------------

class BurnToCDDialog : public ActionParamDialog
{
	Q_OBJECT
public:
    BurnToCDDialog(QWidget *mainWindow);
    ~BurnToCDDialog() override{}

protected:
	const string getExplanation() const override;

private Q_SLOTS:
	void onDetectDeviceClicked();
};

// --- run macro dialog -------------------

class RunMacroDialog : public ActionParamDialog
{
	Q_OBJECT
public:
    RunMacroDialog(QWidget *mainWindow);
    ~RunMacroDialog() override{}

	bool show(CActionSound *actionSound,CActionParameters *actionParameters) override;

private Q_SLOTS:
	void onRemoveClicked();
};


#endif

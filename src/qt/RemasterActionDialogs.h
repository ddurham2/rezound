/* 
 * Copyright (C) 2007 - David W. Durham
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

#ifndef RemasterActionDialogs_H__
#define RemasterActionDialogs_H__

#include "../../config/common.h"
#include "qt_compat.h"

#include "ActionParam/ActionParamDialog.h"


// --- balance ------------------------

class SimpleBalanceActionDialog : public ActionParamDialog
{
public:
    SimpleBalanceActionDialog(QWidget *mainWindow);
    ~SimpleBalanceActionDialog() override{}

	bool show(CActionSound *actionSound,CActionParameters *actionParameters) override;
};

class CurvedBalanceActionDialog : public ActionParamDialog
{
public:
    CurvedBalanceActionDialog(QWidget *mainWindow);
    ~CurvedBalanceActionDialog() override{}

	bool show(CActionSound *actionSound,CActionParameters *actionParameters) override;
};



// --- monoize ------------------------

class MonoizeActionDialog : public ActionParamDialog
{
public:
    MonoizeActionDialog(QWidget *mainWindow);
    ~MonoizeActionDialog() override{}

	bool show(CActionSound *actionSound,CActionParameters *actionParameters) override;
};



// --- noise gate ------------------------

class NoiseGateDialog : public ActionParamDialog
{
public:
    NoiseGateDialog(QWidget *mainWindow);
    ~NoiseGateDialog() override{}

	const string getExplanation() const override;
};



// --- compressor ------------------------

class CompressorDialog : public ActionParamDialog
{
public:
    CompressorDialog(QWidget *mainWindow);
    ~CompressorDialog() override{}

protected:
	const string getExplanation() const override;
};



// --- normalize -------------------------

class NormalizeDialog : public ActionParamDialog
{
public:
    NormalizeDialog(QWidget *mainWindow);
    ~NormalizeDialog() override{}
};



// --- adaptive normalize ----------------

class AdaptiveNormalizeDialog : public ActionParamDialog
{
public:
    AdaptiveNormalizeDialog(QWidget *mainWindow);
    ~AdaptiveNormalizeDialog() override{}

protected:
	const string getExplanation() const override;
};



// --- mark quiet areas ------------------

class MarkQuietAreasDialog : public ActionParamDialog
{
public:
    MarkQuietAreasDialog(QWidget *mainWindow);
    ~MarkQuietAreasDialog() override{}
};



// --- shorten quiet areas ------------------

class ShortenQuietAreasDialog : public ActionParamDialog
{
public:
    ShortenQuietAreasDialog(QWidget *mainWindow);
    ~ShortenQuietAreasDialog() override{}
};



// --- resample --------------------------

class ResampleDialog : public ActionParamDialog
{
public:
    ResampleDialog(QWidget *mainWindow);
    ~ResampleDialog() override{}
};



// --- change pitch ----------------------

class ChangePitchDialog : public ActionParamDialog
{
public:
    ChangePitchDialog(QWidget *mainWindow);
    ~ChangePitchDialog() override{}
};



// --- change tempo ----------------------

class ChangeTempoDialog : public ActionParamDialog
{
public:
    ChangeTempoDialog(QWidget *mainWindow);
    ~ChangeTempoDialog() override{}
};



#endif

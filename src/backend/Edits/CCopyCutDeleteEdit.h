/* 
 * Copyright (C) 2002 - David W. Durham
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

#ifndef __CCopyCutDeleteEdit_H__
#define __CCopyCutDeleteEdit_H__


#include "../../../config/common.h"

#include "../AAction.h"


class CCopyCutDeleteEdit : public AAction
{
public:
	enum CCDType
	{
		ccdtCopy,
		ccdtCut,
		ccdtDelete
	};

	CCopyCutDeleteEdit(const AActionFactory *factory,const CActionSound *actionSound,CCDType type);
	~CCopyCutDeleteEdit() override;

protected:
	bool doActionSizeSafe(CActionSound *actionSound,bool prepareForUndo) override;
	void undoActionSizeSafe(const CActionSound *actionSound) override;
	CanUndoResults canUndo(const CActionSound *actionSound) const override;

	bool doesWarrantSaving() const override;

private:
	CCDType type;

};

// ---------------

class CCopyEditFactory : public AActionFactory
{
public:
	CCopyEditFactory(AActionDialog *channelSelectDialog);
	~CCopyEditFactory() override;

	CCopyCutDeleteEdit *manufactureAction(const CActionSound *actionSound,const CActionParameters *actionParameters) const override;
};

class CCutEditFactory : public AActionFactory
{
public:
	CCutEditFactory(AActionDialog *channelSelectDialog);
	~CCutEditFactory() override;

	CCopyCutDeleteEdit *manufactureAction(const CActionSound *actionSound,const CActionParameters *actionParameters) const override;
};

class CDeleteEditFactory : public AActionFactory
{
public:
	CDeleteEditFactory(AActionDialog *channelSelectDialog);
	~CDeleteEditFactory() override;

	CCopyCutDeleteEdit *manufactureAction(const CActionSound *actionSound,const CActionParameters *actionParameters) const override;
};

#endif

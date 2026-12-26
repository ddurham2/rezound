#ifndef __CDistortionEffect_H__
#define __CDistortionEffect_H__
#include "../../config/common.h"

class CDistortionEffect;
class CDistortionEffectFactory;

#include "../AAction.h"
#include "../CGraphParamValueNode.h"

class CDistortionEffect : public AAction
{
public:
	// curve's x's and y's should be in dBFS
	CDistortionEffect(const AActionFactory *factory,const CActionSound *actionSound,const CGraphParamValueNodeList &_curve);
	~CDistortionEffect() override;

protected:
	bool doActionSizeSafe(CActionSound *actionSound,bool prepareForUndo) override;
	void undoActionSizeSafe(const CActionSound *actionSound) override;
	CanUndoResults canUndo(const CActionSound *actionSound) const override;

private:
	CGraphParamValueNodeList curve;
};

class CDistortionEffectFactory : public AActionFactory
{
public:
	CDistortionEffectFactory(AActionDialog *channelSelectDialog,AActionDialog *dialog);
	~CDistortionEffectFactory() override;

	CDistortionEffect *manufactureAction(const CActionSound *actionSound,const CActionParameters *actionParameters) const override;
};

#endif

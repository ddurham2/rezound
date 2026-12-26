#ifndef __CVariedRepeatEffect_H__
#define __CVariedRepeatEffect_H__
#include "../../../config/common.h"

class CVariedRepeatEffect;
class CVariedRepeatEffectFactory;

#include "../AAction.h"
#include "../ALFO.h"

class CVariedRepeatEffect : public AAction
{
public:
	CVariedRepeatEffect(const AActionFactory *factory,const CActionSound *actionSound,const CLFODescription &LFODescription,float _time);
	~CVariedRepeatEffect() override;

protected:
	bool doActionSizeSafe(CActionSound *actionSound,bool prepareForUndo) override;
	void undoActionSizeSafe(const CActionSound *actionSound) override;
	CanUndoResults canUndo(const CActionSound *actionSound) const override;

private:
	CLFODescription LFODescription;
	float time;

	sample_pos_t origTotalLength;

};

class CVariedRepeatEffectFactory : public AActionFactory
{
public:
	CVariedRepeatEffectFactory(AActionDialog *channelSelectDialog,AActionDialog *dialog);
	~CVariedRepeatEffectFactory() override;

	CVariedRepeatEffect *manufactureAction(const CActionSound *actionSound,const CActionParameters *actionParameters) const override;
};

#endif

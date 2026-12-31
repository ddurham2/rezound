#ifndef UiSignals_H__
#define UiSignals_H__

#include "../../config/common.h"

#include <QObject>

/*
 * Signals for the whole user interface, which any widget can connect to (UiSignals::get()), e.g. so that the controls
 * that keep a setting of their own put it back when View -> Reset Layout is chosen.
 */
class UiSignals : public QObject
{
	Q_OBJECT
public:
	static UiSignals *get();

Q_SIGNALS:
	// View -> Reset Layout was chosen: put controls back to their defaults (emitted after the docks are reset)
	void resetLayout();

	// a level meter knob changed a setting that all the level meters show (e.g. gMaxPeakFallDelayTime)
	void meterSettingsChanged();

private:
	UiSignals() {}
};

#endif

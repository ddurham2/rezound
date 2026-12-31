#ifndef LevelMeters_H__
#define LevelMeters_H__

#include "../../config/common.h"

#include <vector>
#include <optional>
using namespace std;

#include <QWidget>
#include <QElapsedTimer>

#include "../backend/CSound_defs.h"

class ASoundPlayer;
class ASoundRecorder;
class Knob;
class QFrame;

/*
 * The level meters: one horizontal meter per channel on a dB scale, painted as one widget.
 * - The full-height fill is the RMS level; a see-through, centered bar half as high on top of it is the peak level (so
 *   it shows even when it is below the RMS level); a thin glowing bar is the held peak, which stays for a while and
 *   then falls.
 * - Each channel's height divides the space the widget has, so any number of channels fills it.
 * - The scale has a tick every 3 dB (6 when they would be too close) and labels as often as they fit, with the top of
 *   the range at the right end.
 * - On the right is the highest peak level each channel has reached; clicking there, or on "max" above it, resets
 *   them.  Moving the mouse over the meters shows the level under it.
 * - Knobs on the right set how long held peaks stay (Peaks), the RMS window (RMS Time, if the meters show RMS) and
 *   the range (Scale, which moves the top of the scale from 0 dB, e.g. to -60 dB to read a noise floor, or above
 *   0 dB).  They are stacked when there's room, otherwise side by side.  Peaks and RMS Time are remembered; View ->
 *   Reset Layout puts all three back.
 * Subclasses give it the levels on a timer (updateMeters()).
 */
class LevelMeters : public QWidget
{
public:
	LevelMeters(QWidget *parent,bool showsRMS);
	~LevelMeters() override;

	void resetGrandMaxPeakLevels();

	QSize sizeHint() const override;
	QSize minimumSizeHint() const override;

protected:
	void initialize(unsigned channelCount,bool justCleanup);

	// for updateMeters() to give each channel's levels (as amplitudes) on every update
	void setLevel(unsigned channel,sample_t RMSLevel,sample_t peakLevel);

	virtual void updateMeters()=0;

	void timerEvent(QTimerEvent *e) override;
	void paintEvent(QPaintEvent *e) override;
	void mouseMoveEvent(QMouseEvent *e) override;
	void mouseReleaseEvent(QMouseEvent *e) override;
	void leaveEvent(QEvent *e) override;
	void resizeEvent(QResizeEvent *e) override;

	virtual void RMSWindowTimeChanged() {} // the RMS Time knob changed gMeterRMSWindowTime

	// shows a tip about the knobs, the first time ever this is called
	void showKnobTipOnce();

	double m_topDB=0; // the level at the right end of the scale
	static constexpr double SCALE_SPAN_DB=60; // the scale shows this many dB below m_topDB

private:
	struct Channel
	{
		double RMSdB=-HUGE_VAL,peakdB=-HUGE_VAL,holddB=-HUGE_VAL;
		double holdTimeLeft=0; // seconds until the held peak starts falling
		sample_t grandMaxPeakLevel=0;
	};
	vector<Channel> m_channels;

	struct Geometry
	{
		QRectF bed; // the rounded panel everything is drawn on
		double meterLeft,meterRight; // the x range of the scale and the channels
		QRectF axis; // the scale's labels and ticks
		QRectF channels; // the area the channels share
		QRectF names; // the channel names, left of the channels
		QRectF readouts; // the max peak readouts, right of the channels
		double channelGap;
	};
	Geometry geometry() const;
	double xForDB(const Geometry &g,double dB) const;

	Knob *m_peaksKnob=nullptr,*m_RMSKnob=nullptr,*m_scaleKnob=nullptr;
	vector<Knob *> knobs() const;
	void layoutKnobs(); // stacked if they fit, else side by side; sets m_knobAreaWidth
	double m_knobAreaWidth=0;
	int knobsMinimumHeight() const;
	void showSettingsOnKnobs(); // from the globals they set
	void resetKnobs();

	QFrame *m_knobTip=nullptr;

	std::optional<double> m_hoverX; // where the mouse is over the meters
	int m_timerId=-1;
	QElapsedTimer m_sinceLastUpdate;
};

class PlaybackLevelMeters : public LevelMeters
{
public:
	PlaybackLevelMeters(QWidget *parent);
	~PlaybackLevelMeters() override;

	void setSoundPlayer(ASoundPlayer *soundPlayer);

protected:
	void updateMeters() override;
	void RMSWindowTimeChanged() override;

private:
	ASoundPlayer *m_soundPlayer;
};

class RecordLevelMeters : public LevelMeters
{
public:
	RecordLevelMeters(QWidget *parent);
	~RecordLevelMeters() override;

	void setSoundRecorder(ASoundRecorder *soundRecorder);

protected:
	void updateMeters() override;

private:
	ASoundRecorder *m_soundRecorder;
};

#endif

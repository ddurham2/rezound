#ifndef StereoPhaseMeters_H__
#define StereoPhaseMeters_H__

#include "../../config/common.h"

#include <vector>
#include <optional>
using namespace std;

#include <QWidget>
#include <QElapsedTimer>

#include "../backend/CSound_defs.h"

class ASoundPlayer;
class Knob;

/*
 * The stereo phase meters (goniometers): one square per pair of channels, plotting every frame played as a point, which
 * then fades, painted as one widget.
 * - Upright, as goniometers are: a sound in both channels alike (mono, or centered) is a vertical line, one only in the
 *   left channel the diagonal marked L, one only in the right the diagonal marked R, and one whose channels are
 *   opposite (out of phase) a horizontal line.  A point's height is the channels' sum (mid) and its distance left or
 *   right their difference (side): M=(L+R)/2, S=(R-L)/2.
 * - The rings are levels: a point's distance from the middle is sqrt((L^2+R^2)/2), the two channels' combined level,
 *   so the outer ring (0 dB with Scale at 0) is where a full scale mono sound reaches, a full scale sound in one channel
 *   only reaches -3 dB, and a ring every 6 dB inside is half as far out.
 * - Pointing at a square shows the direction under the pointer as an angle from the middle (0 is centered, 45 one
 *   channel only, beyond 45 out of phase) with what it means as a level difference, and the level there.
 * - Each square is as tall as the widget allows and at least MIN_SIDE; the widget asks for the width that keeps them
 *   square, so the dock widens as it is made taller.
 * - Knobs on the right set the range (Scale, which moves the outer ring's level from 0 dB, as on the other meters) and
 *   how long points take to fade (Fade, remembered).  View -> Reset Layout puts both back.
 */
class StereoPhaseMeters : public QWidget
{
	Q_OBJECT
public:
	StereoPhaseMeters(QWidget *parent);
	~StereoPhaseMeters() override;

	void setSoundPlayer(ASoundPlayer *soundPlayer);

	QSize sizeHint() const override;
	QSize minimumSizeHint() const override;

protected:
	void timerEvent(QTimerEvent *e) override;
	void paintEvent(QPaintEvent *e) override;
	void mouseMoveEvent(QMouseEvent *e) override;
	void leaveEvent(QEvent *e) override;
	void resizeEvent(QResizeEvent *e) override;

private:
	static constexpr int MIN_SIDE=100;

	unsigned pairCount() const;
	int sideFor(int height) const; // a square's side when the widget is height tall
	vector<QRectF> squares() const;
	QString channelName(unsigned channel) const;

	ASoundPlayer *m_soundPlayer=nullptr;
	unsigned m_channelCount=0;
	int m_timerId=-1;
	QElapsedTimer m_sinceLastUpdate;
	vector<sample_t> m_sampling;

	// how bright each pixel of each square is, 0 to 1 (side*side each)
	vector<vector<float>> m_brightness;
	int m_brightnessSide=0;

	double m_topDB=0; // the level of the outer ring

	Knob *m_scaleKnob=nullptr,*m_fadeKnob=nullptr;
	vector<Knob *> knobs() const;
	double m_knobAreaWidth=0;
	void showSettingsOnKnobs();
	void resetKnobs();

	std::optional<QPointF> m_hover;
};

#endif

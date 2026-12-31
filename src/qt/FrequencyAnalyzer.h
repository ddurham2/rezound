#ifndef FrequencyAnalyzer_H__
#define FrequencyAnalyzer_H__

#include "../../config/common.h"

#include <vector>
#include <optional>
using namespace std;

#include <QWidget>
#include <QElapsedTimer>

class ASoundPlayer;
class Knob;
struct FrequencyAnalyzerGeometry;

/*
 * The frequency analyzer: the spectrum of what is playing, painted as one widget.
 * - Frequency runs left to right on a logarithmic scale from 20 Hz to 20 kHz (or half the sample rate, if lower), with a
 *   faint line at each 1-9 times a power of ten and labels (20, 50, 100, 1k, 2k, ...) as often as they fit.  Level is
 *   vertical in dBFS, with a line every 6 or 12 dB.
 * - The spectrum comes from ASoundPlayer::getFrequencySpectrum(), whose resolution is set by its FFT (about 5.4 Hz per
 *   bin) and not by the width here: each pixel column shows the loudest bin within the frequencies it covers, and where
 *   a column is narrower than a bin (at the low end), the level between the two nearest bins.  So a steady tone reads
 *   its level in dBFS at any width.  (Noise spreads over many bins, so each reads lower than the noise's overall level.)
 * - The levels are filled in the level meters' colors, with each frequency's held peak as a line above, which stays
 *   for a while and then falls.
 * - Moving the mouse over it shows the frequency and the level there.
 * - Knobs on the right set the range (Scale, which moves the top of the scale from 0 dB, as on the level meters) and how
 *   long peaks are held (Peaks, remembered).  View -> Reset Layout puts both back.
 */
class FrequencyAnalyzer : public QWidget
{
	Q_OBJECT
public:
	FrequencyAnalyzer(QWidget *parent);
	~FrequencyAnalyzer() override;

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
	using Geometry=FrequencyAnalyzerGeometry;
	Geometry geometry() const;
	double lowFrequency() const;
	double highFrequency() const;
	double xForFrequency(const Geometry &g,double frequency) const;
	double frequencyAtX(const Geometry &g,double x) const;
	double yForDB(const Geometry &g,double dB) const;

	// the level of each pixel column of the plot, from levels per bin (in dB)
	void columnLevels(const Geometry &g,const vector<float> &binDB,vector<double> &columns) const;

	ASoundPlayer *m_soundPlayer=nullptr;
	int m_timerId=-1;
	QElapsedTimer m_sinceLastUpdate;

	// per frequency bin
	vector<float> m_amplitudes;
	vector<float> m_levelDB,m_holdDB,m_holdTimeLeft;
	double m_binHz=0;
	bool m_haveSpectrum=false;

	double m_topDB=0; // the level at the top of the scale
	static constexpr double SCALE_SPAN_DB=96; // the scale shows this many dB below m_topDB

	Knob *m_scaleKnob=nullptr,*m_peaksKnob=nullptr;
	vector<Knob *> knobs() const;
	double m_knobAreaWidth=0;
	void showSettingsOnKnobs();
	void resetKnobs();

	std::optional<QPointF> m_hover; // where the mouse is over the plot
};

#endif

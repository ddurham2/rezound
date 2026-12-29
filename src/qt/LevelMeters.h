#ifndef LevelMeters_H__
#define LevelMeters_H__

#include "../../config/common.h"

#include <vector>
using namespace std;

#include <QWidget>
#include <QLabel>
#include <QEvent>

class ASoundPlayer;
class ASoundRecorder;
class LevelMeter;
class BalanceMeter;

class LevelMeters : public QWidget
{
	//Q_OBJECT
public:
	LevelMeters(QWidget *parent);
	~LevelMeters() override;

	bool eventFilter(QObject *watched, QEvent *event) override;

//public Q_SLOTS:

	void resetGrandMaxPeakLevels();

protected:

	void initialize(unsigned channelCount,bool justCleanup);

	void timerEvent(QTimerEvent *e) override;

/*
	void resizeEvent(QResizeEvent *e);
*/
/*
	void setGeometry(const QRect &r);
*/

protected:
	virtual void updateMeters()=0;

	vector<LevelMeter *> m_levelMeters;
	vector<BalanceMeter *> m_balanceMeters;

private:
	int levelMeterTickCount;
	QWidget *labelContainer;
	bool m_relabelPending=false; // recreateLevelLabels() is queued to run once the current resizing is done

	QLabel *grandMaxPeakLevelLabel;
	//QLabel *balanceMetersRightMargin;

	int m_timerId;


	bool recreateLevelLabels(int containerWidth);
};

class PlaybackLevelMeters : public LevelMeters
{
public:
	PlaybackLevelMeters(QWidget *parent);
	~PlaybackLevelMeters() override;

	void setSoundPlayer(ASoundPlayer *soundPlayer);

protected:
	void updateMeters() override;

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

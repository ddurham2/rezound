#include "ModalDialog.h"

#include <QProgressBar>

#include <vector>
using namespace std;

#include "settings.h"
#include "../backend/CSound_defs.h"
#include "../backend/ASoundRecorder.h"
#include "../backend/AStatusComm.h"

#include <math.h>

#include <istring>

#include "../backend/unit_conv.h"

#include "LevelMeters.h"

#define STATUS_UPDATE_TIME 100 /* if you change this, then consider changing the blink frequency in the timer event */

#include "ui_RecordDialogContent.h"
class RecordDialog : public ModalDialog, private Ui::RecordDialogContent
{
	Q_OBJECT
public:
	RecordDialog(QWidget *parent) :
		ModalDialog(parent,_("Record"))
	{
		Ui::RecordDialogContent::setupUi(getFrame());

		levelMeters=new RecordLevelMeters(metersFrame);
		metersFrame->setLayout(new QVBoxLayout);
		metersFrame->layout()->addWidget(levelMeters);

		QMetaObject::connectSlotsByName(this);
		connect(addAnchoredCueButton,&QPushButton::clicked,this,&RecordDialog::on_addCueButton_clicked);
	}

	~RecordDialog() override
	{
	}


	using QDialog::exec; // this overload is in addition to the inherited one
	int exec(ASoundRecorder *_recorder)
	{
		recorder=_recorder;
		clearClipCount();

		// ??? should find name (using a method on CSound) that finds the first available number or 1 more than the max actually
		cueNumberSpinBox->setValue(1);

		levelMeters->setSoundRecorder(recorder);

		on_stopButton_clicked(); // to clear status labels

		try
		{
			statusTimerID=startTimer(STATUS_UPDATE_TIME);

			// ??? might wanna use rememberShow or some base method
			if(QDialog::exec() && recorder->getRecordedLength()>0)
			{
				killTimer(statusTimerID);
				levelMeters->setSoundRecorder(nullptr);
				return true;
			}
			killTimer(statusTimerID);
			levelMeters->setSoundRecorder(nullptr);
			return false;
		}
		catch(...)
		{	
			killTimer(statusTimerID);
			levelMeters->setSoundRecorder(nullptr);
			throw;
		}
	}

protected:

	/*override*/ bool validateOnOkay() override
	{
		return true;
	}

	void timerEvent(QTimerEvent *e) override
	{
		if(e->timerId()!=statusTimerID)
		{
			ModalDialog::timerEvent(e);
			return;
		}

		// see about setting fixed sized labels to avoid layout every timer tick ???

		clipCountLabel->setText((_("Clip Count: ")+istring(recorder->clipCount)).c_str());

		recordedLengthStatusLabel->setText(recorder->getRecordedLengthS().c_str());
		recordedSizeStatusLabel->setText(recorder->getRecordedSizeS().c_str());

		if(recorder->isStarted())
			recordLimitStatusLabel->setText(recorder->getRecordLimitS().c_str());
		else
			recordLimitStatusLabel->setText("");


		if(blinkCounter%10==0)
		{ // do something every ten frames
			bool on=((blinkCounter/10)%2)==0;

			// handle the red recording LED
			recordingLED->setPixmap(loadPixmap((recorder->isStarted() && !recorder->isWaitingForThreshold() && on) ? "RedLED1.png" : "OffLED1.png"));

			// handle the yellow waiting LED
			waitingForThresholdLED->setPixmap(loadPixmap((recorder->isWaitingForThreshold() && on) ? "YellowLED1.png" : "OffLED1.png"));
		}

		blinkCounter++;

		// display the current DC Offset
		const unsigned channelCount=recorder->getChannelCount();
			// get greatest abs DCOffset
		sample_t DCOffset=recorder->getDCOffset(0);
		for(unsigned i=1;i<channelCount;i++)
		{
			if(fabs((double)recorder->getDCOffset(i))>fabs((double)DCOffset))
				DCOffset=recorder->getDCOffset(i);
		}
		// (the form labels this field already)
		DCOffsetLabel->setText((istring(amp_to_dBFS(DCOffset))+"dBFS").c_str());
	}

private Q_SLOTS:
	void on_startButton_clicked()
	{
		blinkCounter=0;
		clearClipCount();
		recorder->start(getStartThreshold(),getMaxDuration());
	}

	void on_stopButton_clicked()
	{
		blinkCounter=0;
		recorder->stop();
	}

	void on_redoButton_clicked()
	{
		recorder->redo(getMaxDuration());
		clearClipCount();
	}

	void on_addCueButton_clicked()
	{
		try
		{
			if(cueNumberSpinBox->value()==-1)
				recorder->addCueNow(cuePrefixEdit->text().toStdString(),sender()==addAnchoredCueButton);
			else
			{
				recorder->addCueNow((cuePrefixEdit->text().toStdString()+istring(cueNumberSpinBox->value())),sender()==addAnchoredCueButton);
				cueNumberSpinBox->setValue(cueNumberSpinBox->value()+1);
			}
		}
		catch(exception &e)
		{
			Error(e.what());
		}
	}

	void on_resetClipCountButton_clicked()
	{
		clearClipCount();
	}

	void on_DCOffsetCompensateButton_clicked()
	{
		recorder->compensateForDCOffset();
	}

private:
	ASoundRecorder *recorder;
	RecordLevelMeters *levelMeters;
	int statusTimerID;
	int blinkCounter;
	int blinkTimerID;
	vector<QProgressBar *> meters;

	sample_pos_t getMaxDuration()
	{
		if(limitDurationCheckBox->isChecked())
		{
			const sample_pos_t d=(sample_pos_t)((sample_fpos_t)durationSpinBox->value()/1000.0*recorder->getSound()->getSampleRate());
			if(d==0)
			{
				limitDurationCheckBox->setChecked(false);
				return NIL_SAMPLE_POS;
			}
			return d;
		}
		return NIL_SAMPLE_POS;
	}

	double getStartThreshold()
	{
		if(beginOnThresholdCheckBox->isChecked())
		{
			const double startThreshold=thresholdSpinBox->value();
			return startThreshold;
		}
		return 1.0; // no threshold (>0 is no threshold)
	}

	void clearClipCount()
	{
		recorder->clipCount=0;
		clipCountLabel->setText((istring(_("Clip Count: "))+"0").c_str());
	}

};

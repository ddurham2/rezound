#ifndef ProgressDialog_H__
#define ProgressDialog_H__

#include "../../config/common.h"

#include <string>
using namespace std;

#include <QDialog>
#include <QCloseEvent>
#include <QElapsedTimer>
#include <QThread>
#include <QApplication>

#include "ui_ProgressDialog.h"
class ProgressDialog : public QDialog, private Ui::ProgressDialog
{
	Q_OBJECT

public:
    ProgressDialog(QWidget * parent , const string title, bool showCancelButton) :
		QDialog(parent),
		isCancelled(false)
	{
		setupUi(this);

		setWindowTitle(title.c_str());

		cancelButton->setVisible(showCancelButton);

		// The action runs on the GUI thread and setProgress() processes events so this dialog
		// can paint and its Cancel button can be clicked; being application modal keeps those
		// events from reaching anything else (starting another action, editing the sound), as
		// FOX's runModalWhileEvents() did.
		setWindowModality(Qt::ApplicationModal);

		shownTime.start();
	}

    ~ProgressDialog() override
	{
	}

	void setProgress(int progress,const string timeElapsed,const string timeRemaining)
	{
		progressBar->setValue(progress);
		timeElapsedLabel->setText(timeElapsed.c_str());
		timeRemainingLabel->setText(timeRemaining.c_str());
		QApplication::processEvents();
	}

	// shows a full bar, and keeps the dialog up until it has been showing for at least minimumMs, so that a quick
	// action's dialog can be seen instead of flashing (or never getting painted at all)
	void finish(qint64 minimumMs)
	{
		if(shownTime.elapsed()>=minimumMs)
			return;
		progressBar->setValue(progressBar->maximum());
		timeRemainingLabel->setText("");
		while(shownTime.elapsed()<minimumMs)
		{
			// paint, but leave the user's keys and clicks queued until the dialog is gone rather than giving them to
			// this modal dialog
			QApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
			QThread::msleep(5);
		}
	}

	bool isCancelled;

protected:
	// Escape or closing the window means Cancel if there is a Cancel button; otherwise the
	// dialog stays until the action finishes
	void reject() override
	{
		if(cancelButton->isVisible())
			isCancelled=true;
	}
	void closeEvent(QCloseEvent *e) override
	{
		e->ignore();
		reject();
	}

private Q_SLOTS:

	void on_cancelButton_clicked()
	{
		isCancelled=true;
	}

private:
	QElapsedTimer shownTime; // since the dialog was created and shown
};

#endif

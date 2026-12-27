#ifndef SoundListWindow_H__
#define SoundListWindow_H__

#include "../../config/common.h"

#include "ui_SoundListWindow.h"

class SoundWindow;

class SoundListWindow : public QWidget, private Ui::SoundListWindow
{
	Q_OBJECT

public:
    SoundListWindow(QWidget * parent = nullptr);
    ~SoundListWindow() override;

	void rebuildSoundWindowList();

	void switchToWindow(int index);

    void switchToWindow(SoundWindow *window);

protected:
	// this makes the initial size of the top doc area sane
	QSize sizeHint() const override;


private Q_SLOTS:
	void on_loadedSoundsList_currentItemChanged(QTreeWidgetItem *currentItem,QTreeWidgetItem *previous);

private:
};

#endif

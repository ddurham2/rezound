#ifndef MainWindow_H__
#define MainWindow_H__

#include "../../config/common.h"

#include <QMainWindow>
#include <QVBoxLayout>
#include <QStackedLayout>
#include <QHash>

#include <string>
#include <map>
#include <vector>
using namespace std;

class AActionFactory;
class CDataTree;
class ASoundPlayer;

// docked
//class TransportWindow;
//class MiscControlsWindow;
class LoadedSoundsTabBar;
//class CPlaybackLevelMeters;
//class CStereoPhaseMeters;
//class CFrequencyAnalyzer;

#include "RezAction.h"

#include "ui_MainWindow.h"
class MainWindow : public QMainWindow, private Ui::MainWindow
{
	Q_OBJECT

public:
    MainWindow(QWidget * parent = nullptr);
    ~MainWindow() override;

	void backendInitialized();
	void createMenus();

	QLayout *getSoundWindowLayout() { return contentFrame->layout(); }
	LoadedSoundsTabBar *loadedSoundsTabBar() { return m_loadedSoundsTabBar; }
    MiscControlsWindow *miscControlsWindow() { return m_miscControlsWindow; }
    PlaybackLevelMeters *levelMeters() { return m_levelMeters; }
    StereoPhaseMeters *stereoPhaseMeters() { return m_stereoPhaseMeters; }
    FrequencyAnalyzer *frequencyAnalyzer() { return m_frequencyAnalyzer; }

	void positionShuttleGivenSpeed(double seekSpeed,const string shuttleControlScalar,bool springBack);

	void restoreDockState();

	void switchToWindow(int index);

	void setSoundPlayerForMeters(ASoundPlayer *player);

protected:
	bool eventFilter(QObject *watched,QEvent *event) override;
	void showEvent(QShowEvent *e) override;
	void closeEvent(QCloseEvent *e) override;
	void timerEvent(QTimerEvent *ev) override;

private Q_SLOTS:

	/*
	//void button1Clicked()
	void on_pushButton_clicked()
	{
		//lineEdit->insert("hello world");
	}
	*/

	//void on_action_Open_triggered();
	//void on_action_Quit_triggered();

	void onViewMenu_aboutToShow();
	void resetLayout();
	void setDefaultDockSizes();
	static QSize preferredDockSize(const QDockWidget *dock);

	void onRezAction_triggered();

private:
	int m_recordMacroTimerID;

	// docked windows
	//TransportWindow *m_transportWindow;
	//MiscControlsWindow *m_miscControlsWindow;
	LoadedSoundsTabBar *m_loadedSoundsTabBar=nullptr;
	//CPlaybackLevelMeters  *m_levelMeters;
	//CStereoPhaseMeters *m_stereoPhaseMeters;
	//CFrequencyAnalyzer *m_frequencyAnalyzer;

	//AActionFactory *openAudioFileFactory;
	QAction *m_lastToolbarsMenuAction;

	bool m_resetLayoutWhenShown=false;
	QHash<QDockWidget *,QSize> m_preferredDockSizes; // of the docks that don't expand, as last seen (see eventFilter())

	// each docked window and the area it starts in, in the order the form adds them (for resetLayout())
	vector<pair<QDockWidget *,Qt::DockWidgetArea> > m_defaultDockAreas;

	friend class RecentActionsMenu;
    vector<RezAction *> m_recentActions;


    friend class MiscControlsWindow;
    map<const string,RezAction *> actionRegistry;
    void registerAction(RezAction *action);
	void buildActionMap();
	void buildMenu(QMenu *menu,const CDataTree *menuLayoutFile,const string menuKey,const string actionName);
	void buildLADSPAMenus();


	void setupKeyBindings();

};

#endif

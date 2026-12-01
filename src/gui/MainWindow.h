// Finestra principale TempMonitor (FLTK)
#pragma once

#include "core/Monitor.h"

#include <FL/Fl_Double_Window.H>

#include <cstdint>
#include <string>
#include <vector>

class Fl_Menu_Bar;
class Fl_Button;
class Fl_Light_Button;
class Fl_Check_Button;
class Fl_Spinner;
class Fl_Tabs;
class Fl_Group;
class Fl_Box;
class Fl_Choice;
class Fl_Input;
class Fl_Browser;
class Fl_Hold_Browser;
class Fl_Value_Input;
class Fl_Widget;
class SensorTable;
class ChartWidget;

class MainWindow : public Fl_Double_Window {
public:
    explicit MainWindow(tmon::Monitor& monitor);
    ~MainWindow() override;

    void loadSettings();
    void saveSettings();

private:
    template <void (MainWindow::*M)()>
    static void thunk(Fl_Widget*, void* d)
    {
        (static_cast<MainWindow*>(d)->*M)();
    }
    static void timerCb(void* d);

    // costruzione
    void buildMenu();
    void buildToolbar();
    void buildSensorsTab(int x, int y, int w, int h);
    void buildChartTab(int x, int y, int w, int h);
    void buildLogTab(int x, int y, int w, int h);
    void buildScheduleTab(int x, int y, int w, int h);
    void buildTriggerTab(int x, int y, int w, int h);
    void buildEventsTab(int x, int y, int w, int h);

    // aggiornamento periodico
    void refresh();
    void refreshChart();
    void refreshStatus();
    void refreshEvents();
    void refreshTriggerList(bool force);
    void rebuildTriggerSensorChoice();

    // azioni
    void onClose();
    void onRescan();
    void onInterval();
    void onHistoryHours();
    void onSimulated();
    void onManualLog();
    void onAlarm();
    void onSelectionChanged();
    void onChartAllOn() { setAll(true, true); }
    void onChartAllOff() { setAll(true, false); }
    void onLogAllOn() { setAll(false, true); }
    void onLogAllOff() { setAll(false, false); }
    void setAll(bool chart, bool on);
    void onResetStats();
    void onBrowseDir();
    void onOpenDir();
    void onApplyLog();
    void onSchedEnabled();
    void onSchedSelect();
    void onSchedAdd();
    void onSchedUpdate();
    void onSchedDelete();
    void onTrigEnabled();
    void onTrigSelect();
    void onTrigAdd();
    void onTrigUpdate();
    void onTrigDelete();
    void onExportHistory();
    void onExportEvents();
    void onClearEvents();
    void onSaveSettings();
    void onAbout();
    void onQuit();

    // utilità
    tmon::LogConfig logConfigFromWidgets();
    void logConfigToWidgets(const tmon::LogConfig& c);
    bool schedFromEditor(tmon::ScheduleEntry& e);
    void schedToEditor(const tmon::ScheduleEntry& e);
    void pushSchedule();
    void refreshScheduleList();
    bool trigFromEditor(tmon::TriggerRule& r);
    void trigToEditor(const tmon::TriggerRule& r);
    void pushTriggers();
    std::string sensorName(const std::string& id) const;
    bool askSavePath(const char* title, const char* defName, std::string& path);

    tmon::Monitor& mon_;

    Fl_Menu_Bar* menu_ = nullptr;
    Fl_Button* btnRescan_ = nullptr;
    Fl_Spinner* spInterval_ = nullptr;
    Fl_Spinner* spHistory_ = nullptr;
    Fl_Check_Button* chkSim_ = nullptr;
    Fl_Light_Button* btnManualLog_ = nullptr;
    Fl_Button* btnAlarm_ = nullptr;
    Fl_Tabs* tabs_ = nullptr;

    SensorTable* table_ = nullptr;

    Fl_Group* grpChart_ = nullptr;
    Fl_Choice* chWindow_ = nullptr;
    Fl_Check_Button* chkPause_ = nullptr;
    ChartWidget* chart_ = nullptr;

    Fl_Input* inDir_ = nullptr;
    Fl_Input* inPrefix_ = nullptr;
    Fl_Spinner* spLogInterval_ = nullptr;
    Fl_Choice* chSep_ = nullptr;
    Fl_Choice* chDec_ = nullptr;
    Fl_Spinner* spDecimals_ = nullptr;
    Fl_Check_Button* chkDaily_ = nullptr;
    Fl_Check_Button* chkEvents_ = nullptr;
    Fl_Box* boxLogStatus_ = nullptr;

    Fl_Check_Button* chkSchedEnabled_ = nullptr;
    Fl_Hold_Browser* brSched_ = nullptr;
    Fl_Check_Button* chkDay_[7] = {};
    Fl_Input* inStart_ = nullptr;
    Fl_Input* inEnd_ = nullptr;
    Fl_Check_Button* chkSchedOn_ = nullptr;
    Fl_Box* boxSchedState_ = nullptr;

    Fl_Check_Button* chkTrigEnabled_ = nullptr;
    Fl_Hold_Browser* brTrig_ = nullptr;
    Fl_Choice* chTrigSensor_ = nullptr;
    Fl_Choice* chTrigCond_ = nullptr;
    Fl_Value_Input* viThreshold_ = nullptr;
    Fl_Value_Input* viHyst_ = nullptr;
    Fl_Spinner* spMinDur_ = nullptr;
    Fl_Check_Button* chkTrigOn_ = nullptr;
    Fl_Check_Button* chkTrigLog_ = nullptr;
    Fl_Spinner* spPre_ = nullptr;
    Fl_Spinner* spPost_ = nullptr;
    Fl_Check_Button* chkTrigAlarm_ = nullptr;

    Fl_Browser* brEvents_ = nullptr;
    Fl_Box* status_ = nullptr;

    // stato GUI
    tmon::Schedule sched_;
    std::vector<tmon::TriggerRule> trig_;
    bool trigEnabled_ = true;
    std::vector<std::string> trigSensorIds_;
    std::string sensorSig_;
    std::string trigSig_;
    std::uint64_t lastEventSeq_ = 0;
    std::uint64_t lastAlarmSeq_ = 0;
    bool blink_ = false;
    std::string statusText_, logStatusText_, schedStateText_;
};

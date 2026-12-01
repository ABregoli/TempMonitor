#include "MainWindow.h"

#include "ChartWidget.h"
#include "SensorTable.h"
#include "core/TimeUtil.h"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Browser.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Check_Button.H>
#include <FL/Fl_Choice.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Hold_Browser.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_Light_Button.H>
#include <FL/Fl_Menu_Bar.H>
#include <FL/Fl_Native_File_Chooser.H>
#include <FL/Fl_Preferences.H>
#include <FL/Fl_Spinner.H>
#include <FL/Fl_Tabs.H>
#include <FL/Fl_Value_Input.H>
#include <FL/fl_ask.H>
#include <FL/filename.H>

#include <algorithm>
#include <cstdio>
#include <set>

using namespace tmon;

namespace {

const int WW = 1120, WH = 740;
const int TAB_LABEL_H = 26;

const struct {
    const char* label;
    int seconds;
} kWindows[] = {{"1 minuto", 60},    {"5 minuti", 300},   {"15 minuti", 900}, {"30 minuti", 1800}, {"1 ora", 3600},
                {"3 ore", 10800},     {"6 ore", 21600},    {"12 ore", 43200},  {"24 ore", 86400}};

// Le voci di menu FLTK interpretano '/', '&', '_' e '\\': vanno protette
std::string menuEscape(const std::string& s)
{
    std::string o;
    for (char c : s) {
        if (c == '/' || c == '\\' || c == '_') o += '\\';
        if (c == '&') o += '&';
        o += c;
    }
    return o;
}

// Le righe di Fl_Browser interpretano i codici '@': "@." disattiva la formattazione per la colonna
std::string col(const std::string& s, const char* fmt = "") { return std::string(fmt) + "@." + s; }

Fl_Box* filler(int x, int y, int w, int h)
{
    Fl_Box* b = new Fl_Box(x, y, w, h);
    b->box(FL_NO_BOX);
    return b;
}

Fl_Box* helpBox(int x, int y, int w, int h, const char* text)
{
    Fl_Box* b = new Fl_Box(x, y, w, h, text);
    b->align(FL_ALIGN_LEFT | FL_ALIGN_TOP | FL_ALIGN_INSIDE | FL_ALIGN_WRAP);
    b->labelsize(12);
    b->labelcolor(FL_DARK3);
    return b;
}

}  // namespace

// ===========================================================================
MainWindow::MainWindow(Monitor& monitor) : Fl_Double_Window(WW, WH, "TempMonitor - Monitoraggio temperature"), mon_(monitor)
{
    begin();
    buildMenu();
    buildToolbar();

    tabs_ = new Fl_Tabs(0, 66, WW, WH - 66 - 26);
    int cy = 66 + TAB_LABEL_H, ch = WH - 66 - 26 - TAB_LABEL_H;
    buildSensorsTab(0, cy, WW, ch);
    buildChartTab(0, cy, WW, ch);
    buildLogTab(0, cy, WW, ch);
    buildScheduleTab(0, cy, WW, ch);
    buildTriggerTab(0, cy, WW, ch);
    buildEventsTab(0, cy, WW, ch);
    tabs_->end();

    status_ = new Fl_Box(0, WH - 24, WW, 24);
    status_->box(FL_THIN_DOWN_BOX);
    status_->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE | FL_ALIGN_CLIP);
    status_->labelsize(12);
    end();

    resizable(tabs_);
    size_range(940, 620);
    callback(thunk<&MainWindow::onClose>, this);
    Fl::add_timeout(0.5, timerCb, this);
}

MainWindow::~MainWindow() { Fl::remove_timeout(timerCb, this); }

// --- costruzione ------------------------------------------------------------

void MainWindow::buildMenu()
{
    menu_ = new Fl_Menu_Bar(0, 0, WW, 25);
    menu_->box(FL_FLAT_BOX);
    menu_->add("&File/Esporta storico CSV...", FL_COMMAND + 'e', thunk<&MainWindow::onExportHistory>, this);
    menu_->add("&File/Esporta eventi CSV...", 0, thunk<&MainWindow::onExportEvents>, this, FL_MENU_DIVIDER);
    menu_->add("&File/Salva impostazioni", FL_COMMAND + 's', thunk<&MainWindow::onSaveSettings>, this, FL_MENU_DIVIDER);
    menu_->add("&File/Esci", FL_COMMAND + 'q', thunk<&MainWindow::onQuit>, this);
    menu_->add("&Sensori/Riscansiona", FL_F + 5, thunk<&MainWindow::onRescan>, this);
    menu_->add("&Sensori/Azzera statistiche", 0, thunk<&MainWindow::onResetStats>, this);
    menu_->add("&Aiuto/Informazioni...", 0, thunk<&MainWindow::onAbout>, this);
}

void MainWindow::buildToolbar()
{
    Fl_Group* tb = new Fl_Group(0, 25, WW, 40);
    btnRescan_ = new Fl_Button(8, 32, 140, 26, "Riscansiona sensori");
    btnRescan_->callback(thunk<&MainWindow::onRescan>, this);

    spInterval_ = new Fl_Spinner(290, 32, 70, 26, "Campionamento [s]:");
    spInterval_->type(FL_FLOAT_INPUT);
    spInterval_->range(0.2, 3600);
    spInterval_->step(0.5);
    spInterval_->format("%.1f");
    spInterval_->value(1.0);
    spInterval_->callback(thunk<&MainWindow::onInterval>, this);

    spHistory_ = new Fl_Spinner(460, 32, 60, 26, "Storico [h]:");
    spHistory_->type(FL_INT_INPUT);
    spHistory_->range(1, 168);
    spHistory_->step(1);
    spHistory_->value(6);
    spHistory_->callback(thunk<&MainWindow::onHistoryHours>, this);

    chkSim_ = new Fl_Check_Button(535, 32, 140, 26, "Sensori simulati");
    chkSim_->callback(thunk<&MainWindow::onSimulated>, this);

    btnManualLog_ = new Fl_Light_Button(685, 32, 130, 26, "Log manuale");
    btnManualLog_->selection_color(FL_GREEN);
    btnManualLog_->callback(thunk<&MainWindow::onManualLog>, this);

    btnAlarm_ = new Fl_Button(825, 32, 240, 26, "Nessun allarme");
    btnAlarm_->callback(thunk<&MainWindow::onAlarm>, this);
    btnAlarm_->deactivate();

    tb->resizable(filler(1080, 32, 10, 26));
    tb->end();
}

void MainWindow::buildSensorsTab(int x, int y, int w, int h)
{
    Fl_Group* g = new Fl_Group(x, y, w, h, "Sensori");
    table_ = new SensorTable(x + 6, y + 6, w - 12, h - 50);
    table_->onSelectionChanged = [this] { onSelectionChanged(); };

    int by = y + h - 38;
    Fl_Group* row = new Fl_Group(x, by, w, 30);
    (new Fl_Button(x + 6, by, 120, 28, "Grafico: tutti"))->callback(thunk<&MainWindow::onChartAllOn>, this);
    (new Fl_Button(x + 130, by, 130, 28, "Grafico: nessuno"))->callback(thunk<&MainWindow::onChartAllOff>, this);
    (new Fl_Button(x + 280, by, 100, 28, "Log: tutti"))->callback(thunk<&MainWindow::onLogAllOn>, this);
    (new Fl_Button(x + 384, by, 110, 28, "Log: nessuno"))->callback(thunk<&MainWindow::onLogAllOff>, this);
    (new Fl_Button(x + 514, by, 150, 28, "Azzera statistiche"))->callback(thunk<&MainWindow::onResetStats>, this);
    helpBox(x + 680, by + 6, 420, 22, "Clic sulle caselle per scegliere i sensori da graficare e da registrare.");
    row->resizable(filler(x + w - 12, by, 6, 28));
    row->end();

    g->resizable(table_);
    g->end();
}

void MainWindow::buildChartTab(int x, int y, int w, int h)
{
    grpChart_ = new Fl_Group(x, y, w, h, "Grafico");
    Fl_Group* row = new Fl_Group(x, y + 6, w, 28);
    chWindow_ = new Fl_Choice(x + 80, y + 6, 130, 26, "Finestra:");
    for (const auto& wnd : kWindows) chWindow_->add(wnd.label);
    chWindow_->value(1);
    chWindow_->callback(thunk<&MainWindow::refreshChart>, this);
    chkPause_ = new Fl_Check_Button(x + 225, y + 6, 90, 26, "Pausa");
    helpBox(x + 330, y + 12, 600, 20, "Passa il mouse sul grafico per leggere i valori. Linee tratteggiate = soglie dei trigger.");
    row->resizable(filler(x + w - 12, y + 6, 6, 26));
    row->end();

    chart_ = new ChartWidget(x + 6, y + 40, w - 12, h - 46);
    grpChart_->resizable(chart_);
    grpChart_->end();
}

void MainWindow::buildLogTab(int x, int y, int w, int h)
{
    Fl_Group* g = new Fl_Group(x, y, w, h, "Log CSV");
    int lx = x + 210, yy = y + 20;

    inDir_ = new Fl_Input(lx, yy, 640, 26, "Cartella:");
    (new Fl_Button(lx + 650, yy, 100, 26, "Sfoglia..."))->callback(thunk<&MainWindow::onBrowseDir>, this);
    (new Fl_Button(lx + 755, yy, 130, 26, "Apri cartella"))->callback(thunk<&MainWindow::onOpenDir>, this);
    yy += 36;
    inPrefix_ = new Fl_Input(lx, yy, 250, 26, "Prefisso file:");
    yy += 36;
    spLogInterval_ = new Fl_Spinner(lx, yy, 90, 26, "Intervallo righe [s]:");
    spLogInterval_->type(FL_FLOAT_INPUT);
    spLogInterval_->range(0.2, 86400);
    spLogInterval_->step(1);
    spLogInterval_->format("%.1f");
    spLogInterval_->value(1);
    yy += 36;
    chSep_ = new Fl_Choice(lx, yy, 220, 26, "Separatore campi:");
    chSep_->add("; (punto e virgola)");
    chSep_->add(", (virgola)");
    chSep_->add("Tabulazione");
    chSep_->value(0);
    yy += 36;
    chDec_ = new Fl_Choice(lx, yy, 220, 26, "Separatore decimale:");
    chDec_->add(", (virgola)");
    chDec_->add(". (punto)");
    chDec_->value(0);
    yy += 36;
    spDecimals_ = new Fl_Spinner(lx, yy, 70, 26, "Decimali:");
    spDecimals_->type(FL_INT_INPUT);
    spDecimals_->range(0, 4);
    spDecimals_->value(2);
    yy += 36;
    chkDaily_ = new Fl_Check_Button(lx, yy, 400, 26, "Nuovo file a ogni cambio di data");
    yy += 30;
    chkEvents_ = new Fl_Check_Button(lx, yy, 500, 26, "Salva anche gli eventi in <prefisso>_eventi.csv");
    yy += 40;
    (new Fl_Button(lx, yy, 120, 28, "Applica"))->callback(thunk<&MainWindow::onApplyLog>, this);
    yy += 44;

    boxLogStatus_ = new Fl_Box(x + 20, yy, w - 40, 70);
    boxLogStatus_->box(FL_BORDER_FRAME);
    boxLogStatus_->align(FL_ALIGN_LEFT | FL_ALIGN_TOP | FL_ALIGN_INSIDE | FL_ALIGN_WRAP);
    yy += 80;
    helpBox(x + 20, yy, w - 40, 90,
            "La registrazione parte con il pulsante \"Log manuale\", con una fascia oraria della scheda "
            "Programmazione o con un trigger. Vengono registrati i sensori con la spunta \"Log\" (tutti se "
            "nessuno è selezionato). Le modifiche valgono dal prossimo file. Il formato predefinito "
            "(';' e ',' decimale) si apre direttamente con Excel in italiano.");
    g->resizable(filler(x + w - 12, y + h - 12, 6, 6));
    g->end();
}

void MainWindow::buildScheduleTab(int x, int y, int w, int h)
{
    Fl_Group* g = new Fl_Group(x, y, w, h, "Programmazione");
    chkSchedEnabled_ = new Fl_Check_Button(x + 10, y + 10, 400, 26, "Abilita registrazione programmata");
    chkSchedEnabled_->callback(thunk<&MainWindow::onSchedEnabled>, this);

    brSched_ = new Fl_Hold_Browser(x + 10, y + 46, 520, h - 56);
    brSched_->callback(thunk<&MainWindow::onSchedSelect>, this);

    int ex = x + 545, ey = y + 46;
    Fl_Group* ed = new Fl_Group(ex, ey, w - 555, h - 56);
    Fl_Box* lbl = new Fl_Box(ex, ey, 200, 22, "Giorni:");
    lbl->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
    for (int i = 0; i < 7; ++i) chkDay_[i] = new Fl_Check_Button(ex + i * 64, ey + 24, 62, 24, kDayShort[i]);
    inStart_ = new Fl_Input(ex + 120, ey + 64, 80, 26, "Inizio (HH:MM):");
    inStart_->value("08:00");
    inEnd_ = new Fl_Input(ex + 120, ey + 100, 80, 26, "Fine (HH:MM):");
    inEnd_->value("18:00");
    chkSchedOn_ = new Fl_Check_Button(ex + 120, ey + 136, 150, 26, "Fascia attiva");
    chkSchedOn_->value(1);
    (new Fl_Button(ex, ey + 176, 110, 28, "Aggiungi"))->callback(thunk<&MainWindow::onSchedAdd>, this);
    (new Fl_Button(ex + 115, ey + 176, 160, 28, "Aggiorna selezionata"))->callback(thunk<&MainWindow::onSchedUpdate>, this);
    (new Fl_Button(ex + 280, ey + 176, 150, 28, "Elimina selezionata"))->callback(thunk<&MainWindow::onSchedDelete>, this);
    boxSchedState_ = new Fl_Box(ex, ey + 220, 520, 26);
    boxSchedState_->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
    boxSchedState_->labelfont(FL_HELVETICA_BOLD);
    helpBox(ex, ey + 256, 520, 110,
            "Ogni fascia avvia la registrazione nei giorni e negli orari indicati. Se la fine è prima "
            "dell'inizio la fascia attraversa la mezzanotte (es. 22:00 - 06:00). Inizio uguale a fine = "
            "intera giornata. La programmazione si somma al log manuale e ai trigger.");
    ed->resizable(filler(ex + 10, ey + h - 70, 6, 6));
    ed->end();

    for (int i = 0; i < 5; ++i) chkDay_[i]->value(1);
    g->resizable(brSched_);
    g->end();
}

void MainWindow::buildTriggerTab(int x, int y, int w, int h)
{
    Fl_Group* g = new Fl_Group(x, y, w, h, "Trigger");
    chkTrigEnabled_ = new Fl_Check_Button(x + 10, y + 10, 300, 26, "Abilita trigger");
    chkTrigEnabled_->value(1);
    chkTrigEnabled_->callback(thunk<&MainWindow::onTrigEnabled>, this);

    brTrig_ = new Fl_Hold_Browser(x + 10, y + 46, w - 20, 220);
    static int widths[] = {90, 60, 0};
    brTrig_->column_widths(widths);
    brTrig_->column_char('\t');
    brTrig_->callback(thunk<&MainWindow::onTrigSelect>, this);

    int ey = y + 276;
    Fl_Group* ed = new Fl_Group(x + 10, ey, w - 20, h - 286);
    int y1 = ey + 10;
    chTrigSensor_ = new Fl_Choice(x + 120, y1, 430, 26, "Sensore:");
    chTrigCond_ = new Fl_Choice(x + 650, y1, 250, 26, "Condizione:");
    chTrigCond_->add("Maggiore di (>)");
    chTrigCond_->add("Minore di (<)");
    chTrigCond_->add(menuEscape("Salita più rapida di (°C/min)").c_str());
    chTrigCond_->value(0);
    int y2 = y1 + 36;
    viThreshold_ = new Fl_Value_Input(x + 120, y2, 90, 26, "Soglia:");
    viThreshold_->step(0.1);
    viThreshold_->value(80);
    viHyst_ = new Fl_Value_Input(x + 300, y2, 80, 26, "Isteresi:");
    viHyst_->step(0.1);
    viHyst_->value(2);
    spMinDur_ = new Fl_Spinner(x + 560, y2, 80, 26, "Durata minima [s]:");
    spMinDur_->type(FL_INT_INPUT);
    spMinDur_->range(0, 86400);
    spMinDur_->value(0);
    chkTrigOn_ = new Fl_Check_Button(x + 660, y2, 150, 26, "Regola attiva");
    chkTrigOn_->value(1);
    int y3 = y2 + 36;
    chkTrigLog_ = new Fl_Check_Button(x + 120, y3, 180, 26, "Avvia registrazione");
    chkTrigLog_->value(1);
    spPre_ = new Fl_Spinner(x + 420, y3, 80, 26, "Pre-trigger [s]:");
    spPre_->type(FL_INT_INPUT);
    spPre_->range(0, 600);
    spPre_->value(30);
    spPost_ = new Fl_Spinner(x + 650, y3, 80, 26, "Post-trigger [s]:");
    spPost_->type(FL_INT_INPUT);
    spPost_->range(0, 86400);
    spPost_->value(60);
    int y4 = y3 + 36;
    chkTrigAlarm_ = new Fl_Check_Button(x + 120, y4, 400, 26, "Allarme (segnale acustico e avviso nella barra)");
    int y5 = y4 + 42;
    (new Fl_Button(x + 120, y5, 110, 28, "Aggiungi"))->callback(thunk<&MainWindow::onTrigAdd>, this);
    (new Fl_Button(x + 235, y5, 160, 28, "Aggiorna selezionato"))->callback(thunk<&MainWindow::onTrigUpdate>, this);
    (new Fl_Button(x + 400, y5, 150, 28, "Elimina selezionato"))->callback(thunk<&MainWindow::onTrigDelete>, this);
    helpBox(x + 20, y5 + 40, w - 40, 80,
            "Il trigger scatta quando la condizione resta vera per la durata minima e rientra quando il valore "
            "torna oltre la soglia più/meno l'isteresi. Con \"Avvia registrazione\" il file CSV include i "
            "secondi di pre-trigger presi dallo storico e continua per i secondi di post-trigger dopo il rientro. "
            "La salita è calcolata sull'ultimo minuto.");
    ed->resizable(filler(x + w - 20, ey + h - 300, 6, 6));
    ed->end();

    g->resizable(brTrig_);
    g->end();
}

void MainWindow::buildEventsTab(int x, int y, int w, int h)
{
    Fl_Group* g = new Fl_Group(x, y, w, h, "Eventi");
    brEvents_ = new Fl_Browser(x + 6, y + 6, w - 12, h - 50);
    static int widths[] = {150, 80, 230, 0};
    brEvents_->column_widths(widths);
    brEvents_->column_char('\t');
    brEvents_->textsize(12);

    int by = y + h - 38;
    Fl_Group* row = new Fl_Group(x, by, w, 30);
    (new Fl_Button(x + 6, by, 140, 28, "Esporta CSV..."))->callback(thunk<&MainWindow::onExportEvents>, this);
    (new Fl_Button(x + 150, by, 100, 28, "Pulisci"))->callback(thunk<&MainWindow::onClearEvents>, this);
    row->resizable(filler(x + w - 12, by, 6, 28));
    row->end();

    g->resizable(brEvents_);
    g->end();
}

// --- aggiornamento periodico -----------------------------------------------

void MainWindow::timerCb(void* d)
{
    static_cast<MainWindow*>(d)->refresh();
    Fl::repeat_timeout(0.5, timerCb, d);
}

void MainWindow::refresh()
{
    auto sensors = mon_.sensors();
    table_->setData(sensors);

    std::string sig;
    for (const auto& s : sensors) sig += s.info.id + '\n';
    if (sig != sensorSig_) {
        sensorSig_ = sig;
        rebuildTriggerSensorChoice();
        refreshTriggerList(true);
    }

    if (tabs_->value() == grpChart_ && !chkPause_->value()) refreshChart();
    refreshStatus();
    refreshEvents();
    refreshTriggerList(false);
}

void MainWindow::refreshChart()
{
    TimeMs now = nowMs();
    int idx = std::max(0, chWindow_->value());
    TimeMs from = now - TimeMs(kWindows[idx].seconds) * 1000;
    const auto& rows = table_->data();
    std::vector<ChartWidget::Series> series;
    std::vector<ChartWidget::Threshold> th;
    for (size_t i = 0; i < rows.size(); ++i) {
        const auto& id = rows[i].info.id;
        if (!table_->chartIds.count(id)) continue;
        ChartWidget::Series s;
        s.label = rows[i].info.displayName();
        s.color = ChartWidget::seriesColor(int(i));
        mon_.history(id, from, s.data);
        for (const auto& r : trig_)
            if (r.enabled && r.sensorId == id && r.cond != TriggerCondition::RiseRate) {
                char buf[64];
                std::snprintf(buf, sizeof buf, "%s %.1f°", conditionLabel(r.cond), r.threshold);
                th.push_back({r.threshold, s.color, buf});
            }
        series.push_back(std::move(s));
    }
    chart_->setThresholds(std::move(th));
    chart_->setData(std::move(series), from, now, mon_.sampleIntervalMs());
}

void MainWindow::refreshStatus()
{
    MonitorStatus st = mon_.status();
    char buf[512];
    std::snprintf(buf, sizeof buf, "  Sensori: %zu   |   Campioni: %llu (lettura %d ms)   |   Log: %s   |   Programmazione: %s   |   Backend: %s",
                  st.sensorCount, (unsigned long long)st.samples, st.lastReadMs,
                  st.logging ? logReasonText(st.logReasons).c_str() : "fermo",
                  !sched_.enabled ? "disabilitata" : (st.scheduleActive ? "in fascia" : "fuori fascia"),
                  st.providers.empty() ? "nessuno" : st.providers.c_str());
    if (statusText_ != buf) {
        statusText_ = buf;
        status_->copy_label(statusText_.c_str());
    }

    std::string ls;
    if (st.logging) {
        std::snprintf(buf, sizeof buf, "REGISTRAZIONE ATTIVA (%s)\nFile: %s\nRighe scritte: %llu",
                      logReasonText(st.logReasons).c_str(), st.logFile.c_str(), (unsigned long long)st.logRows);
        ls = buf;
    } else {
        ls = "Registrazione ferma.";
    }
    if (!st.lastError.empty()) ls += "\nUltimo errore: " + st.lastError;
    if (ls != logStatusText_) {
        logStatusText_ = ls;
        boxLogStatus_->copy_label(logStatusText_.c_str());
        boxLogStatus_->labelcolor(st.logging ? FL_DARK_GREEN : (st.lastError.empty() ? FL_FOREGROUND_COLOR : FL_RED));
        boxLogStatus_->redraw();
    }

    std::string ss = !sched_.enabled ? "Programmazione disabilitata"
                                     : (st.scheduleActive ? "Stato: IN FASCIA (registrazione richiesta)" : "Stato: fuori fascia");
    if (ss != schedStateText_) {
        schedStateText_ = ss;
        boxSchedState_->copy_label(schedStateText_.c_str());
        boxSchedState_->labelcolor(st.scheduleActive ? FL_DARK_GREEN : FL_FOREGROUND_COLOR);
        boxSchedState_->redraw();
    }

    // il pulsante riflette la richiesta manuale, la spia l'effettiva registrazione
    btnManualLog_->label(st.logging ? "Log ATTIVO" : "Log manuale");
    if (btnManualLog_->value() != (mon_.manualLogging() ? 1 : 0)) btnManualLog_->value(mon_.manualLogging());
    btnManualLog_->redraw();

    if (st.alarmActive) {
        if (st.alarmSeq != lastAlarmSeq_) {
            lastAlarmSeq_ = st.alarmSeq;
            fl_beep(FL_BEEP_ERROR);
        }
        blink_ = !blink_;
        btnAlarm_->activate();
        btnAlarm_->label("ALLARME - clic per tacitare");
        btnAlarm_->color(blink_ ? FL_RED : fl_rgb_color(255, 200, 200));
        btnAlarm_->labelcolor(blink_ ? FL_WHITE : FL_BLACK);
        btnAlarm_->redraw();
    } else if (btnAlarm_->active()) {
        btnAlarm_->label("Nessun allarme");
        btnAlarm_->color(FL_BACKGROUND_COLOR);
        btnAlarm_->labelcolor(FL_FOREGROUND_COLOR);
        btnAlarm_->deactivate();
    }
}

void MainWindow::refreshEvents()
{
    auto ev = mon_.eventsSince(lastEventSeq_);
    if (ev.empty()) return;
    bool atBottom = brEvents_->size() == 0 || brEvents_->displayed(brEvents_->size());
    for (const auto& e : ev) {
        const char* fmt = (e.type == "ALLARME" || e.type == "ERRORE") ? "@C1" : (e.type == "TRIGGER" ? "@C4" : "");
        std::string line = col(formatDateTime(e.t, false)) + "\t" + col(e.type, fmt) + "\t" + col(e.sensor) + "\t" +
                           col(e.text, fmt);
        brEvents_->add(line.c_str());
        lastEventSeq_ = e.seq;
    }
    while (brEvents_->size() > 2000) brEvents_->remove(1);
    if (atBottom) brEvents_->bottomline(brEvents_->size());
}

void MainWindow::refreshTriggerList(bool force)
{
    auto live = mon_.triggers();
    std::string sig;
    for (const auto& r : live) {
        sig += r.active ? 'A' : '-';
        sig += std::to_string(r.fireCount) + ',';
    }
    sig += std::to_string(trig_.size());
    if (!force && sig == trigSig_) return;
    trigSig_ = sig;

    int sel = brTrig_->value();
    brTrig_->clear();
    for (size_t i = 0; i < trig_.size(); ++i) {
        const TriggerRule& r = trig_[i];
        bool active = i < live.size() && live[i].active;
        unsigned fired = i < live.size() ? live[i].fireCount : 0;
        std::string state = !r.enabled ? col("disattivo", "@C8") : (active ? col("SCATTATO", "@C1@b") : col("pronto", "@C2"));
        std::string line = state + "\t" + col("x" + std::to_string(fired)) + "\t" +
                           col("#" + std::to_string(i + 1) + "  " + r.describe(sensorName(r.sensorId)));
        brTrig_->add(line.c_str());
    }
    if (sel > 0 && sel <= brTrig_->size()) brTrig_->value(sel);
}

void MainWindow::rebuildTriggerSensorChoice()
{
    std::string keep;
    int cur = chTrigSensor_->value();
    if (cur >= 0 && cur < int(trigSensorIds_.size())) keep = trigSensorIds_[cur];

    chTrigSensor_->clear();
    trigSensorIds_.clear();
    for (const auto& s : table_->data()) {
        chTrigSensor_->add(menuEscape(s.info.displayName()).c_str());
        trigSensorIds_.push_back(s.info.id);
    }
    // sensori usati dai trigger ma non (ancora) rilevati
    for (const auto& r : trig_)
        if (std::find(trigSensorIds_.begin(), trigSensorIds_.end(), r.sensorId) == trigSensorIds_.end()) {
            chTrigSensor_->add(menuEscape("(non rilevato) " + r.sensorId).c_str());
            trigSensorIds_.push_back(r.sensorId);
        }
    auto it = std::find(trigSensorIds_.begin(), trigSensorIds_.end(), keep);
    chTrigSensor_->value(it != trigSensorIds_.end() ? int(it - trigSensorIds_.begin()) : (trigSensorIds_.empty() ? -1 : 0));
    chTrigSensor_->redraw();
}

std::string MainWindow::sensorName(const std::string& id) const
{
    for (const auto& s : table_->data())
        if (s.info.id == id) return s.info.displayName();
    return id;
}

// --- azioni -----------------------------------------------------------------

void MainWindow::onClose()
{
    // ESC non chiude la finestra
    if (Fl::event() == FL_SHORTCUT && Fl::event_key() == FL_Escape) return;
    onQuit();
}

void MainWindow::onQuit()
{
    saveSettings();
    hide();
}

void MainWindow::onRescan() { mon_.requestRescan(); }

void MainWindow::onInterval() { mon_.setSampleIntervalMs(int(spInterval_->value() * 1000.0 + 0.5)); }

void MainWindow::onHistoryHours() { mon_.setHistoryHours(spHistory_->value()); }

void MainWindow::onSimulated() { mon_.setSimulated(chkSim_->value() != 0); }

void MainWindow::onManualLog()
{
    if (btnManualLog_->value()) mon_.setLogConfig(logConfigFromWidgets());
    mon_.setManualLogging(btnManualLog_->value() != 0);
}

void MainWindow::onAlarm() { mon_.acknowledgeAlarm(); }

void MainWindow::onSelectionChanged()
{
    mon_.setLogSensors(table_->logIds);
    refreshChart();
}

void MainWindow::setAll(bool chart, bool on) { table_->setAll(chart, on); }

void MainWindow::onResetStats() { mon_.resetStats(); }

void MainWindow::onBrowseDir()
{
    Fl_Native_File_Chooser fc;
    fc.title("Cartella dei file di log");
    fc.type(Fl_Native_File_Chooser::BROWSE_DIRECTORY);
    fc.directory(inDir_->value());
    if (fc.show() == 0 && fc.filename()) inDir_->value(fc.filename());
}

void MainWindow::onOpenDir()
{
    std::string dir = inDir_->value();
    if (dir.empty()) dir = defaultLogDirectory();
    std::string uri = "file://";
#ifdef _WIN32
    uri += "/";
    std::replace(dir.begin(), dir.end(), '\\', '/');
#endif
    uri += dir;
    char msg[512];
    if (!fl_open_uri(uri.c_str(), msg, sizeof msg)) fl_alert("Impossibile aprire la cartella:\n%s", msg);
}

void MainWindow::onApplyLog()
{
    mon_.setLogConfig(logConfigFromWidgets());
    saveSettings();
}

LogConfig MainWindow::logConfigFromWidgets()
{
    LogConfig c;
    c.directory = inDir_->value();
    c.prefix = inPrefix_->value();
    c.intervalMs = int(spLogInterval_->value() * 1000.0 + 0.5);
    const char seps[] = {';', ',', '\t'};
    c.format.separator = seps[std::max(0, std::min(2, chSep_->value()))];
    c.format.decimal = chDec_->value() == 1 ? '.' : ',';
    if (c.format.separator == ',' && c.format.decimal == ',') {  // conflitto: forza il punto decimale
        c.format.decimal = '.';
        chDec_->value(1);
    }
    c.format.precision = int(spDecimals_->value());
    c.dailyRotation = chkDaily_->value() != 0;
    c.saveEvents = chkEvents_->value() != 0;
    return c;
}

void MainWindow::logConfigToWidgets(const LogConfig& c)
{
    inDir_->value(c.directory.c_str());
    inPrefix_->value(c.prefix.c_str());
    spLogInterval_->value(c.intervalMs / 1000.0);
    chSep_->value(c.format.separator == ',' ? 1 : (c.format.separator == '\t' ? 2 : 0));
    chDec_->value(c.format.decimal == '.' ? 1 : 0);
    spDecimals_->value(c.format.precision);
    chkDaily_->value(c.dailyRotation);
    chkEvents_->value(c.saveEvents);
}

// --- programmazione ---

bool MainWindow::schedFromEditor(ScheduleEntry& e)
{
    e.days = 0;
    for (int i = 0; i < 7; ++i)
        if (chkDay_[i]->value()) e.days |= std::uint8_t(1u << i);
    if (!e.days) {
        fl_alert("Seleziona almeno un giorno.");
        return false;
    }
    if (!parseHHMM(inStart_->value(), e.startMin) || !parseHHMM(inEnd_->value(), e.endMin)) {
        fl_alert("Orario non valido: usa il formato HH:MM (es. 08:30).");
        return false;
    }
    e.enabled = chkSchedOn_->value() != 0;
    return true;
}

void MainWindow::schedToEditor(const ScheduleEntry& e)
{
    for (int i = 0; i < 7; ++i) chkDay_[i]->value((e.days >> i) & 1);
    inStart_->value(formatHHMM(e.startMin).c_str());
    inEnd_->value(formatHHMM(e.endMin).c_str());
    chkSchedOn_->value(e.enabled);
}

void MainWindow::refreshScheduleList()
{
    int sel = brSched_->value();
    brSched_->clear();
    for (const auto& e : sched_.entries) brSched_->add(col(e.describe()).c_str());
    if (sel > 0 && sel <= brSched_->size()) brSched_->value(sel);
    chkSchedEnabled_->value(sched_.enabled);
}

void MainWindow::pushSchedule()
{
    mon_.setSchedule(sched_);
    refreshScheduleList();
}

void MainWindow::onSchedEnabled()
{
    sched_.enabled = chkSchedEnabled_->value() != 0;
    if (sched_.enabled) mon_.setLogConfig(logConfigFromWidgets());
    pushSchedule();
}

void MainWindow::onSchedSelect()
{
    int i = brSched_->value() - 1;
    if (i >= 0 && i < int(sched_.entries.size())) schedToEditor(sched_.entries[i]);
}

void MainWindow::onSchedAdd()
{
    ScheduleEntry e;
    if (!schedFromEditor(e)) return;
    sched_.entries.push_back(e);
    pushSchedule();
    brSched_->value(brSched_->size());
}

void MainWindow::onSchedUpdate()
{
    int i = brSched_->value() - 1;
    if (i < 0 || i >= int(sched_.entries.size())) {
        fl_alert("Seleziona una fascia nell'elenco.");
        return;
    }
    ScheduleEntry e;
    if (!schedFromEditor(e)) return;
    sched_.entries[i] = e;
    pushSchedule();
}

void MainWindow::onSchedDelete()
{
    int i = brSched_->value() - 1;
    if (i < 0 || i >= int(sched_.entries.size())) return;
    sched_.entries.erase(sched_.entries.begin() + i);
    pushSchedule();
}

// --- trigger ---

bool MainWindow::trigFromEditor(TriggerRule& r)
{
    int si = chTrigSensor_->value();
    if (si < 0 || si >= int(trigSensorIds_.size())) {
        fl_alert("Seleziona un sensore.");
        return false;
    }
    r.sensorId = trigSensorIds_[si];
    r.cond = static_cast<TriggerCondition>(std::max(0, chTrigCond_->value()));
    r.threshold = viThreshold_->value();
    r.hysteresis = std::max(0.0, viHyst_->value());
    r.minDurationSec = int(spMinDur_->value());
    r.enabled = chkTrigOn_->value() != 0;
    r.startLog = chkTrigLog_->value() != 0;
    r.preSec = int(spPre_->value());
    r.postSec = int(spPost_->value());
    r.alarm = chkTrigAlarm_->value() != 0;
    return true;
}

void MainWindow::trigToEditor(const TriggerRule& r)
{
    auto it = std::find(trigSensorIds_.begin(), trigSensorIds_.end(), r.sensorId);
    if (it != trigSensorIds_.end()) chTrigSensor_->value(int(it - trigSensorIds_.begin()));
    chTrigCond_->value(int(r.cond));
    viThreshold_->value(r.threshold);
    viHyst_->value(r.hysteresis);
    spMinDur_->value(r.minDurationSec);
    chkTrigOn_->value(r.enabled);
    chkTrigLog_->value(r.startLog);
    spPre_->value(r.preSec);
    spPost_->value(r.postSec);
    chkTrigAlarm_->value(r.alarm);
}

void MainWindow::pushTriggers()
{
    if (trigEnabled_) mon_.setLogConfig(logConfigFromWidgets());
    mon_.setTriggers(trig_, trigEnabled_);
    rebuildTriggerSensorChoice();
    refreshTriggerList(true);
}

void MainWindow::onTrigEnabled()
{
    trigEnabled_ = chkTrigEnabled_->value() != 0;
    pushTriggers();
}

void MainWindow::onTrigSelect()
{
    int i = brTrig_->value() - 1;
    if (i >= 0 && i < int(trig_.size())) trigToEditor(trig_[i]);
}

void MainWindow::onTrigAdd()
{
    TriggerRule r;
    if (!trigFromEditor(r)) return;
    trig_.push_back(r);
    pushTriggers();
    brTrig_->value(brTrig_->size());
}

void MainWindow::onTrigUpdate()
{
    int i = brTrig_->value() - 1;
    if (i < 0 || i >= int(trig_.size())) {
        fl_alert("Seleziona un trigger nell'elenco.");
        return;
    }
    TriggerRule r;
    if (!trigFromEditor(r)) return;
    trig_[i] = r;
    pushTriggers();
}

void MainWindow::onTrigDelete()
{
    int i = brTrig_->value() - 1;
    if (i < 0 || i >= int(trig_.size())) return;
    trig_.erase(trig_.begin() + i);
    pushTriggers();
}

// --- esportazione ---

bool MainWindow::askSavePath(const char* title, const char* defName, std::string& path)
{
    Fl_Native_File_Chooser fc;
    fc.title(title);
    fc.type(Fl_Native_File_Chooser::BROWSE_SAVE_FILE);
    fc.filter("File CSV\t*.csv");
    fc.options(Fl_Native_File_Chooser::SAVEAS_CONFIRM | Fl_Native_File_Chooser::NEW_FOLDER);
    std::string dir = inDir_->value();
    fc.directory(dir.empty() ? defaultLogDirectory().c_str() : dir.c_str());
    fc.preset_file(defName);
    if (fc.show() != 0 || !fc.filename()) return false;
    path = fc.filename();
    if (path.size() < 4 || (path.compare(path.size() - 4, 4, ".csv") != 0 && path.compare(path.size() - 4, 4, ".CSV") != 0))
        path += ".csv";
    return true;
}

void MainWindow::onExportHistory()
{
    std::vector<std::string> ids;
    for (const auto& s : table_->data())
        if (table_->chartIds.empty() || table_->chartIds.count(s.info.id)) ids.push_back(s.info.id);
    if (ids.empty()) {
        fl_alert("Nessun sensore disponibile.");
        return;
    }
    std::string path;
    std::string def = "storico_" + formatFileStamp(nowMs()) + ".csv";
    if (!askSavePath("Esporta storico (sensori del grafico, o tutti)", def.c_str(), path)) return;
    std::string err;
    if (mon_.exportHistoryCsv(path, ids, logConfigFromWidgets().format, err))
        fl_message("Storico esportato (%zu sensori):\n%s", ids.size(), path.c_str());
    else
        fl_alert("Esportazione non riuscita:\n%s", err.c_str());
}

void MainWindow::onExportEvents()
{
    std::string path;
    std::string def = "eventi_" + formatFileStamp(nowMs()) + ".csv";
    if (!askSavePath("Esporta eventi", def.c_str(), path)) return;
    std::string err;
    if (mon_.exportEventsCsv(path, logConfigFromWidgets().format, err)) fl_message("Eventi esportati:\n%s", path.c_str());
    else fl_alert("Esportazione non riuscita:\n%s", err.c_str());
}

void MainWindow::onClearEvents()
{
    mon_.clearEvents();
    brEvents_->clear();
}

void MainWindow::onSaveSettings()
{
    mon_.setLogConfig(logConfigFromWidgets());
    saveSettings();
}

void MainWindow::onAbout()
{
    fl_message_title("Informazioni");
    fl_message(
        "TempMonitor - monitoraggio temperature con storico, log CSV, programmazione e trigger.\n\n"
        "Sorgenti dei sensori:\n"
        " - Windows: LibreHardwareMonitor / OpenHardwareMonitor (via WMI, devono essere in esecuzione),\n"
        "   zone termiche ACPI, GPU NVIDIA tramite NVML.\n"
        " - Linux: /sys/class/hwmon, /sys/class/thermal, NVML.\n"
        " - macOS: SMC (Intel e Apple Silicon).\n\n"
        "Per avere CPU per core, dischi e GPU AMD su Windows avvia LibreHardwareMonitor\n"
        "(anche ridotto a icona) e premi F5 per riscansionare.");
}

// --- impostazioni persistenti (Fl_Preferences: registro/percorso utente per piattaforma) ---

void MainWindow::saveSettings()
{
    Fl_Preferences p(Fl_Preferences::USER, "TempMonitor", "TempMonitor");
    p.set("sampleInterval", spInterval_->value());
    p.set("historyHours", spHistory_->value());
    p.set("simulated", chkSim_->value());
    p.set("chartWindow", chWindow_->value());
    p.set("tab", tabs_->find(tabs_->value()));
    p.set("winX", x());
    p.set("winY", y());
    p.set("winW", w());
    p.set("winH", h());

    LogConfig c = logConfigFromWidgets();
    Fl_Preferences lg(p, "log");
    lg.set("directory", c.directory.c_str());
    lg.set("prefix", c.prefix.c_str());
    lg.set("intervalMs", c.intervalMs);
    lg.set("separator", int(c.format.separator));
    lg.set("decimal", int(c.format.decimal));
    lg.set("precision", c.format.precision);
    lg.set("dailyRotation", c.dailyRotation);
    lg.set("saveEvents", c.saveEvents);

    auto saveSet = [&p](const char* name, const std::set<std::string>& s) {
        Fl_Preferences g(p, name);
        g.deleteAllEntries();
        int i = 0;
        for (const auto& id : s) g.set(Fl_Preferences::Name(i++), id.c_str());
    };
    saveSet("chartSensors", table_->chartIds);
    saveSet("logSensors", table_->logIds);

    Fl_Preferences sg(p, "schedule");
    sg.deleteAllGroups();
    sg.set("enabled", sched_.enabled);
    for (size_t i = 0; i < sched_.entries.size(); ++i) {
        const auto& e = sched_.entries[i];
        Fl_Preferences eg(sg, Fl_Preferences::Name(unsigned(i)));
        eg.set("enabled", e.enabled);
        eg.set("days", int(e.days));
        eg.set("start", e.startMin);
        eg.set("end", e.endMin);
    }

    Fl_Preferences tg(p, "triggers");
    tg.deleteAllGroups();
    tg.set("enabled", trigEnabled_);
    for (size_t i = 0; i < trig_.size(); ++i) {
        const auto& r = trig_[i];
        Fl_Preferences rg(tg, Fl_Preferences::Name(unsigned(i)));
        rg.set("enabled", r.enabled);
        rg.set("sensor", r.sensorId.c_str());
        rg.set("cond", int(r.cond));
        rg.set("threshold", r.threshold);
        rg.set("hysteresis", r.hysteresis);
        rg.set("minDuration", r.minDurationSec);
        rg.set("startLog", r.startLog);
        rg.set("pre", r.preSec);
        rg.set("post", r.postSec);
        rg.set("alarm", r.alarm);
    }
    p.flush();
}

void MainWindow::loadSettings()
{
    Fl_Preferences p(Fl_Preferences::USER, "TempMonitor", "TempMonitor");
    double d;
    int i;
    char buf[2048];

    p.get("sampleInterval", d, 1.0);
    spInterval_->value(d);
    p.get("historyHours", d, 6.0);
    spHistory_->value(d);
    p.get("simulated", i, 0);
    chkSim_->value(i);
    p.get("chartWindow", i, 1);
    chWindow_->value(std::max(0, std::min(i, int(sizeof kWindows / sizeof kWindows[0]) - 1)));
    p.get("tab", i, 0);
    if (i >= 0 && i < tabs_->children()) tabs_->value(tabs_->child(i));

    int wx, wy, ww, wh;
    p.get("winX", wx, -1);
    p.get("winY", wy, -1);
    p.get("winW", ww, WW);
    p.get("winH", wh, WH);
    if (wx >= 0 && wy >= 0 && ww >= 940 && wh >= 620) resize(wx, wy, ww, wh);

    LogConfig c;
    Fl_Preferences lg(p, "log");
    lg.get("directory", buf, defaultLogDirectory().c_str(), sizeof buf);
    c.directory = buf;
    lg.get("prefix", buf, "templog", sizeof buf);
    c.prefix = buf;
    lg.get("intervalMs", c.intervalMs, 1000);
    lg.get("separator", i, ';');
    c.format.separator = char(i);
    lg.get("decimal", i, ',');
    c.format.decimal = char(i);
    lg.get("precision", c.format.precision, 2);
    lg.get("dailyRotation", i, 1);
    c.dailyRotation = i != 0;
    lg.get("saveEvents", i, 1);
    c.saveEvents = i != 0;
    logConfigToWidgets(c);

    auto loadSet = [&p, &buf](const char* name, std::set<std::string>& s) {
        Fl_Preferences g(p, name);
        s.clear();
        for (int k = 0; k < g.entries(); ++k) {
            g.get(g.entry(k), buf, "", sizeof buf);
            if (buf[0]) s.insert(buf);
        }
    };
    loadSet("chartSensors", table_->chartIds);
    loadSet("logSensors", table_->logIds);

    Fl_Preferences sg(p, "schedule");
    sg.get("enabled", i, 0);
    sched_.enabled = i != 0;
    sched_.entries.clear();
    for (unsigned k = 0; sg.groupExists(Fl_Preferences::Name(k)); ++k) {
        Fl_Preferences eg(sg, Fl_Preferences::Name(k));
        ScheduleEntry e;
        eg.get("enabled", i, 1);
        e.enabled = i != 0;
        eg.get("days", i, 0x1F);
        e.days = std::uint8_t(i & 0x7F);
        eg.get("start", e.startMin, 8 * 60);
        eg.get("end", e.endMin, 18 * 60);
        sched_.entries.push_back(e);
    }

    Fl_Preferences tg(p, "triggers");
    tg.get("enabled", i, 1);
    trigEnabled_ = i != 0;
    chkTrigEnabled_->value(trigEnabled_);
    trig_.clear();
    for (unsigned k = 0; tg.groupExists(Fl_Preferences::Name(k)); ++k) {
        Fl_Preferences rg(tg, Fl_Preferences::Name(k));
        TriggerRule r;
        rg.get("enabled", i, 1);
        r.enabled = i != 0;
        rg.get("sensor", buf, "", sizeof buf);
        r.sensorId = buf;
        rg.get("cond", i, 0);
        r.cond = static_cast<TriggerCondition>(std::max(0, std::min(i, 2)));
        rg.get("threshold", r.threshold, 80.0);
        rg.get("hysteresis", r.hysteresis, 2.0);
        rg.get("minDuration", r.minDurationSec, 0);
        rg.get("startLog", i, 1);
        r.startLog = i != 0;
        rg.get("pre", r.preSec, 30);
        rg.get("post", r.postSec, 60);
        rg.get("alarm", i, 0);
        r.alarm = i != 0;
        if (!r.sensorId.empty()) trig_.push_back(r);
    }

    // applica al motore
    mon_.setSampleIntervalMs(int(spInterval_->value() * 1000.0 + 0.5));
    mon_.setHistoryHours(spHistory_->value());
    mon_.setSimulated(chkSim_->value() != 0);
    mon_.setLogConfig(c);
    mon_.setLogSensors(table_->logIds);
    mon_.setSchedule(sched_);
    mon_.setTriggers(trig_, trigEnabled_);
    refreshScheduleList();
    rebuildTriggerSensorChoice();
    refreshTriggerList(true);
}

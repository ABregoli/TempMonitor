#include "Monitor.h"

#include "TimeUtil.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <limits>
#include <map>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace fs = std::filesystem;

namespace tmon {

static const size_t kMaxEvents = 2000;
static const TimeMs kRecentKeepMs = 11 * 60 * 1000;  // pre-trigger massimo 10 minuti

std::string logReasonText(int r)
{
    std::string s;
    auto add = [&](const char* t) {
        if (!s.empty()) s += "+";
        s += t;
    };
    if (r & LogManual) add("manuale");
    if (r & LogSchedule) add("programmato");
    if (r & LogTrigger) add("trigger");
    return s.empty() ? "nessuno" : s;
}

std::string defaultLogDirectory()
{
#ifdef _WIN32
    const wchar_t* up = _wgetenv(L"USERPROFILE");
    if (up && *up) {
        int n = WideCharToMultiByte(CP_UTF8, 0, up, -1, nullptr, 0, nullptr, nullptr);
        std::string s(n > 0 ? n - 1 : 0, '\0');
        if (n > 1) WideCharToMultiByte(CP_UTF8, 0, up, -1, &s[0], n, nullptr, nullptr);
        return s + "\\Documents\\TempMonitor";
    }
    return "TempMonitor";
#else
    const char* home = std::getenv("HOME");
    return std::string(home && *home ? home : ".") + "/TempMonitor";
#endif
}

// ---------------------------------------------------------------------------

Monitor::Monitor() { logCfg_.directory = defaultLogDirectory(); applyHistorySizeLocked(); }

Monitor::~Monitor() { stop(); }

void Monitor::start()
{
    std::lock_guard<std::mutex> lk(m_);
    if (running_) return;
    stop_ = false;
    rescan_ = false;
    running_ = true;
    th_ = std::thread(&Monitor::threadMain, this);
}

void Monitor::stop()
{
    {
        std::lock_guard<std::mutex> lk(m_);
        if (!running_) return;
        stop_ = true;
    }
    cv_.notify_all();
    if (th_.joinable()) th_.join();
    std::lock_guard<std::mutex> lk(m_);
    running_ = false;
}

void Monitor::threadMain()
{
    doRescan();
    auto next = std::chrono::steady_clock::now();
    while (!stop_) {
        if (rescan_.exchange(false)) doRescan();
        sampleOnce();

        std::unique_lock<std::mutex> lk(m_);
        next += std::chrono::milliseconds(sampleIntervalMs_);
        auto now = std::chrono::steady_clock::now();
        if (next < now) next = now;  // letture lente: niente recupero a raffica
        cv_.wait_until(lk, next, [this] { return stop_.load() || rescan_.load(); });
    }
    {
        std::lock_guard<std::mutex> lk(m_);
        if (log_.isOpen()) closeLogLocked(nowMs(), "applicazione chiusa");
    }
    providers_.clear();  // distrutti nello stesso thread che li ha inizializzati (COM)
}

void Monitor::doRescan()
{
    bool sim;
    {
        std::lock_guard<std::mutex> lk(m_);
        sim = simulated_;
    }
    providers_.clear();
    ProviderList all, ok;
    createAllProviders(all, sim);

    std::vector<SensorInfo> infos;
    std::string names;
    for (auto& p : all) {
        if (!p) continue;
        bool ready = false;
        try {
            ready = p->init();
        } catch (...) {
            ready = false;
        }
        if (!ready) continue;
        std::vector<SensorInfo> s;
        try {
            s = p->enumerate();
        } catch (...) {
        }
        if (s.empty()) continue;
        if (!names.empty()) names += ", ";
        names += p->name() + " (" + std::to_string(s.size()) + ")";
        infos.insert(infos.end(), s.begin(), s.end());
        ok.push_back(std::move(p));
    }
    providers_ = std::move(ok);

    std::lock_guard<std::mutex> lk(m_);
    std::vector<SensorState> fresh;
    std::unordered_map<std::string, size_t> idx;
    for (const auto& info : infos) {
        if (idx.count(info.id)) continue;  // id duplicato: ignora
        SensorState st;
        auto old = index_.find(info.id);
        if (old != index_.end()) st = states_[old->second];  // conserva le statistiche
        st.info = info;
        idx[info.id] = fresh.size();
        fresh.push_back(st);
    }
    states_ = std::move(fresh);
    index_ = std::move(idx);
    providerNames_ = names;
    addEventLocked(nowMs(), "INFO", "",
                   "Rilevati " + std::to_string(states_.size()) + " sensori" +
                       (names.empty() ? std::string(" (nessun backend disponibile)") : ": " + names));
}

void Monitor::sampleOnce()
{
    std::vector<SensorReading> readings;
    auto t0 = std::chrono::steady_clock::now();
    for (auto& p : providers_) {
        try {
            p->read(readings);
        } catch (...) {
        }
    }
    int readMs = int(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count());
    TimeMs now = nowMs();

    std::lock_guard<std::mutex> lk(m_);
    lastReadMs_ = readMs;
    Row row;
    row.t = now;
    for (const auto& r : readings) {
        auto it = index_.find(r.id);
        if (it == index_.end()) continue;
        SensorState& st = states_[it->second];
        st.valid = r.valid;
        if (!r.valid) continue;
        st.value = r.value;
        st.lastUpdate = now;
        st.addStat(r.value);
        history_.add(r.id, now, r.value);
        row.v[r.id] = static_cast<float>(r.value);
    }
    for (auto& st : states_)
        if (st.lastUpdate != now) st.valid = false;

    recent_.push_back(std::move(row));
    while (!recent_.empty() && now - recent_.front().t > kRecentKeepMs) recent_.pop_front();
    ++samples_;
    lastSample_ = now;

    // --- trigger ---
    std::string note;
    if (triggersEnabled_) {
        ValueFn valueOf = [this](const std::string& id, double& out) {
            auto it = index_.find(id);
            if (it == index_.end() || !states_[it->second].valid) return false;
            out = states_[it->second].value;
            return true;
        };
        ValueFn rateOf = [this, now](const std::string& id, double& out) {
            auto it = index_.find(id);
            if (it == index_.end() || !states_[it->second].valid) return false;
            Sample old;
            if (!history_.sampleNear(id, now - 60000, old)) return false;
            double dtMin = double(now - old.t) / 60000.0;
            if (dtMin < 10.0 / 60.0) return false;  // servono almeno 10 s di storico
            out = (states_[it->second].value - old.v) / dtMin;
            return true;
        };
        std::vector<TriggerEvent> ev;
        evaluateTriggers(triggers_, now, valueOf, rateOf, ev);
        for (const auto& e : ev) {
            TriggerRule& r = triggers_[e.rule];
            std::string sname = sensorNameLocked(r.sensorId);
            char buf[160];
            const char* unit = r.cond == TriggerCondition::RiseRate ? "°C/min" : "°C";
            std::snprintf(buf, sizeof buf, "#%zu %s %s %.1f %s (valore %.2f)", e.rule + 1,
                          e.activated ? "SCATTATO:" : "rientrato:", conditionLabel(r.cond), r.threshold, unit,
                          e.value);
            addEventLocked(now, e.activated && r.alarm ? "ALLARME" : "TRIGGER", sname, buf);
            if (!note.empty()) note += " | ";
            note += std::string("T#") + std::to_string(e.rule + 1) + (e.activated ? " ON" : " OFF");
            if (e.activated && r.alarm) {
                alarmActive_ = true;
                ++alarmSeq_;
            }
            if (!e.activated && r.startLog)
                triggerHoldUntil_ = std::max(triggerHoldUntil_, now + TimeMs(r.postSec) * 1000);
        }
    }

    // --- programmazione ---
    bool sched = schedule_.isActive(now);
    if (sched != scheduleActive_) {
        scheduleActive_ = sched;
        addEventLocked(now, "PROG", "", sched ? "Fascia programmata iniziata" : "Fascia programmata terminata");
    }

    updateLoggingLocked(now, note);
}

void Monitor::updateLoggingLocked(TimeMs now, const std::string& note)
{
    bool trig = false;
    int pre = 0;
    if (triggersEnabled_) {
        for (const auto& r : triggers_)
            if (r.enabled && r.active && r.startLog) {
                trig = true;
                pre = std::max(pre, r.preSec);
            }
        if (now < triggerHoldUntil_) trig = true;
    }
    bool wasOpen = log_.isOpen();
    int reasons = (manual_ ? LogManual : 0) | (scheduleActive_ ? LogSchedule : 0) | (trig ? LogTrigger : 0);

    if (reasons == 0) logFailed_ = false;  // nuovo tentativo alla prossima richiesta

    if (reasons && !log_.isOpen() && !logFailed_) {
        if (!openLogLocked(now, reasons, (reasons & LogTrigger) ? pre : 0)) logFailed_ = true;
    } else if (!reasons && log_.isOpen()) {
        closeLogLocked(now, "nessuna richiesta attiva");
    }

    if (log_.isOpen()) {
        if (logCfg_.dailyRotation && dayKey(now) != logDay_) {
            closeLogLocked(now, "cambio data");
            if (!openLogLocked(now, reasons, 0)) logFailed_ = true;
        }
        if (log_.isOpen() && (now - lastLogRow_ >= logCfg_.intervalMs || !note.empty() || reasons != logReasons_))
            writeCurrentRowLocked(now, note);
    }
    if (reasons != logReasons_ && wasOpen && log_.isOpen())
        addEventLocked(now, "LOG", "", "Motivo registrazione: " + logReasonText(reasons));
    logReasons_ = reasons;
}

bool Monitor::openLogLocked(TimeMs now, int reasons, int preSec)
{
    std::string dir = logCfg_.directory.empty() ? defaultLogDirectory() : logCfg_.directory;
    std::string prefix = logCfg_.prefix.empty() ? "templog" : logCfg_.prefix;
    std::string path = (fs::u8path(dir) / fs::u8path(prefix + "_" + formatFileStamp(now) + ".csv")).u8string();

    std::string err;
    if (!log_.open(path, logCfg_.format, true, &err)) {
        lastError_ = "Log: " + err;
        addEventLocked(now, "ERRORE", "", lastError_);
        return false;
    }

    // colonne fissate all'apertura del file
    logColumns_.clear();
    for (const auto& st : states_)
        if (logIds_.empty() || logIds_.count(st.info.id)) logColumns_.push_back(st.info.id);
    if (logColumns_.empty())  // nessun sensore selezionato presente: registra tutto
        for (const auto& st : states_) logColumns_.push_back(st.info.id);

    if (log_.isNewFile()) {
        std::vector<std::string> head = {"Data/Ora", "Epoch_ms"};
        for (const auto& id : logColumns_) head.push_back(sensorNameLocked(id) + " [°C]");
        head.push_back("Eventi");
        log_.writeRow(head);
    }

    // pre-trigger dalla memoria
    if (preSec > 0) {
        TimeMs from = now - TimeMs(preSec) * 1000;
        for (const auto& row : recent_) {
            if (row.t < from || row.t >= now) continue;
            std::vector<std::string> cells = {formatDateTime(row.t), std::to_string(row.t)};
            for (const auto& id : logColumns_) {
                auto it = row.v.find(id);
                cells.push_back(it != row.v.end() ? log_.number(it->second) : std::string());
            }
            cells.push_back("pre-trigger");
            log_.writeRow(cells);
        }
    }

    logDay_ = dayKey(now);
    lastLogRow_ = 0;
    lastError_.clear();
    addEventLocked(now, "LOG", "", "Registrazione avviata (" + logReasonText(reasons) + "): " + path);
    return true;
}

void Monitor::closeLogLocked(TimeMs now, const char* why)
{
    if (!log_.isOpen()) return;
    std::string path = log_.path();
    std::uint64_t rows = log_.rows();
    log_.close();
    addEventLocked(now, "LOG", "",
                   std::string("Registrazione chiusa (") + why + "), " + std::to_string(rows) + " righe: " + path);
}

void Monitor::writeCurrentRowLocked(TimeMs now, const std::string& note)
{
    std::vector<std::string> cells;
    cells.reserve(logColumns_.size() + 3);
    cells.push_back(formatDateTime(now));
    cells.push_back(std::to_string(now));
    for (const auto& id : logColumns_) {
        auto it = index_.find(id);
        if (it != index_.end() && states_[it->second].valid) cells.push_back(log_.number(states_[it->second].value));
        else cells.push_back(std::string());
    }
    cells.push_back(note);
    log_.writeRow(cells);
    lastLogRow_ = now;
}

void Monitor::addEventLocked(TimeMs t, const std::string& type, const std::string& sensor, const std::string& text)
{
    EventEntry e;
    e.seq = ++eventSeq_;
    e.t = t;
    e.type = type;
    e.sensor = sensor;
    e.text = text;
    events_.push_back(e);
    while (events_.size() > kMaxEvents) events_.pop_front();

    if (logCfg_.saveEvents) {
        std::string dir = logCfg_.directory.empty() ? defaultLogDirectory() : logCfg_.directory;
        std::string prefix = logCfg_.prefix.empty() ? "templog" : logCfg_.prefix;
        std::string path = (fs::u8path(dir) / fs::u8path(prefix + "_eventi.csv")).u8string();
        CsvWriter w;
        if (w.open(path, logCfg_.format, true)) {
            if (w.isNewFile()) w.writeRow({"Data/Ora", "Tipo", "Sensore", "Descrizione"});
            w.writeRow({formatDateTime(t), type, sensor, text});
        }
    }
}

std::string Monitor::sensorNameLocked(const std::string& id) const
{
    auto it = index_.find(id);
    return it != index_.end() ? states_[it->second].info.displayName() : id;
}

void Monitor::applyHistorySizeLocked()
{
    double n = historyHours_ * 3600.0 * 1000.0 / double(std::max(sampleIntervalMs_, 100));
    history_.setMaxSamples(size_t(std::min(std::max(n, 60.0), 2000000.0)));
}

// --- configurazione ---------------------------------------------------------

void Monitor::setSampleIntervalMs(int ms)
{
    {
        std::lock_guard<std::mutex> lk(m_);
        sampleIntervalMs_ = std::max(100, std::min(ms, 3600000));
        applyHistorySizeLocked();
    }
    cv_.notify_all();
}

int Monitor::sampleIntervalMs() const
{
    std::lock_guard<std::mutex> lk(m_);
    return sampleIntervalMs_;
}

void Monitor::setSimulated(bool on)
{
    bool changed;
    {
        std::lock_guard<std::mutex> lk(m_);
        changed = simulated_ != on;
        simulated_ = on;
    }
    if (changed) requestRescan();
}

bool Monitor::simulated() const
{
    std::lock_guard<std::mutex> lk(m_);
    return simulated_;
}

void Monitor::setHistoryHours(double hours)
{
    std::lock_guard<std::mutex> lk(m_);
    historyHours_ = std::max(0.1, std::min(hours, 168.0));
    applyHistorySizeLocked();
}

double Monitor::historyHours() const
{
    std::lock_guard<std::mutex> lk(m_);
    return historyHours_;
}

void Monitor::requestRescan()
{
    rescan_ = true;
    cv_.notify_all();
}

std::vector<SensorState> Monitor::sensors() const
{
    std::lock_guard<std::mutex> lk(m_);
    return states_;
}

void Monitor::history(const std::string& id, TimeMs since, std::vector<Sample>& out) const
{
    std::lock_guard<std::mutex> lk(m_);
    history_.get(id, since, out);
}

void Monitor::resetStats()
{
    std::lock_guard<std::mutex> lk(m_);
    for (auto& s : states_) s.resetStats();
    addEventLocked(nowMs(), "INFO", "", "Statistiche azzerate");
}

bool Monitor::exportHistoryCsv(const std::string& path, const std::vector<std::string>& ids, const CsvFormat& fmt,
                               std::string& err) const
{
    std::vector<std::string> names;
    std::vector<std::vector<Sample>> data(ids.size());
    {
        std::lock_guard<std::mutex> lk(m_);
        for (size_t i = 0; i < ids.size(); ++i) {
            names.push_back(sensorNameLocked(ids[i]));
            history_.get(ids[i], 0, data[i]);
        }
    }
    // unione per timestamp (i sensori sono campionati insieme, quindi le righe coincidono)
    std::map<TimeMs, std::vector<float>> rows;
    const float nan = std::numeric_limits<float>::quiet_NaN();
    for (size_t i = 0; i < data.size(); ++i)
        for (const auto& s : data[i]) {
            auto& r = rows[s.t];
            if (r.empty()) r.assign(ids.size(), nan);
            r[i] = s.v;
        }

    CsvWriter w;
    if (!w.open(path, fmt, false, &err)) return false;
    std::vector<std::string> head = {"Data/Ora", "Epoch_ms"};
    for (const auto& n : names) head.push_back(n + " [°C]");
    w.writeRow(head);
    std::vector<std::string> cells;
    for (const auto& kv : rows) {
        cells.clear();
        cells.push_back(formatDateTime(kv.first));
        cells.push_back(std::to_string(kv.first));
        for (float v : kv.second) cells.push_back(v == v ? w.number(v) : std::string());
        w.writeRow(cells);
    }
    return true;
}

void Monitor::setLogConfig(const LogConfig& cfg)
{
    std::lock_guard<std::mutex> lk(m_);
    logCfg_ = cfg;
    logCfg_.intervalMs = std::max(100, cfg.intervalMs);
    logFailed_ = false;
}

LogConfig Monitor::logConfig() const
{
    std::lock_guard<std::mutex> lk(m_);
    return logCfg_;
}

void Monitor::setLogSensors(const std::set<std::string>& ids)
{
    std::lock_guard<std::mutex> lk(m_);
    logIds_ = ids;
}

std::set<std::string> Monitor::logSensors() const
{
    std::lock_guard<std::mutex> lk(m_);
    return logIds_;
}

void Monitor::setManualLogging(bool on)
{
    std::lock_guard<std::mutex> lk(m_);
    if (manual_ != on) addEventLocked(nowMs(), "LOG", "", on ? "Log manuale richiesto" : "Log manuale fermato");
    manual_ = on;
    logFailed_ = false;
}

bool Monitor::manualLogging() const
{
    std::lock_guard<std::mutex> lk(m_);
    return manual_;
}

void Monitor::setSchedule(const Schedule& s)
{
    std::lock_guard<std::mutex> lk(m_);
    schedule_ = s;
}

Schedule Monitor::schedule() const
{
    std::lock_guard<std::mutex> lk(m_);
    return schedule_;
}

void Monitor::setTriggers(const std::vector<TriggerRule>& rules, bool enabled)
{
    std::lock_guard<std::mutex> lk(m_);
    // conserva lo stato runtime delle regole rimaste identiche (stessa posizione e sensore)
    std::vector<TriggerRule> next = rules;
    for (size_t i = 0; i < next.size(); ++i) {
        if (i < triggers_.size() && triggers_[i].sensorId == next[i].sensorId && triggers_[i].cond == next[i].cond) {
            next[i].active = triggers_[i].active;  // la disattivazione la gestisce evaluateTriggers (evento + post)
            next[i].fireCount = triggers_[i].fireCount;
            next[i].lastValue = triggers_[i].lastValue;
            next[i].hasValue = triggers_[i].hasValue;
            next[i].lastChange = triggers_[i].lastChange;
        } else {
            next[i].resetRuntime();
        }
    }
    triggers_ = std::move(next);
    if (!enabled && triggersEnabled_) triggerHoldUntil_ = 0;
    triggersEnabled_ = enabled;
}

std::vector<TriggerRule> Monitor::triggers() const
{
    std::lock_guard<std::mutex> lk(m_);
    return triggers_;
}

bool Monitor::triggersEnabled() const
{
    std::lock_guard<std::mutex> lk(m_);
    return triggersEnabled_;
}

std::vector<EventEntry> Monitor::eventsSince(std::uint64_t seq) const
{
    std::lock_guard<std::mutex> lk(m_);
    std::vector<EventEntry> out;
    for (const auto& e : events_)
        if (e.seq > seq) out.push_back(e);
    return out;
}

void Monitor::clearEvents()
{
    std::lock_guard<std::mutex> lk(m_);
    events_.clear();
}

bool Monitor::exportEventsCsv(const std::string& path, const CsvFormat& fmt, std::string& err) const
{
    std::deque<EventEntry> copy;
    {
        std::lock_guard<std::mutex> lk(m_);
        copy = events_;
    }
    CsvWriter w;
    if (!w.open(path, fmt, false, &err)) return false;
    w.writeRow({"Data/Ora", "Tipo", "Sensore", "Descrizione"});
    for (const auto& e : copy) w.writeRow({formatDateTime(e.t), e.type, e.sensor, e.text});
    return true;
}

void Monitor::acknowledgeAlarm()
{
    std::lock_guard<std::mutex> lk(m_);
    if (alarmActive_) addEventLocked(nowMs(), "INFO", "", "Allarme tacitato");
    alarmActive_ = false;
}

MonitorStatus Monitor::status() const
{
    std::lock_guard<std::mutex> lk(m_);
    MonitorStatus s;
    s.running = running_;
    s.sensorCount = states_.size();
    s.providers = providerNames_;
    s.samples = samples_;
    s.lastSample = lastSample_;
    s.lastReadMs = lastReadMs_;
    s.logging = log_.isOpen();
    s.logReasons = logReasons_;
    s.logFile = log_.isOpen() ? log_.path() : std::string();
    s.logRows = log_.isOpen() ? log_.rows() : 0;
    s.scheduleActive = scheduleActive_;
    s.alarmActive = alarmActive_;
    s.alarmSeq = alarmSeq_;
    s.lastError = lastError_;
    return s;
}

}  // namespace tmon

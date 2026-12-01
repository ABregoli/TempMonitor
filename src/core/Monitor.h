// Motore di monitoraggio: thread di campionamento, storico, log CSV, programmazione e trigger.
// Tutti i metodi pubblici sono thread-safe.
#pragma once

#include "CsvWriter.h"
#include "History.h"
#include "Scheduler.h"
#include "SensorProvider.h"
#include "Trigger.h"
#include "Types.h"

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace tmon {

struct LogConfig {
    std::string directory;           // vuoto = cartella predefinita
    std::string prefix = "templog";
    int intervalMs = 1000;           // intervallo tra le righe del log
    CsvFormat format;
    bool dailyRotation = true;       // nuovo file a cambio data
    bool saveEvents = true;          // scrive anche <prefix>_eventi.csv
};

enum LogReason : int { LogManual = 1, LogSchedule = 2, LogTrigger = 4 };
std::string logReasonText(int reasons);

struct EventEntry {
    std::uint64_t seq = 0;
    TimeMs t = 0;
    std::string type;    // INFO, LOG, PROG, TRIGGER, ALLARME, ERRORE
    std::string sensor;
    std::string text;
};

struct MonitorStatus {
    bool running = false;
    size_t sensorCount = 0;
    std::string providers;
    std::uint64_t samples = 0;
    TimeMs lastSample = 0;
    int lastReadMs = 0;          // durata dell'ultima lettura sensori
    bool logging = false;
    int logReasons = 0;
    std::string logFile;
    std::uint64_t logRows = 0;
    bool scheduleActive = false;
    bool alarmActive = false;
    std::uint64_t alarmSeq = 0;
    std::string lastError;
};

std::string defaultLogDirectory();

class Monitor {
public:
    Monitor();
    ~Monitor();
    Monitor(const Monitor&) = delete;
    Monitor& operator=(const Monitor&) = delete;

    void start();
    void stop();

    // --- acquisizione ---
    void setSampleIntervalMs(int ms);
    int sampleIntervalMs() const;
    void setSimulated(bool on);  // aggiunge sensori simulati (test di trigger/log)
    bool simulated() const;
    void setHistoryHours(double hours);
    double historyHours() const;
    void requestRescan();

    // --- dati ---
    std::vector<SensorState> sensors() const;
    void history(const std::string& id, TimeMs since, std::vector<Sample>& out) const;
    void resetStats();
    bool exportHistoryCsv(const std::string& path, const std::vector<std::string>& ids, const CsvFormat& fmt,
                          std::string& err) const;

    // --- log ---
    void setLogConfig(const LogConfig& cfg);  // effettivo dal prossimo file
    LogConfig logConfig() const;
    void setLogSensors(const std::set<std::string>& ids);  // vuoto = tutti
    std::set<std::string> logSensors() const;
    void setManualLogging(bool on);
    bool manualLogging() const;

    // --- programmazione ---
    void setSchedule(const Schedule& s);
    Schedule schedule() const;

    // --- trigger ---
    void setTriggers(const std::vector<TriggerRule>& rules, bool enabled);
    std::vector<TriggerRule> triggers() const;  // con stato runtime
    bool triggersEnabled() const;

    // --- eventi / allarmi ---
    std::vector<EventEntry> eventsSince(std::uint64_t seq) const;
    void clearEvents();
    bool exportEventsCsv(const std::string& path, const CsvFormat& fmt, std::string& err) const;
    void acknowledgeAlarm();

    MonitorStatus status() const;

private:
    struct Row {
        TimeMs t;
        std::unordered_map<std::string, float> v;
    };

    void threadMain();
    void doRescan();
    void sampleOnce();
    void updateLoggingLocked(TimeMs now, const std::string& note);
    bool openLogLocked(TimeMs now, int reasons, int preSec);
    void closeLogLocked(TimeMs now, const char* why);
    void writeCurrentRowLocked(TimeMs now, const std::string& note);
    void addEventLocked(TimeMs t, const std::string& type, const std::string& sensor, const std::string& text);
    std::string sensorNameLocked(const std::string& id) const;
    void applyHistorySizeLocked();

    mutable std::mutex m_;
    std::condition_variable cv_;
    std::thread th_;
    std::atomic<bool> stop_{false};
    std::atomic<bool> rescan_{false};
    bool running_ = false;

    // usati solo dal thread di campionamento
    ProviderList providers_;

    // protetti da m_
    int sampleIntervalMs_ = 1000;
    bool simulated_ = false;
    double historyHours_ = 6.0;
    std::string providerNames_;
    std::vector<SensorState> states_;
    std::unordered_map<std::string, size_t> index_;
    History history_;
    std::deque<Row> recent_;  // ultime righe complete, per il pre-trigger
    std::uint64_t samples_ = 0;
    TimeMs lastSample_ = 0;
    int lastReadMs_ = 0;

    LogConfig logCfg_;
    std::set<std::string> logIds_;
    bool manual_ = false;
    CsvWriter log_;
    std::vector<std::string> logColumns_;
    TimeMs lastLogRow_ = 0;
    int logDay_ = 0;
    int logReasons_ = 0;
    bool logFailed_ = false;

    Schedule schedule_;
    bool scheduleActive_ = false;

    std::vector<TriggerRule> triggers_;
    bool triggersEnabled_ = true;
    TimeMs triggerHoldUntil_ = 0;

    std::deque<EventEntry> events_;
    std::uint64_t eventSeq_ = 0;
    bool alarmActive_ = false;
    std::uint64_t alarmSeq_ = 0;
    std::string lastError_;
};

}  // namespace tmon

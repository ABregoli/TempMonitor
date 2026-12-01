// Test del core senza interfaccia grafica: rileva i sensori, prova programmazione e trigger
// sui sensori simulati e scrive i CSV in una cartella temporanea.
#include "core/Monitor.h"
#include "core/Scheduler.h"
#include "core/TimeUtil.h"

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <thread>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

using namespace tmon;

static int failures = 0;
#define CHECK(c)                                                         \
    do {                                                                 \
        if (!(c)) {                                                      \
            std::printf("  FALLITO: %s (riga %d)\n", #c, __LINE__);      \
            ++failures;                                                  \
        }                                                                \
    } while (0)

static void testSchedule()
{
    std::printf("[programmazione]\n");
    std::tm lt{};
    lt.tm_wday = 1;  // lunedì
    lt.tm_hour = 23;
    lt.tm_min = 30;
    ScheduleEntry night;
    night.days = 1;  // solo lunedì
    night.startMin = 22 * 60;
    night.endMin = 6 * 60;
    CHECK(night.isActive(lt));
    lt.tm_wday = 2;  // martedì 05:00 -> parte notturna del lunedì
    lt.tm_hour = 5;
    CHECK(night.isActive(lt));
    lt.tm_hour = 7;
    CHECK(!night.isActive(lt));
    int m = 0;
    CHECK(parseHHMM("08:15", m) && m == 495);
    CHECK(!parseHHMM("8:75", m));
    std::printf("  %s\n", night.describe().c_str());
}

static void testTrigger()
{
    std::printf("[trigger]\n");
    std::vector<TriggerRule> rules(1);
    rules[0].sensorId = "x";
    rules[0].threshold = 50;
    rules[0].hysteresis = 5;
    rules[0].minDurationSec = 2;
    double val = 0;
    ValueFn vf = [&](const std::string&, double& o) { o = val; return true; };
    std::vector<TriggerEvent> ev;
    val = 60;
    evaluateTriggers(rules, 1000, vf, vf, ev);
    CHECK(ev.empty() && !rules[0].active);  // durata minima non ancora raggiunta
    evaluateTriggers(rules, 3500, vf, vf, ev);
    CHECK(ev.size() == 1 && rules[0].active);
    val = 47;
    evaluateTriggers(rules, 4000, vf, vf, ev);
    CHECK(rules[0].active);  // isteresi
    val = 44;
    evaluateTriggers(rules, 5000, vf, vf, ev);
    CHECK(!rules[0].active && ev.size() == 2);
}

int main()
{
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);  // per visualizzare correttamente il simbolo °
#endif
    testSchedule();
    testTrigger();

    std::printf("[monitor]\n");
    auto dir = std::filesystem::temp_directory_path() / "tempmonitor_selftest";
    std::filesystem::remove_all(dir);

    Monitor mon;
    LogConfig cfg;
    cfg.directory = dir.u8string();
    cfg.prefix = "test";
    cfg.intervalMs = 200;
    mon.setLogConfig(cfg);
    mon.setSampleIntervalMs(200);
    mon.setSimulated(true);

    TriggerRule r;
    r.sensorId = "sim:ssd";
    r.cond = TriggerCondition::Above;
    r.threshold = 0;  // scatta subito
    r.preSec = 1;
    r.postSec = 1;
    r.alarm = true;
    mon.setTriggers({r}, true);
    mon.start();
    std::this_thread::sleep_for(std::chrono::milliseconds(2500));

    auto sensors = mon.sensors();
    std::printf("  sensori rilevati: %zu\n", sensors.size());
    for (const auto& s : sensors)
        std::printf("   - %-45s %-20s %6.1f °C %s\n", s.info.displayName().c_str(), s.info.source.c_str(), s.value,
                    s.valid ? "" : "(non valido)");
    CHECK(sensors.size() >= 3);

    auto st = mon.status();
    std::printf("  log: %s, righe %llu, motivo %s, allarme %d\n", st.logFile.c_str(), (unsigned long long)st.logRows,
                logReasonText(st.logReasons).c_str(), int(st.alarmActive));
    CHECK(st.logging && st.logRows > 3);
    CHECK(st.alarmActive);

    // disattiva il trigger: deve chiudere il file dopo il post-trigger
    r.enabled = false;
    mon.setTriggers({r}, true);
    std::this_thread::sleep_for(std::chrono::milliseconds(1800));
    st = mon.status();
    CHECK(!st.logging);

    std::string err;
    std::vector<std::string> ids;
    for (const auto& s : sensors) ids.push_back(s.info.id);
    CHECK(mon.exportHistoryCsv((dir / "storico.csv").u8string(), ids, cfg.format, err));
    CHECK(mon.exportEventsCsv((dir / "eventi_export.csv").u8string(), cfg.format, err));
    mon.stop();

    for (const auto& e : mon.eventsSince(0))
        std::printf("  %s %-8s %-22s %s\n", formatTimeOfDay(e.t).c_str(), e.type.c_str(), e.sensor.c_str(),
                    e.text.c_str());
    for (const auto& f : std::filesystem::directory_iterator(dir))
        std::printf("  file: %s (%llu byte)\n", f.path().filename().string().c_str(),
                    (unsigned long long)std::filesystem::file_size(f.path()));

    std::printf(failures ? "\nTEST FALLITI: %d\n" : "\nTutti i test superati\n", failures);
    return failures ? 1 : 0;
}

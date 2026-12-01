// TempMonitor - tipi di base condivisi
#pragma once

#include <chrono>
#include <cstdint>
#include <string>

namespace tmon {

using TimeMs = std::int64_t;  // millisecondi da epoch (UTC)

inline TimeMs nowMs()
{
    using namespace std::chrono;
    return duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
}

// Descrizione statica di un sensore rilevato
struct SensorInfo {
    std::string id;      // identificativo stabile (usato da impostazioni, log e trigger)
    std::string name;    // nome leggibile del sensore
    std::string group;   // componente: CPU, GPU, disco, zona termica...
    std::string source;  // backend che lo fornisce (WMI, hwmon, SMC, NVML...)

    std::string displayName() const { return group.empty() ? name : group + " - " + name; }
};

// Lettura istantanea
struct SensorReading {
    std::string id;
    double value = 0.0;  // gradi Celsius
    bool valid = false;
};

// Stato corrente + statistiche di sessione
struct SensorState {
    SensorInfo info;
    double value = 0.0;
    bool valid = false;
    TimeMs lastUpdate = 0;

    double minV = 0.0, maxV = 0.0, sum = 0.0;
    std::uint64_t count = 0;

    double avg() const { return count ? sum / double(count) : 0.0; }

    void addStat(double v)
    {
        if (count == 0) { minV = maxV = v; }
        else {
            if (v < minV) minV = v;
            if (v > maxV) maxV = v;
        }
        sum += v;
        ++count;
    }
    void resetStats() { minV = maxV = sum = 0.0; count = 0; }
};

// Campione dello storico (float per contenere la memoria)
struct Sample {
    TimeMs t;
    float v;
};

}  // namespace tmon

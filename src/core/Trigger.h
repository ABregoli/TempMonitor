// Trigger su soglia / velocità di salita, con isteresi e durata minima
#pragma once

#include "Types.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace tmon {

enum class TriggerCondition : int {
    Above = 0,     // valore > soglia
    Below = 1,     // valore < soglia
    RiseRate = 2,  // salita > soglia °C/min (calcolata sull'ultimo minuto)
};

const char* conditionLabel(TriggerCondition c);

struct TriggerRule {
    // --- configurazione ---
    bool enabled = true;
    std::string sensorId;
    TriggerCondition cond = TriggerCondition::Above;
    double threshold = 80.0;
    double hysteresis = 2.0;  // il trigger rientra a soglia -/+ isteresi
    int minDurationSec = 0;   // la condizione deve persistere almeno questo tempo
    bool startLog = true;     // avvia la registrazione CSV
    int preSec = 30;          // secondi di pre-trigger scritti all'apertura del file
    int postSec = 60;         // secondi di registrazione dopo il rientro
    bool alarm = false;       // segnalazione acustica/visiva

    // --- stato runtime (non salvato) ---
    bool active = false;
    TimeMs pendingSince = 0;
    TimeMs lastChange = 0;
    std::uint32_t fireCount = 0;
    double lastValue = 0.0;
    bool hasValue = false;

    std::string describe(const std::string& sensorName) const;
    void resetRuntime()
    {
        active = false;
        pendingSince = lastChange = 0;
        fireCount = 0;
        hasValue = false;
    }
};

struct TriggerEvent {
    size_t rule;
    bool activated;  // true = scattato, false = rientrato
    double value;
};

using ValueFn = std::function<bool(const std::string& id, double& out)>;

void evaluateTriggers(std::vector<TriggerRule>& rules, TimeMs now, const ValueFn& valueOf, const ValueFn& rateOf,
                      std::vector<TriggerEvent>& events);

}  // namespace tmon

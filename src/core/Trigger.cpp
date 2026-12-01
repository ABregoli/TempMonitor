#include "Trigger.h"

#include <cstdio>

namespace tmon {

const char* conditionLabel(TriggerCondition c)
{
    switch (c) {
    case TriggerCondition::Above: return ">";
    case TriggerCondition::Below: return "<";
    case TriggerCondition::RiseRate: return "salita >";
    }
    return "?";
}

std::string TriggerRule::describe(const std::string& sensorName) const
{
    char buf[256];
    const char* unit = cond == TriggerCondition::RiseRate ? "°C/min" : "°C";
    std::snprintf(buf, sizeof buf, "%s %s %.1f %s (ist. %.1f, %ds)", sensorName.c_str(), conditionLabel(cond),
                  threshold, unit, hysteresis, minDurationSec);
    std::string s(buf);
    if (startLog) {
        std::snprintf(buf, sizeof buf, " -> LOG pre %ds/post %ds", preSec, postSec);
        s += buf;
    }
    if (alarm) s += " -> ALLARME";
    if (!startLog && !alarm) s += " -> solo evento";
    return s;
}

void evaluateTriggers(std::vector<TriggerRule>& rules, TimeMs now, const ValueFn& valueOf, const ValueFn& rateOf,
                      std::vector<TriggerEvent>& events)
{
    for (size_t i = 0; i < rules.size(); ++i) {
        TriggerRule& r = rules[i];
        if (!r.enabled) {
            if (r.active) {
                r.active = false;
                r.lastChange = now;
                events.push_back({i, false, r.lastValue});
            }
            r.pendingSince = 0;
            continue;
        }

        double v = 0.0;
        bool ok = (r.cond == TriggerCondition::RiseRate) ? rateOf(r.sensorId, v) : valueOf(r.sensorId, v);
        if (!ok) {  // sensore non disponibile: mantiene lo stato
            r.pendingSince = 0;
            continue;
        }
        r.lastValue = v;
        r.hasValue = true;

        bool on = false, off = false;
        switch (r.cond) {
        case TriggerCondition::Above:
        case TriggerCondition::RiseRate:
            on = v > r.threshold;
            off = v <= r.threshold - r.hysteresis;
            break;
        case TriggerCondition::Below:
            on = v < r.threshold;
            off = v >= r.threshold + r.hysteresis;
            break;
        }

        if (!r.active) {
            if (on) {
                if (r.pendingSince == 0) r.pendingSince = now;
                if (now - r.pendingSince >= TimeMs(r.minDurationSec) * 1000) {
                    r.active = true;
                    r.lastChange = now;
                    r.pendingSince = 0;
                    ++r.fireCount;
                    events.push_back({i, true, v});
                }
            } else {
                r.pendingSince = 0;
            }
        } else if (off) {
            r.active = false;
            r.lastChange = now;
            events.push_back({i, false, v});
        }
    }
}

}  // namespace tmon

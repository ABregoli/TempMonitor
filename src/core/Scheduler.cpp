#include "Scheduler.h"

#include "TimeUtil.h"

#include <cstdio>

namespace tmon {

const char* const kDayShort[7] = {"Lun", "Mar", "Mer", "Gio", "Ven", "Sab", "Dom"};

static inline bool dayOn(std::uint8_t mask, int d) { return (mask >> d) & 1; }

bool ScheduleEntry::isActive(const std::tm& lt) const
{
    if (!enabled) return false;
    int d = (lt.tm_wday + 6) % 7;  // tm_wday: 0 = domenica -> 0 = lunedì
    int m = lt.tm_hour * 60 + lt.tm_min;
    if (startMin == endMin) return dayOn(days, d);
    if (startMin < endMin) return dayOn(days, d) && m >= startMin && m < endMin;
    // fascia notturna: la parte dopo mezzanotte appartiene al giorno precedente
    return (dayOn(days, d) && m >= startMin) || (dayOn(days, (d + 6) % 7) && m < endMin);
}

std::string ScheduleEntry::describe() const
{
    std::string s = enabled ? "[ON]  " : "[OFF] ";
    if (days == 0x7F) s += "Tutti i giorni";
    else if (days == 0x1F) s += "Lun-Ven";
    else if (days == 0x60) s += "Sab-Dom";
    else {
        bool first = true;
        for (int i = 0; i < 7; ++i)
            if (dayOn(days, i)) {
                if (!first) s += ",";
                s += kDayShort[i];
                first = false;
            }
        if (first) s += "(nessun giorno)";
    }
    s += "  ";
    if (startMin == endMin) s += "intera giornata";
    else {
        s += formatHHMM(startMin) + " - " + formatHHMM(endMin);
        if (endMin < startMin) s += " (+1g)";
    }
    return s;
}

bool Schedule::isActive(TimeMs now) const
{
    if (!enabled) return false;
    std::tm lt = toLocalTm(now);
    for (const auto& e : entries)
        if (e.isActive(lt)) return true;
    return false;
}

std::string formatHHMM(int minutes)
{
    char buf[16];
    std::snprintf(buf, sizeof buf, "%02d:%02d", (minutes / 60) % 24, minutes % 60);
    return buf;
}

bool parseHHMM(const std::string& s, int& minutes)
{
    int h = 0, m = 0;
    char extra = 0;
    int n = std::sscanf(s.c_str(), "%d:%d%c", &h, &m, &extra);
    if (n == 1) m = 0;               // "8" -> 08:00
    else if (n != 2) return false;
    if (h < 0 || h > 24 || m < 0 || m > 59) return false;
    if (h == 24) { h = 0; m = 0; }  // 24:00 = mezzanotte
    minutes = h * 60 + m;
    return true;
}

}  // namespace tmon

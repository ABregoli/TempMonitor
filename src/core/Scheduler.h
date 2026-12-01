// Programmazione settimanale della registrazione
#pragma once

#include "Types.h"

#include <cstdint>
#include <ctime>
#include <string>
#include <vector>

namespace tmon {

extern const char* const kDayShort[7];  // Lun..Dom

struct ScheduleEntry {
    bool enabled = true;
    std::uint8_t days = 0x1F;  // bit0 = lunedì ... bit6 = domenica (default lun-ven)
    int startMin = 8 * 60;     // minuti dalla mezzanotte
    int endMin = 18 * 60;      // se < startMin la fascia attraversa la mezzanotte; se == tutto il giorno

    bool isActive(const std::tm& lt) const;
    std::string describe() const;
};

struct Schedule {
    bool enabled = false;
    std::vector<ScheduleEntry> entries;

    bool isActive(TimeMs now) const;
};

std::string formatHHMM(int minutes);
bool parseHHMM(const std::string& s, int& minutes);

}  // namespace tmon

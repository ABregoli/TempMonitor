#pragma once

#include "Types.h"

#include <ctime>
#include <string>

namespace tmon {

std::tm toLocalTm(TimeMs ms);
std::string formatDateTime(TimeMs ms, bool withMillis = true);    // 2026-12-01 10:15:30.250
std::string formatTimeOfDay(TimeMs ms, bool withSeconds = true);  // 10:15:30
std::string formatFileStamp(TimeMs ms);                           // 20261201_101530
int dayKey(TimeMs ms);                                            // 20261201

}  // namespace tmon

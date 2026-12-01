#include "TimeUtil.h"

#include <cstdio>

namespace tmon {

std::tm toLocalTm(TimeMs ms)
{
    std::time_t t = static_cast<std::time_t>(ms / 1000);
    std::tm out{};
#ifdef _WIN32
    localtime_s(&out, &t);
#else
    localtime_r(&t, &out);
#endif
    return out;
}

std::string formatDateTime(TimeMs ms, bool withMillis)
{
    std::tm lt = toLocalTm(ms);
    char buf[64];
    if (withMillis)
        std::snprintf(buf, sizeof buf, "%04d-%02d-%02d %02d:%02d:%02d.%03d", lt.tm_year + 1900, lt.tm_mon + 1,
                      lt.tm_mday, lt.tm_hour, lt.tm_min, lt.tm_sec, int(ms % 1000));
    else
        std::snprintf(buf, sizeof buf, "%04d-%02d-%02d %02d:%02d:%02d", lt.tm_year + 1900, lt.tm_mon + 1,
                      lt.tm_mday, lt.tm_hour, lt.tm_min, lt.tm_sec);
    return buf;
}

std::string formatTimeOfDay(TimeMs ms, bool withSeconds)
{
    std::tm lt = toLocalTm(ms);
    char buf[32];
    if (withSeconds)
        std::snprintf(buf, sizeof buf, "%02d:%02d:%02d", lt.tm_hour, lt.tm_min, lt.tm_sec);
    else
        std::snprintf(buf, sizeof buf, "%02d:%02d", lt.tm_hour, lt.tm_min);
    return buf;
}

std::string formatFileStamp(TimeMs ms)
{
    std::tm lt = toLocalTm(ms);
    char buf[32];
    std::snprintf(buf, sizeof buf, "%04d%02d%02d_%02d%02d%02d", lt.tm_year + 1900, lt.tm_mon + 1, lt.tm_mday,
                  lt.tm_hour, lt.tm_min, lt.tm_sec);
    return buf;
}

int dayKey(TimeMs ms)
{
    std::tm lt = toLocalTm(ms);
    return (lt.tm_year + 1900) * 10000 + (lt.tm_mon + 1) * 100 + lt.tm_mday;
}

}  // namespace tmon

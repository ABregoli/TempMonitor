// Storico in memoria (buffer circolare per sensore). Non thread-safe: protetto da Monitor.
#pragma once

#include "Types.h"

#include <deque>
#include <string>
#include <unordered_map>
#include <vector>

namespace tmon {

class History {
public:
    explicit History(size_t maxSamples = 21600) : max_(maxSamples) {}

    void setMaxSamples(size_t n);
    size_t maxSamples() const { return max_; }

    void add(const std::string& id, TimeMs t, double v);
    void get(const std::string& id, TimeMs since, std::vector<Sample>& out) const;
    // Ultimo campione con t <= target; se lo storico è più corto, il più vecchio disponibile
    bool sampleNear(const std::string& id, TimeMs target, Sample& out) const;
    void ids(std::vector<std::string>& out) const;
    void clear() { data_.clear(); }

private:
    size_t max_;
    std::unordered_map<std::string, std::deque<Sample>> data_;
};

}  // namespace tmon

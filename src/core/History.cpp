#include "History.h"

#include <algorithm>

namespace tmon {

void History::setMaxSamples(size_t n)
{
    max_ = n < 10 ? 10 : n;
    for (auto& kv : data_)
        while (kv.second.size() > max_) kv.second.pop_front();
}

void History::add(const std::string& id, TimeMs t, double v)
{
    auto& d = data_[id];
    d.push_back(Sample{t, static_cast<float>(v)});
    while (d.size() > max_) d.pop_front();
}

void History::get(const std::string& id, TimeMs since, std::vector<Sample>& out) const
{
    out.clear();
    auto it = data_.find(id);
    if (it == data_.end()) return;
    const auto& d = it->second;
    auto first = std::lower_bound(d.begin(), d.end(), since,
                                  [](const Sample& s, TimeMs t) { return s.t < t; });
    out.assign(first, d.end());
}

bool History::sampleNear(const std::string& id, TimeMs target, Sample& out) const
{
    auto it = data_.find(id);
    if (it == data_.end() || it->second.empty()) return false;
    const auto& d = it->second;
    auto ub = std::upper_bound(d.begin(), d.end(), target,
                               [](TimeMs t, const Sample& s) { return t < s.t; });
    if (ub == d.begin()) out = d.front();
    else out = *(ub - 1);
    return true;
}

void History::ids(std::vector<std::string>& out) const
{
    out.clear();
    for (const auto& kv : data_) out.push_back(kv.first);
}

}  // namespace tmon

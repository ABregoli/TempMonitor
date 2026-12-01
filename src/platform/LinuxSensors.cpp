// Linux: /sys/class/hwmon (coretemp, k10temp, nvme, amdgpu, drivetemp...) e /sys/class/thermal
#if defined(__linux__)

#include "core/SensorProvider.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>
#include <regex>

namespace fs = std::filesystem;

namespace tmon {

namespace {

bool readLine(const fs::path& p, std::string& out)
{
    std::ifstream f(p);
    if (!f) return false;
    std::getline(f, out);
    while (!out.empty() && (out.back() == '\n' || out.back() == '\r' || out.back() == ' ')) out.pop_back();
    return true;
}

bool readMilliCelsius(const fs::path& p, double& v)
{
    std::string s;
    if (!readLine(p, s) || s.empty()) return false;
    try {
        v = std::stod(s) / 1000.0;
    } catch (...) {
        return false;
    }
    return v > -60.0 && v < 200.0;  // scarta valori fuori scala (sensori scollegati)
}

std::string prettyChip(const std::string& chip)
{
    static const std::map<std::string, std::string> names = {
        {"coretemp", "CPU Intel"}, {"k10temp", "CPU AMD"},     {"zenpower", "CPU AMD"},
        {"nvme", "NVMe"},          {"drivetemp", "Disco"},     {"amdgpu", "GPU AMD"},
        {"nouveau", "GPU NVIDIA"}, {"radeon", "GPU AMD"},      {"i915", "GPU Intel"},
        {"acpitz", "ACPI"},        {"iwlwifi_1", "Wi-Fi"},     {"pch_cannonlake", "Chipset"},
        {"cpu_thermal", "CPU"},    {"soc_thermal", "SoC"},     {"thinkpad", "ThinkPad EC"},
    };
    auto it = names.find(chip);
    return it != names.end() ? it->second + " (" + chip + ")" : chip;
}

struct Entry {
    SensorInfo info;
    fs::path input;
};

class HwmonProvider : public ISensorProvider {
public:
    std::string name() const override { return "hwmon"; }

    bool init() override { return fs::exists("/sys/class/hwmon"); }

    std::vector<SensorInfo> enumerate() override
    {
        entries_.clear();
        std::error_code ec;
        static const std::regex re("temp([0-9]+)_input");
        std::vector<fs::path> dirs;
        for (const auto& d : fs::directory_iterator("/sys/class/hwmon", ec)) dirs.push_back(d.path());
        std::sort(dirs.begin(), dirs.end());

        for (const auto& dir : dirs) {
            std::string chip;
            if (!readLine(dir / "name", chip)) chip = dir.filename().string();
            // nome del dispositivo stabile tra i riavvii (es. indirizzo PCI) invece di hwmonN
            std::string dev = dir.filename().string();
            std::error_code ec2;
            fs::path canon = fs::canonical(dir / "device", ec2);
            if (!ec2) dev = canon.filename().string();

            std::vector<std::pair<int, fs::path>> temps;
            for (const auto& f : fs::directory_iterator(dir, ec2)) {
                std::smatch m;
                std::string fn = f.path().filename().string();
                if (std::regex_match(fn, m, re)) temps.push_back({std::stoi(m[1].str()), f.path()});
            }
            std::sort(temps.begin(), temps.end());
            for (const auto& t : temps) {
                std::string label;
                if (!readLine(dir / ("temp" + std::to_string(t.first) + "_label"), label) || label.empty())
                    label = "temp" + std::to_string(t.first);
                Entry e;
                e.input = t.second;
                e.info.id = "hwmon:" + chip + "@" + dev + ":temp" + std::to_string(t.first);
                e.info.name = label;
                e.info.group = prettyChip(chip) + (dev.rfind("hwmon", 0) == 0 ? "" : " [" + dev + "]");
                e.info.source = "hwmon";
                double v;
                if (readMilliCelsius(e.input, v)) entries_.push_back(e);
            }
        }
        std::vector<SensorInfo> out;
        for (const auto& e : entries_) out.push_back(e.info);
        return out;
    }

    void read(std::vector<SensorReading>& out) override
    {
        for (const auto& e : entries_) {
            SensorReading r;
            r.id = e.info.id;
            r.valid = readMilliCelsius(e.input, r.value);
            out.push_back(r);
        }
    }

private:
    std::vector<Entry> entries_;
};

class ThermalZoneProvider : public ISensorProvider {
public:
    std::string name() const override { return "thermal_zone"; }

    bool init() override { return fs::exists("/sys/class/thermal"); }

    std::vector<SensorInfo> enumerate() override
    {
        entries_.clear();
        std::error_code ec;
        std::vector<fs::path> zones;
        for (const auto& d : fs::directory_iterator("/sys/class/thermal", ec))
            if (d.path().filename().string().rfind("thermal_zone", 0) == 0) zones.push_back(d.path());
        std::sort(zones.begin(), zones.end());
        for (const auto& z : zones) {
            std::string type;
            readLine(z / "type", type);
            Entry e;
            e.input = z / "temp";
            e.info.id = "thermal:" + z.filename().string() + ":" + type;
            e.info.name = type.empty() ? z.filename().string() : type;
            e.info.group = "Zona termica " + z.filename().string().substr(12);
            e.info.source = "thermal_zone";
            double v;
            if (readMilliCelsius(e.input, v)) entries_.push_back(e);
        }
        std::vector<SensorInfo> out;
        for (const auto& e : entries_) out.push_back(e.info);
        return out;
    }

    void read(std::vector<SensorReading>& out) override
    {
        for (const auto& e : entries_) {
            SensorReading r;
            r.id = e.info.id;
            r.valid = readMilliCelsius(e.input, r.value);
            out.push_back(r);
        }
    }

private:
    std::vector<Entry> entries_;
};

}  // namespace

void addPlatformProviders(ProviderList& out)
{
    out.push_back(std::make_unique<HwmonProvider>());
    out.push_back(std::make_unique<ThermalZoneProvider>());
}

}  // namespace tmon

#endif  // __linux__

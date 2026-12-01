// Sensori simulati: utili per provare grafico, trigger e log senza hardware reale
#include "core/SensorProvider.h"

#include <cmath>
#include <random>

namespace tmon {

namespace {

class SimulatedProvider : public ISensorProvider {
public:
    std::string name() const override { return "Simulazione"; }

    std::vector<SensorInfo> enumerate() override
    {
        return {
            {"sim:cpu", "CPU Package", "Simulato", "Simulazione"},
            {"sim:gpu", "GPU Core", "Simulato", "Simulazione"},
            {"sim:ssd", "SSD", "Simulato", "Simulazione"},
        };
    }

    void read(std::vector<SensorReading>& out) override
    {
        const double pi = 3.14159265358979;
        double t = double(nowMs() % 86400000) / 1000.0;
        std::normal_distribution<double> noise(0.0, 0.4);
        // CPU: carico periodico con picchi oltre 80 °C ogni 2 minuti
        double cpu = 52.0 + 22.0 * std::pow(std::sin(2 * pi * t / 120.0), 9) + 8.0 * std::sin(2 * pi * t / 37.0);
        double gpu = 48.0 + 18.0 * std::sin(2 * pi * t / 300.0) + noise(rng_);
        double ssd = 38.0 + 4.0 * std::sin(2 * pi * t / 900.0) + noise(rng_) * 0.3;
        out.push_back({"sim:cpu", cpu + noise(rng_), true});
        out.push_back({"sim:gpu", gpu, true});
        out.push_back({"sim:ssd", ssd, true});
    }

private:
    std::mt19937 rng_{std::random_device{}()};
};

}  // namespace

std::unique_ptr<ISensorProvider> createSimulatedProvider() { return std::make_unique<SimulatedProvider>(); }

}  // namespace tmon

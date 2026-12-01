// Interfaccia dei backend sensori (uno o più per piattaforma)
#pragma once

#include "Types.h"

#include <memory>
#include <string>
#include <vector>

namespace tmon {

class ISensorProvider {
public:
    virtual ~ISensorProvider() = default;

    virtual std::string name() const = 0;
    // Chiamato nel thread di campionamento (es. inizializzazione COM su Windows).
    // false = backend non disponibile su questo sistema.
    virtual bool init() { return true; }
    virtual std::vector<SensorInfo> enumerate() = 0;
    // Aggiunge a 'out' una lettura per ogni sensore enumerato
    virtual void read(std::vector<SensorReading>& out) = 0;
};

using ProviderList = std::vector<std::unique_ptr<ISensorProvider>>;

// Implementate nei file platform/*.cpp
void addPlatformProviders(ProviderList& out);          // Windows / Linux / macOS
std::unique_ptr<ISensorProvider> createNvmlProvider();  // GPU NVIDIA (Windows/Linux), può essere nullptr
std::unique_ptr<ISensorProvider> createSimulatedProvider();

// Crea l'elenco completo dei backend
void createAllProviders(ProviderList& out, bool includeSimulated);

}  // namespace tmon

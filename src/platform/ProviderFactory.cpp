#include "core/SensorProvider.h"

namespace tmon {

#if !defined(_WIN32) && !defined(__linux__) && !defined(__APPLE__)
void addPlatformProviders(ProviderList&) {}  // piattaforma non supportata: solo simulazione
#endif

void createAllProviders(ProviderList& out, bool includeSimulated)
{
    addPlatformProviders(out);
    if (auto nv = createNvmlProvider()) out.push_back(std::move(nv));
    if (includeSimulated) out.push_back(createSimulatedProvider());
}

}  // namespace tmon

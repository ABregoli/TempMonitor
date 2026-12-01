// GPU NVIDIA tramite NVML caricata dinamicamente (nvml.dll / libnvidia-ml.so.1).
// Nessuna dipendenza di compilazione: se il driver non c'è il backend viene semplicemente saltato.
#include "core/SensorProvider.h"

#if defined(_WIN32) || defined(__linux__)

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace tmon {

namespace {

typedef int nvmlReturn_t;  // 0 = NVML_SUCCESS
typedef struct nvmlDevice_st* nvmlDevice_t;
typedef nvmlReturn_t (*PFN_Init)(void);
typedef nvmlReturn_t (*PFN_Shutdown)(void);
typedef nvmlReturn_t (*PFN_GetCount)(unsigned int*);
typedef nvmlReturn_t (*PFN_GetHandle)(unsigned int, nvmlDevice_t*);
typedef nvmlReturn_t (*PFN_GetName)(nvmlDevice_t, char*, unsigned int);
typedef nvmlReturn_t (*PFN_GetTemp)(nvmlDevice_t, int, unsigned int*);
const int NVML_TEMPERATURE_GPU = 0;

class NvmlProvider : public ISensorProvider {
public:
    ~NvmlProvider() override
    {
        if (initialized_ && shutdown_) shutdown_();
#ifdef _WIN32
        if (lib_) FreeLibrary(static_cast<HMODULE>(lib_));
#else
        if (lib_) dlclose(lib_);
#endif
    }

    std::string name() const override { return "NVML"; }

    bool init() override
    {
#ifdef _WIN32
        HMODULE h = LoadLibraryExW(L"nvml.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!h) h = LoadLibraryW(L"C:\\Program Files\\NVIDIA Corporation\\NVSMI\\nvml.dll");
        lib_ = h;
        auto sym = [h](const char* n) { return reinterpret_cast<void*>(GetProcAddress(h, n)); };
#else
        lib_ = dlopen("libnvidia-ml.so.1", RTLD_NOW);
        void* h = lib_;
        auto sym = [h](const char* n) { return dlsym(h, n); };
#endif
        if (!lib_) return false;
        init_ = reinterpret_cast<PFN_Init>(sym("nvmlInit_v2"));
        shutdown_ = reinterpret_cast<PFN_Shutdown>(sym("nvmlShutdown"));
        getCount_ = reinterpret_cast<PFN_GetCount>(sym("nvmlDeviceGetCount_v2"));
        getHandle_ = reinterpret_cast<PFN_GetHandle>(sym("nvmlDeviceGetHandleByIndex_v2"));
        getName_ = reinterpret_cast<PFN_GetName>(sym("nvmlDeviceGetName"));
        getTemp_ = reinterpret_cast<PFN_GetTemp>(sym("nvmlDeviceGetTemperature"));
        if (!init_ || !shutdown_ || !getCount_ || !getHandle_ || !getTemp_) return false;
        initialized_ = init_() == 0;
        return initialized_;
    }

    std::vector<SensorInfo> enumerate() override
    {
        std::vector<SensorInfo> out;
        devices_.clear();
        unsigned int n = 0;
        if (getCount_(&n) != 0) return out;
        for (unsigned int i = 0; i < n; ++i) {
            nvmlDevice_t d = nullptr;
            if (getHandle_(i, &d) != 0) continue;
            char nm[96] = "GPU NVIDIA";
            if (getName_) getName_(d, nm, sizeof nm);
            devices_.push_back(d);
            out.push_back({"nvml:gpu" + std::to_string(i), "GPU Core", std::string(nm) + " #" + std::to_string(i),
                           "NVML"});
        }
        return out;
    }

    void read(std::vector<SensorReading>& out) override
    {
        for (size_t i = 0; i < devices_.size(); ++i) {
            unsigned int t = 0;
            SensorReading r;
            r.id = "nvml:gpu" + std::to_string(i);
            r.valid = getTemp_(devices_[i], NVML_TEMPERATURE_GPU, &t) == 0;
            r.value = double(t);
            out.push_back(r);
        }
    }

private:
    void* lib_ = nullptr;
    bool initialized_ = false;
    PFN_Init init_ = nullptr;
    PFN_Shutdown shutdown_ = nullptr;
    PFN_GetCount getCount_ = nullptr;
    PFN_GetHandle getHandle_ = nullptr;
    PFN_GetName getName_ = nullptr;
    PFN_GetTemp getTemp_ = nullptr;
    std::vector<nvmlDevice_t> devices_;
};

}  // namespace

std::unique_ptr<ISensorProvider> createNvmlProvider() { return std::make_unique<NvmlProvider>(); }

}  // namespace tmon

#else  // macOS e altri: nessuna NVML

namespace tmon {
std::unique_ptr<ISensorProvider> createNvmlProvider() { return nullptr; }
}  // namespace tmon

#endif

// Windows: sensori via WMI
//  1) LibreHardwareMonitor / OpenHardwareMonitor (namespace ROOT\LibreHardwareMonitor, ROOT\OpenHardwareMonitor)
//     -> CPU per core, GPU, dischi, scheda madre. Richiede LHM/OHM in esecuzione.
//  2) Zone termiche ACPI: contatori prestazioni Win32_PerfFormattedData_Counters_ThermalZoneInformation
//     (nessun privilegio richiesto), in alternativa MSAcpi_ThermalZoneTemperature (richiede amministratore).
#if defined(_WIN32)

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef _WIN32_DCOM
#define _WIN32_DCOM
#endif
#include <windows.h>
#include <objbase.h>
#include <oleauto.h>
#include <wbemidl.h>

#include "core/SensorProvider.h"

#include <cwchar>
#include <map>

#ifdef _MSC_VER
#pragma comment(lib, "wbemuuid.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "oleaut32.lib")
#endif

namespace tmon {

namespace {

std::string narrow(const wchar_t* w)
{
    if (!w) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    if (n <= 1) return {};
    std::string s(n - 1, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w, -1, &s[0], n, nullptr, nullptr);
    return s;
}

// Inizializzazione COM per il thread corrente (thread di campionamento)
class ComScope {
public:
    bool init()
    {
        HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        if (SUCCEEDED(hr)) owned_ = true;
        else if (hr != RPC_E_CHANGED_MODE) return false;
        static bool securityDone = false;
        if (!securityDone) {
            // può fallire con RPC_E_TOO_LATE se già impostata dal processo: non è un errore
            CoInitializeSecurity(nullptr, -1, nullptr, nullptr, RPC_C_AUTHN_LEVEL_DEFAULT,
                                 RPC_C_IMP_LEVEL_IMPERSONATE, nullptr, EOAC_NONE, nullptr);
            securityDone = true;
        }
        return true;
    }
    ~ComScope()
    {
        if (owned_) CoUninitialize();
    }

private:
    bool owned_ = false;
};

class Wmi {
public:
    ~Wmi() { release(); }

    bool connect(const wchar_t* ns)
    {
        release();
        HRESULT hr = CoCreateInstance(CLSID_WbemLocator, nullptr, CLSCTX_INPROC_SERVER, IID_IWbemLocator,
                                      reinterpret_cast<void**>(&loc_));
        if (FAILED(hr)) {
            loc_ = nullptr;
            return false;
        }
        BSTR bns = SysAllocString(ns);
        hr = loc_->ConnectServer(bns, nullptr, nullptr, nullptr, 0, nullptr, nullptr, &svc_);
        SysFreeString(bns);
        if (FAILED(hr)) {
            svc_ = nullptr;
            return false;
        }
        CoSetProxyBlanket(svc_, RPC_C_AUTHN_WINNT, RPC_C_AUTHZ_NONE, nullptr, RPC_C_AUTHN_LEVEL_CALL,
                          RPC_C_IMP_LEVEL_IMPERSONATE, nullptr, EOAC_NONE);
        return true;
    }

    template <class F>
    bool query(const wchar_t* wql, F&& fn)
    {
        if (!svc_) return false;
        BSTR lang = SysAllocString(L"WQL");
        BSTR q = SysAllocString(wql);
        IEnumWbemClassObject* en = nullptr;
        HRESULT hr = svc_->ExecQuery(lang, q, WBEM_FLAG_FORWARD_ONLY | WBEM_FLAG_RETURN_IMMEDIATELY, nullptr, &en);
        SysFreeString(lang);
        SysFreeString(q);
        if (FAILED(hr) || !en) return false;
        IWbemClassObject* obj = nullptr;
        ULONG ret = 0;
        while (en->Next(5000, 1, &obj, &ret) == WBEM_S_NO_ERROR && ret == 1) {
            fn(obj);
            obj->Release();
        }
        en->Release();
        return true;
    }

private:
    void release()
    {
        if (svc_) svc_->Release();
        if (loc_) loc_->Release();
        svc_ = nullptr;
        loc_ = nullptr;
    }
    IWbemLocator* loc_ = nullptr;
    IWbemServices* svc_ = nullptr;
};

std::string getString(IWbemClassObject* o, const wchar_t* prop)
{
    std::string s;
    VARIANT v;
    VariantInit(&v);
    if (SUCCEEDED(o->Get(prop, 0, &v, nullptr, nullptr)) && v.vt == VT_BSTR && v.bstrVal) s = narrow(v.bstrVal);
    VariantClear(&v);
    return s;
}

bool getDouble(IWbemClassObject* o, const wchar_t* prop, double& out)
{
    VARIANT v;
    VariantInit(&v);
    bool ok = true;
    if (FAILED(o->Get(prop, 0, &v, nullptr, nullptr))) {
        VariantClear(&v);
        return false;
    }
    switch (v.vt) {
    case VT_R4: out = v.fltVal; break;
    case VT_R8: out = v.dblVal; break;
    case VT_I1: out = v.cVal; break;
    case VT_UI1: out = v.bVal; break;
    case VT_I2: out = v.iVal; break;
    case VT_UI2: out = v.uiVal; break;
    case VT_I4: out = v.lVal; break;
    case VT_UI4: out = v.ulVal; break;
    case VT_INT: out = v.intVal; break;
    case VT_UINT: out = v.uintVal; break;
    case VT_I8: out = double(v.llVal); break;
    case VT_UI8: out = double(v.ullVal); break;
    case VT_BSTR:  // WMI restituisce i uint64 come stringa
        ok = v.bstrVal != nullptr;
        if (ok) out = std::wcstod(v.bstrVal, nullptr);
        break;
    default: ok = false;
    }
    VariantClear(&v);
    return ok;
}

// ---------------------------------------------------------------------------
// LibreHardwareMonitor / OpenHardwareMonitor
class HardwareMonitorProvider : public ISensorProvider {
public:
    HardwareMonitorProvider(const wchar_t* ns, const char* tag, const char* label) : ns_(ns), tag_(tag), label_(label) {}

    std::string name() const override { return label_; }

    bool init() override
    {
        if (!com_.init()) return false;
        return wmi_.connect(ns_);
    }

    std::vector<SensorInfo> enumerate() override
    {
        std::map<std::string, std::string> hw;
        wmi_.query(L"SELECT Identifier, Name FROM Hardware", [&](IWbemClassObject* o) {
            hw[getString(o, L"Identifier")] = getString(o, L"Name");
        });
        std::vector<SensorInfo> out;
        wmi_.query(L"SELECT Identifier, Name, Parent FROM Sensor WHERE SensorType='Temperature'",
                   [&](IWbemClassObject* o) {
                       SensorInfo s;
                       s.id = tag_ + ":" + getString(o, L"Identifier");
                       s.name = getString(o, L"Name");
                       std::string parent = getString(o, L"Parent");
                       auto it = hw.find(parent);
                       s.group = it != hw.end() ? it->second : parent;
                       s.source = label_;
                       out.push_back(s);
                   });
        return out;
    }

    void read(std::vector<SensorReading>& out) override
    {
        wmi_.query(L"SELECT Identifier, Value FROM Sensor WHERE SensorType='Temperature'", [&](IWbemClassObject* o) {
            SensorReading r;
            r.id = tag_ + ":" + getString(o, L"Identifier");
            r.valid = getDouble(o, L"Value", r.value);
            out.push_back(r);
        });
    }

private:
    ComScope com_;  // dichiarato prima di wmi_: distrutto dopo
    Wmi wmi_;
    const wchar_t* ns_;
    std::string tag_, label_;
};

// ---------------------------------------------------------------------------
// Zone termiche ACPI
class ThermalZoneProvider : public ISensorProvider {
public:
    std::string name() const override { return useAcpi_ ? "WMI ACPI" : "WMI Thermal Zone"; }

    bool init() override
    {
        if (!com_.init()) return false;
        if (cimv2_.connect(L"ROOT\\CIMV2")) {
            bool any = false;
            cimv2_.query(L"SELECT Name FROM Win32_PerfFormattedData_Counters_ThermalZoneInformation",
                         [&](IWbemClassObject*) { any = true; });
            if (any) return true;
        }
        // alternativa (richiede di avviare il programma come amministratore)
        if (acpi_.connect(L"ROOT\\WMI")) {
            bool any = false;
            acpi_.query(L"SELECT InstanceName FROM MSAcpi_ThermalZoneTemperature", [&](IWbemClassObject*) { any = true; });
            useAcpi_ = any;
            return any;
        }
        return false;
    }

    std::vector<SensorInfo> enumerate() override
    {
        std::vector<SensorInfo> out;
        std::vector<SensorReading> tmp;
        readInternal(tmp, &out);
        return out;
    }

    void read(std::vector<SensorReading>& out) override { readInternal(out, nullptr); }

private:
    static std::string shortZone(const std::string& n)
    {
        // "\_TZ.THM0" -> "THM0", "ACPI\ThermalZone\TZ00_0" -> "TZ00_0"
        size_t p = n.find_last_of(".\\");
        return p == std::string::npos ? n : n.substr(p + 1);
    }

    void readInternal(std::vector<SensorReading>& out, std::vector<SensorInfo>* infos)
    {
        if (!useAcpi_) {
            cimv2_.query(L"SELECT Name, HighPrecisionTemperature, Temperature FROM "
                         L"Win32_PerfFormattedData_Counters_ThermalZoneInformation",
                         [&](IWbemClassObject* o) {
                             std::string n = getString(o, L"Name");
                             double hp = 0, k = 0;
                             SensorReading r;
                             r.id = "tz:" + n;
                             if (getDouble(o, L"HighPrecisionTemperature", hp) && hp > 0) {
                                 r.value = hp / 10.0 - 273.15;  // decimi di Kelvin
                                 r.valid = true;
                             } else if (getDouble(o, L"Temperature", k) && k > 0) {
                                 r.value = k - 273.15;
                                 r.valid = true;
                             }
                             out.push_back(r);
                             if (infos) infos->push_back({r.id, shortZone(n), "Zona termica ACPI", "WMI"});
                         });
        } else {
            acpi_.query(L"SELECT InstanceName, CurrentTemperature FROM MSAcpi_ThermalZoneTemperature",
                        [&](IWbemClassObject* o) {
                            std::string n = getString(o, L"InstanceName");
                            double t = 0;
                            SensorReading r;
                            r.id = "acpi:" + n;
                            r.valid = getDouble(o, L"CurrentTemperature", t) && t > 0;
                            r.value = t / 10.0 - 273.15;
                            out.push_back(r);
                            if (infos) infos->push_back({r.id, shortZone(n), "Zona termica ACPI", "WMI"});
                        });
        }
    }

    ComScope com_;
    Wmi cimv2_, acpi_;
    bool useAcpi_ = false;
};

}  // namespace

void addPlatformProviders(ProviderList& out)
{
    out.push_back(std::make_unique<HardwareMonitorProvider>(L"ROOT\\LibreHardwareMonitor", "lhm", "LibreHardwareMonitor"));
    out.push_back(std::make_unique<HardwareMonitorProvider>(L"ROOT\\OpenHardwareMonitor", "ohm", "OpenHardwareMonitor"));
    out.push_back(std::make_unique<ThermalZoneProvider>());
}

}  // namespace tmon

#endif  // _WIN32

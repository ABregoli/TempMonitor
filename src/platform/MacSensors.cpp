// macOS: lettura dei sensori di temperatura dall'SMC (AppleSMC via IOKit).
// Intel: chiavi tipo 'sp78'; Apple Silicon: chiavi tipo 'flt '. I sensori vengono scoperti
// enumerando tutte le chiavi che iniziano per 'T' con un valore plausibile.
#if defined(__APPLE__)

#include "core/SensorProvider.h"

#include <IOKit/IOKitLib.h>
#include <mach/mach.h>

#include <cstring>
#include <map>

namespace tmon {

namespace {

enum { KERNEL_INDEX_SMC = 2, SMC_CMD_READ_BYTES = 5, SMC_CMD_READ_INDEX = 8, SMC_CMD_READ_KEYINFO = 9 };

typedef struct {
    char major, minor, build, reserved[1];
    UInt16 release;
} SMCKeyData_vers_t;

typedef struct {
    UInt16 version, length;
    UInt32 cpuPLimit, gpuPLimit, memPLimit;
} SMCKeyData_pLimitData_t;

typedef struct {
    UInt32 dataSize;
    UInt32 dataType;
    char dataAttributes;
} SMCKeyData_keyInfo_t;

typedef struct {
    UInt32 key;
    SMCKeyData_vers_t vers;
    SMCKeyData_pLimitData_t pLimitData;
    SMCKeyData_keyInfo_t keyInfo;
    char result, status, data8;
    UInt32 data32;
    unsigned char bytes[32];
} SMCKeyData_t;

constexpr UInt32 fourcc(const char* s)
{
    return (UInt32(UInt8(s[0])) << 24) | (UInt32(UInt8(s[1])) << 16) | (UInt32(UInt8(s[2])) << 8) | UInt32(UInt8(s[3]));
}

std::string keyToString(UInt32 k)
{
    char s[5] = {char(k >> 24), char(k >> 16), char(k >> 8), char(k), 0};
    return s;
}

struct KeyDesc {
    const char* prefix;
    const char* group;
};

// classificazione per prefisso della chiave SMC
const KeyDesc kGroups[] = {
    {"Tp", "CPU P-core"}, {"Te", "CPU E-core"}, {"TC", "CPU"},     {"Tc", "CPU"},       {"TG", "GPU"},
    {"Tg", "GPU"},        {"TB", "Batteria"},   {"TH", "Disco"},   {"TM", "Memoria"},   {"Tm", "Scheda madre"},
    {"TA", "Ambiente"},   {"Ts", "Superficie"}, {"TW", "Wi-Fi"},   {"TN", "Chipset"},   {"TP", "Alimentazione"},
    {"TV", "Regolatori"}, {"TI", "Thunderbolt"}, {"Th", "Dissipatore"},
};

const std::map<std::string, std::string> kNames = {
    {"TC0P", "CPU prossimità"}, {"TC0D", "CPU die"},        {"TC0E", "CPU"},          {"TC0F", "CPU"},
    {"TCXC", "CPU PECI"},       {"TG0P", "GPU prossimità"}, {"TG0D", "GPU die"},      {"TB0T", "Batteria"},
    {"TA0P", "Ambiente"},       {"TM0P", "Memoria"},        {"Ts0P", "Poggiapolsi"},  {"TH0P", "Disco"},
    {"TW0P", "Wi-Fi"},          {"Th0H", "Dissipatore"},    {"Tm0P", "Scheda madre"},
};

class SmcProvider : public ISensorProvider {
public:
    ~SmcProvider() override
    {
        if (conn_) IOServiceClose(conn_);
    }

    std::string name() const override { return "SMC"; }

    bool init() override
    {
        io_service_t dev = IOServiceGetMatchingService(MACH_PORT_NULL, IOServiceMatching("AppleSMC"));
        if (!dev) return false;
        kern_return_t kr = IOServiceOpen(dev, mach_task_self(), 0, &conn_);
        IOObjectRelease(dev);
        return kr == KERN_SUCCESS;
    }

    std::vector<SensorInfo> enumerate() override
    {
        keys_.clear();
        std::vector<SensorInfo> out;
        unsigned char b[32];
        UInt32 type = 0, size = 0;
        if (!readKey(fourcc("#KEY"), b, type, size) || size < 4) return out;
        UInt32 count = (UInt32(b[0]) << 24) | (UInt32(b[1]) << 16) | (UInt32(b[2]) << 8) | UInt32(b[3]);

        for (UInt32 i = 0; i < count; ++i) {
            SMCKeyData_t in{}, outd{};
            in.data8 = SMC_CMD_READ_INDEX;
            in.data32 = i;
            if (!call(in, outd)) continue;
            UInt32 key = outd.key;
            if ((key >> 24) != 'T') continue;
            double v;
            if (!readTemp(key, v) || v < 5.0 || v > 130.0) continue;  // filtra chiavi non valide
            std::string ks = keyToString(key);
            SensorInfo s;
            s.id = "smc:" + ks;
            auto it = kNames.find(ks);
            s.name = it != kNames.end() ? it->second + " (" + ks + ")" : "SMC " + ks;
            s.group = "Altro";
            for (const auto& g : kGroups)
                if (ks.compare(0, 2, g.prefix) == 0) {
                    s.group = g.group;
                    break;
                }
            s.source = "SMC";
            keys_.push_back(key);
            out.push_back(s);
        }
        return out;
    }

    void read(std::vector<SensorReading>& out) override
    {
        for (UInt32 k : keys_) {
            SensorReading r;
            r.id = "smc:" + keyToString(k);
            r.valid = readTemp(k, r.value);
            out.push_back(r);
        }
    }

private:
    bool call(SMCKeyData_t& in, SMCKeyData_t& out)
    {
        size_t outSize = sizeof(SMCKeyData_t);
        return IOConnectCallStructMethod(conn_, KERNEL_INDEX_SMC, &in, sizeof(SMCKeyData_t), &out, &outSize) ==
                   KERN_SUCCESS &&
               out.result == 0;
    }

    bool readKey(UInt32 key, unsigned char* bytes, UInt32& type, UInt32& size)
    {
        SMCKeyData_t in{}, out{};
        in.key = key;
        in.data8 = SMC_CMD_READ_KEYINFO;
        if (!call(in, out)) return false;
        type = out.keyInfo.dataType;
        size = out.keyInfo.dataSize;
        if (size > 32) return false;
        SMCKeyData_t in2{}, out2{};
        in2.key = key;
        in2.keyInfo.dataSize = size;
        in2.data8 = SMC_CMD_READ_BYTES;
        if (!call(in2, out2)) return false;
        std::memcpy(bytes, out2.bytes, size);
        return true;
    }

    bool readTemp(UInt32 key, double& v)
    {
        unsigned char b[32];
        UInt32 type = 0, size = 0;
        if (!readKey(key, b, type, size)) return false;
        if (type == fourcc("sp78") && size == 2) {
            v = double(int16_t((b[0] << 8) | b[1])) / 256.0;
            return true;
        }
        if (type == fourcc("flt ") && size == 4) {
            float f;
            std::memcpy(&f, b, 4);  // little-endian su Apple Silicon
            v = f;
            return true;
        }
        return false;
    }

    io_connect_t conn_ = 0;
    std::vector<UInt32> keys_;
};

}  // namespace

void addPlatformProviders(ProviderList& out) { out.push_back(std::make_unique<SmcProvider>()); }

}  // namespace tmon

#endif  // __APPLE__

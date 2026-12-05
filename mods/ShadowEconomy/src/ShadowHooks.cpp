#include "ShadowHooks.hpp"
#include "embedded_offsets.hpp"
#include "wrsr/offsets.hpp"
#include "wrsr/pe_utils.hpp"
#include "wrsr/hook_profiler.hpp"

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <shlobj.h>
#include <sstream>
#include <windows.h>

namespace ShadowEconomy
{

namespace
{

constexpr const char* kModId = "shadoweconomy";
constexpr size_t kBuildingBatchSize = 512;
constexpr size_t kCitizenBatchSize = 1000;
constexpr size_t kVehicleBatchSize = 512;
constexpr size_t kMaxCommitsPerTick = 64;

struct ShadowStructOffsets
{
    // Citizen (Person)
    uint32_t citHome = 0x20;
    uint32_t citCurBld = 0x58;
    uint32_t citSpeed = 0xA4;
    uint32_t citEdu = 0xA8;
    uint32_t citAge = 0xD4;
    uint32_t citHappiness = 0xD8;
    uint32_t citFood = 0xDC;
    uint32_t citHealth = 0xE0;
    uint32_t citLoyalty = 0xE4;
    uint32_t citAlcohol = 0xE8;
    uint32_t citCulture = 0xF8;
    uint32_t citSport = 0xFC;
    uint32_t citCrime = 0x10C;
    uint32_t citPrison = 0x660;
    uint32_t citPersonalCar = 0x688;
    uint32_t citType = 0x71C;
    uint32_t citUnborn = 0x748;

    // Building & Storage
    uint32_t bldDesc = 0x318;
    uint32_t descType = 0x368;
    uint32_t bldPosX = 0x3A0;
    uint32_t bldPosZ = 0x3A8;
    uint32_t bldStorageBegin = 0x970;
    uint32_t bldStorageEnd = 0x978;
    uint32_t bldStorageStride = 0xE0;
    uint32_t bldParkingCap = 0xA30;
    uint32_t bldWorkersVec = 0xBC0;
    uint32_t bldParkingList1 = 0xC70;
    uint32_t bldParkingList2 = 0xC88;

    // Vehicle & VehicleType
    uint32_t vehOwner = 0x4E8;
    uint32_t vehCurBld = 0x4F0;
    uint32_t vehStopsBegin = 0x638;
    uint32_t vehStopsEnd = 0x640;
    uint32_t vehOrdersBegin = 0x680;
    uint32_t vehOrdersEnd = 0x688;
    uint32_t vehStopIdx = 0x698;
    uint32_t vehType = 0x1748;
    uint32_t vehWear = 0x1B98;
    uint32_t vehTypeCategory = 0x294;
    uint32_t vehTypeWeight = 0x86CC;
    uint32_t vehTypeCostUsd = 0x860C;
    uint32_t vehTypeMaxLife = 0x9F4C;

    // CrimeCase
    uint32_t crimeSeverity = 0x04;
    uint32_t crimeSceneBld = 0x08;
    uint32_t crimePoliceBld = 0x10;
    uint32_t crimeSuspect = 0x18;
    uint32_t crimeProgress = 0x64;

    // Research & World
    uint32_t researchStride = 0x138;
    uint32_t researchProgress = 0x120;
    uint32_t worldCrimeEnabled = 0x608;
    uint32_t worldNotifVec = 0xD290;
};

ShadowStructOffsets g_off{};

void LoadShadowOffsets(const std::wstring& pluginDir, const GrmlHostApi* host)
{
    auto doc = wrsr::offsets::OffsetDocument::parse(wrsr::generated::kEmbeddedOffsetsIni);
    if (!doc)
    {
        return;
    }

    bool mergedLocal = false;
    std::wstring localIniPath;
    if (!pluginDir.empty())
    {
        const std::filesystem::path p1 = std::filesystem::path(pluginDir) / L"offsets.ini";
        const std::filesystem::path p2 = std::filesystem::path(pluginDir) / L"config" / L"offsets.ini";
        const std::filesystem::path chosen = std::filesystem::exists(p1) ? p1 : (std::filesystem::exists(p2) ? p2 : std::filesystem::path());
        if (!chosen.empty())
        {
            std::ifstream ifs(chosen, std::ios::binary);
            if (ifs.is_open())
            {
                std::ostringstream ss;
                ss << ifs.rdbuf();
                if (doc->merge(ss.str()))
                {
                    mergedLocal = true;
                    localIniPath = chosen.wstring();
                }
            }
        }
    }

    uint8_t* exeBase = reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));
    const auto fp = wrsr::pe::getExecutableFingerprint(exeBase);
    const auto prof = doc->resolveProfile(fp);
    if (!prof)
    {
        return;
    }

    auto readU32 = [&](const char* key, uint32_t& dst)
    {
        prof->getU32(key, dst);
    };

    readU32("cit_home_off", g_off.citHome);
    readU32("cit_cur_bld_off", g_off.citCurBld);
    readU32("cit_speed_off", g_off.citSpeed);
    readU32("cit_edu_off", g_off.citEdu);
    readU32("cit_age_off", g_off.citAge);
    readU32("cit_happiness_off", g_off.citHappiness);
    readU32("cit_food_off", g_off.citFood);
    readU32("cit_health_off", g_off.citHealth);
    readU32("cit_loyalty_off", g_off.citLoyalty);
    readU32("cit_alcohol_off", g_off.citAlcohol);
    readU32("cit_culture_off", g_off.citCulture);
    readU32("cit_sport_off", g_off.citSport);
    readU32("cit_crime_off", g_off.citCrime);
    readU32("cit_prison_off", g_off.citPrison);
    readU32("cit_personal_car_off", g_off.citPersonalCar);
    readU32("cit_type_off", g_off.citType);
    readU32("cit_unborn_off", g_off.citUnborn);

    readU32("bld_desc_off", g_off.bldDesc);
    readU32("desc_type_off", g_off.descType);
    readU32("bld_pos_x_off", g_off.bldPosX);
    readU32("bld_pos_z_off", g_off.bldPosZ);
    readU32("bld_storage_begin_off", g_off.bldStorageBegin);
    readU32("bld_storage_end_off", g_off.bldStorageEnd);
    readU32("bld_storage_stride", g_off.bldStorageStride);
    readU32("bld_parking_cap_off", g_off.bldParkingCap);
    readU32("bld_workers_vec_off", g_off.bldWorkersVec);
    readU32("bld_parking_list1_off", g_off.bldParkingList1);
    readU32("bld_parking_list2_off", g_off.bldParkingList2);

    readU32("veh_owner_off", g_off.vehOwner);
    readU32("veh_cur_bld_off", g_off.vehCurBld);
    readU32("veh_stops_begin_off", g_off.vehStopsBegin);
    readU32("veh_stops_end_off", g_off.vehStopsEnd);
    readU32("veh_orders_begin_off", g_off.vehOrdersBegin);
    readU32("veh_orders_end_off", g_off.vehOrdersEnd);
    readU32("veh_stop_idx_off", g_off.vehStopIdx);
    readU32("veh_type_off", g_off.vehType);
    readU32("veh_wear_off", g_off.vehWear);
    readU32("veh_type_category_off", g_off.vehTypeCategory);
    readU32("veh_type_weight_off", g_off.vehTypeWeight);
    readU32("veh_type_cost_usd_off", g_off.vehTypeCostUsd);
    readU32("veh_type_max_life_off", g_off.vehTypeMaxLife);

    readU32("crime_severity_off", g_off.crimeSeverity);
    readU32("crime_scene_bld_off", g_off.crimeSceneBld);
    readU32("crime_police_bld_off", g_off.crimePoliceBld);
    readU32("crime_suspect_off", g_off.crimeSuspect);
    readU32("crime_progress_off", g_off.crimeProgress);

    readU32("research_stride", g_off.researchStride);
    readU32("research_progress_off", g_off.researchProgress);
    readU32("world_crime_enabled_off", g_off.worldCrimeEnabled);
    readU32("world_notif_vec_off", g_off.worldNotifVec);

    if (host && host->Log)
    {
        host->Log(
            1,
            kModId,
            "Loaded struct offsets profile '%s'%s",
            prof->name().c_str(),
            mergedLocal ? " (+ local offsets.ini override)" : "");
    }
}

constexpr const char* kShadowResearchFragment =
    "\r\n\r\n"
    "$RESEARCH shadow_ministry_doctrine\r\n"
    "---------------------------------------\r\n"
    "$AVAILABLE\r\n"
    "$TYPE_SOVIET\r\n"
    "$COST 150\r\n"
    "$UNLOCK_RESEARCH shadow_directive_tolerance\r\n"
    "$UNLOCK_RESEARCH shadow_directive_policing\r\n"
    "$UNLOCK_RESEARCH shadow_directive_taskforce\r\n"
    "$NAME 9300100\r\n"
    "$DESC 9300101\r\n"
    "$RESEARCH_ADD\r\n\r\n"
    "$RESEARCH shadow_directive_tolerance\r\n"
    "+shadow_ministry_doctrine\r\n"
    "---------------------------------------\r\n"
    "$TYPE_SOVIET\r\n"
    "$COST 250\r\n"
    "$NAME 9300102\r\n"
    "$DESC 9300103\r\n"
    "$RESEARCH_ADD\r\n\r\n"
    "$RESEARCH shadow_directive_policing\r\n"
    "+shadow_ministry_doctrine\r\n"
    "---------------------------------------\r\n"
    "$TYPE_SOVIET\r\n"
    "$COST 250\r\n"
    "$NAME 9300104\r\n"
    "$DESC 9300105\r\n"
    "$RESEARCH_ADD\r\n\r\n"
    "$RESEARCH shadow_directive_taskforce\r\n"
    "+shadow_ministry_doctrine\r\n"
    "---------------------------------------\r\n"
    "$TYPE_SOVIET\r\n"
    "$COST 500\r\n"
    "$NAME 9300106\r\n"
    "$DESC 9300107\r\n"
    "$RESEARCH_ADD\r\n";

double NowMs()
{
    static const double invFreqMs = []()
    {
        LARGE_INTEGER freq{};
        QueryPerformanceFrequency(&freq);
        return (freq.QuadPart > 0) ? (1000.0 / static_cast<double>(freq.QuadPart)) : 0.0;
    }();
    LARGE_INTEGER cnt{};
    QueryPerformanceCounter(&cnt);
    return static_cast<double>(cnt.QuadPart) * invFreqMs;
}

template <typename T>
bool SafeRead(uintptr_t addr, T& out)
{
    __try
    {
        out = *reinterpret_cast<const T*>(addr);
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

template <typename T>
bool SafeWrite(uintptr_t addr, const T& val)
{
    __try
    {
        *reinterpret_cast<T*>(addr) = val;
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

struct PtrVec
{
    uintptr_t begin = 0;
    uintptr_t end = 0;
};

bool EndsWithPathInsensitive(const char* str, const char* suffix)
{
    if (!str || !suffix)
    {
        return false;
    }
    const size_t slen = std::strlen(str);
    const size_t xlen = std::strlen(suffix);
    if (slen < xlen)
    {
        return false;
    }
    for (size_t i = 0; i < xlen; ++i)
    {
        char a = str[slen - xlen + i];
        char b = suffix[i];
        if (a == '\\') a = '/';
        if (b == '\\') b = '/';
        if (a >= 'A' && a <= 'Z') a = static_cast<char>(a - 'A' + 'a');
        if (b >= 'A' && b <= 'Z') b = static_cast<char>(b - 'A' + 'a');
        if (a != b)
        {
            return false;
        }
    }
    return true;
}

bool EndsWithInsensitiveW(const wchar_t* str, const wchar_t* suffix)
{
    if (!str || !suffix)
    {
        return false;
    }
    const size_t slen = std::wcslen(str);
    const size_t xlen = std::wcslen(suffix);
    if (slen < xlen)
    {
        return false;
    }
    return _wcsicmp(str + (slen - xlen), suffix) == 0;
}

std::string WideToUtf8Local(const std::wstring& w)
{
    if (w.empty())
    {
        return {};
    }
    int len = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    if (len <= 0)
    {
        return {};
    }
    std::string out(static_cast<size_t>(len), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), out.data(), len, nullptr, nullptr);
    return out;
}

float ReadBuildingStoredTonnes(uintptr_t bldPtr, int32_t typeId)
{
    if (typeId != BuildingTypeId::Shop && typeId != BuildingTypeId::Storage && typeId != BuildingTypeId::Factory)
    {
        return 0.0f;
    }

    __try
    {
        const uintptr_t contBegin = *reinterpret_cast<const uintptr_t*>(bldPtr + g_off.bldStorageBegin);
        const uintptr_t contEnd = *reinterpret_cast<const uintptr_t*>(bldPtr + g_off.bldStorageEnd);
        if (contBegin == 0 || contEnd <= contBegin)
        {
            return 0.0f;
        }
        const size_t bytes = contEnd - contBegin;
        if ((bytes % g_off.bldStorageStride) != 0)
        {
            return 0.0f;
        }
        const size_t contCount = bytes / g_off.bldStorageStride;
        if (contCount > 64)
        {
            return 0.0f;
        }

        float total = 0.0f;
        for (size_t c = 0; c < contCount; ++c)
        {
            const uintptr_t cont = contBegin + c * g_off.bldStorageStride;
            const uintptr_t slotBegin = *reinterpret_cast<const uintptr_t*>(cont + 0x00);
            const uintptr_t slotEnd = *reinterpret_cast<const uintptr_t*>(cont + 0x08);
            if (slotBegin == 0 || slotEnd <= slotBegin)
            {
                continue;
            }
            const size_t slotCount = (slotEnd - slotBegin) / 16u;
            if (slotCount > 128)
            {
                continue;
            }
            for (size_t s = 0; s < slotCount; ++s)
            {
                const float amt = *reinterpret_cast<const float*>(slotBegin + s * 16u + 8u);
                if (amt > 0.0f && amt < 50000.0f)
                {
                    total += amt;
                }
            }
        }
        return total;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 0.0f;
    }
}

void DeductBuildingStoredTonnes(uintptr_t bldPtr, float tonnes)
{
    if (!bldPtr || tonnes <= 0.0f)
    {
        return;
    }
    __try
    {
        const uintptr_t contBegin = *reinterpret_cast<const uintptr_t*>(bldPtr + g_off.bldStorageBegin);
        const uintptr_t contEnd = *reinterpret_cast<const uintptr_t*>(bldPtr + g_off.bldStorageEnd);
        if (contBegin == 0 || contEnd <= contBegin)
        {
            return;
        }
        const size_t bytes = contEnd - contBegin;
        if ((bytes % g_off.bldStorageStride) != 0)
        {
            return;
        }
        const size_t contCount = bytes / g_off.bldStorageStride;
        if (contCount > 64)
        {
            return;
        }

        float rem = tonnes;
        for (size_t c = 0; c < contCount && rem > 0.0001f; ++c)
        {
            const uintptr_t cont = contBegin + c * g_off.bldStorageStride;
            const uintptr_t slotBegin = *reinterpret_cast<const uintptr_t*>(cont + 0x00);
            const uintptr_t slotEnd = *reinterpret_cast<const uintptr_t*>(cont + 0x08);
            if (slotBegin == 0 || slotEnd <= slotBegin)
            {
                continue;
            }
            const size_t slotCount = (slotEnd - slotBegin) / 16u;
            if (slotCount > 128)
            {
                continue;
            }
            for (size_t s = 0; s < slotCount && rem > 0.0001f; ++s)
            {
                float* amtPtr = reinterpret_cast<float*>(slotBegin + s * 16u + 8u);
                const float cur = *amtPtr;
                if (cur > 0.0f && cur < 50000.0f)
                {
                    const float take = (std::min)(cur, rem);
                    *amtPtr = cur - take;
                    rem -= take;
                }
            }
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

bool ReadParkingHasFreeSlot(uintptr_t bldPtr)
{
    __try
    {
        const uintptr_t td = *reinterpret_cast<const uintptr_t*>(bldPtr + g_off.bldDesc);
        if (!td)
        {
            return false;
        }
        const int32_t cap = *reinterpret_cast<const int32_t*>(td + g_off.bldParkingCap);
        if (cap <= 0 || cap > 500)
        {
            return false;
        }
        const uintptr_t b1 = *reinterpret_cast<const uintptr_t*>(bldPtr + g_off.bldParkingList1);
        const uintptr_t e1 = *reinterpret_cast<const uintptr_t*>(bldPtr + g_off.bldParkingList1 + 8);
        const uintptr_t b2 = *reinterpret_cast<const uintptr_t*>(bldPtr + g_off.bldParkingList2);
        const uintptr_t e2 = *reinterpret_cast<const uintptr_t*>(bldPtr + g_off.bldParkingList2 + 8);
        const int64_t used1 = (b1 && e1 >= b1) ? static_cast<int64_t>((e1 - b1) / 8u) : 0;
        const int64_t used2 = (b2 && e2 >= b2) ? static_cast<int64_t>((e2 - b2) / 8u) : 0;
        return (used1 + used2) < cap;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

bool CaptureBuildingBase(uintptr_t bldPtr, int32_t& outTypeId, float& outX, float& outZ)
{
    __try
    {
        const uintptr_t typeDesc = *reinterpret_cast<const uintptr_t*>(bldPtr + g_off.bldDesc);
        if (!typeDesc)
        {
            return false;
        }
        outTypeId = *reinterpret_cast<const int32_t*>(typeDesc + g_off.descType);
        outX = *reinterpret_cast<const float*>(bldPtr + g_off.bldPosX);
        outZ = *reinterpret_cast<const float*>(bldPtr + g_off.bldPosZ);
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

bool CaptureCitizen(uintptr_t citPtr, CitizenView& cv)
{
    __try
    {
        const int32_t pType = *reinterpret_cast<const int32_t*>(citPtr + g_off.citType);
        const uint8_t unborn = *reinterpret_cast<const uint8_t*>(citPtr + g_off.citUnborn);
        if (pType != 0 || unborn != 0)
        {
            return false;
        }
        cv.age = *reinterpret_cast<const float*>(citPtr + g_off.citAge);
        cv.speedBits = *reinterpret_cast<const uint32_t*>(citPtr + g_off.citSpeed);
        // Use immutable birth speedBits as identity salt
        cv.nameIds[0] = static_cast<int32_t>(cv.speedBits);
        cv.nameIds[1] = 0;
        cv.nameIds[2] = 0;
        cv.loyalty = *reinterpret_cast<const float*>(citPtr + g_off.citLoyalty);
        cv.education = *reinterpret_cast<const float*>(citPtr + g_off.citEdu);
        cv.happiness = *reinterpret_cast<const float*>(citPtr + g_off.citHappiness);
        cv.food = *reinterpret_cast<const float*>(citPtr + g_off.citFood);
        cv.health = *reinterpret_cast<const float*>(citPtr + g_off.citHealth);
        cv.criminality = *reinterpret_cast<const float*>(citPtr + g_off.citCrime);
        cv.isAdult = (cv.age >= 18.0f);
        const uintptr_t home = *reinterpret_cast<const uintptr_t*>(citPtr + g_off.citHome);
        cv.homeBuilding = reinterpret_cast<void*>(home);
        cv.hasHome = (home != 0);
        const uintptr_t curBld = *reinterpret_cast<const uintptr_t*>(citPtr + g_off.citCurBld);
        cv.currentBuilding = reinterpret_cast<void*>(curBld);
        cv.hasJob = (curBld != 0 && curBld != home);
        cv.hasPersonalCar = (*reinterpret_cast<const uintptr_t*>(citPtr + g_off.citPersonalCar) != 0);
        cv.inPrison = (*reinterpret_cast<const uintptr_t*>(citPtr + g_off.citPrison) != 0);
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

double ResolveVehicleMaxLife(uintptr_t vtPtr)
{
    if (!vtPtr)
    {
        return 0.0;
    }
    const float maxLife = *reinterpret_cast<const float*>(vtPtr + g_off.vehTypeMaxLife);
    if (maxLife > 0.0f)
    {
        return static_cast<double>(maxLife);
    }
    // Fallback table matching SOVIET64.exe (0x140411080) when vehType + 0x9F4C <= 0.0f
    const int32_t kind = *reinterpret_cast<const int32_t*>(vtPtr + 0x2B8);
    switch (kind)
    {
    case 3:
        return 0.0;
    case 4:
    case 5:
        return 18262.5;
    case 6:
        return 9131.25;
    case 8:
        return 21915.0;
    case 10:
        return 5478.75;
    case 1:
    default:
        return 7305.0;
    }
}

bool CaptureVehicle(uintptr_t vehPtr, VehicleView& vv)
{
    __try
    {
        vv.isPersonalCar = (*reinterpret_cast<const uintptr_t*>(vehPtr + g_off.vehOwner) != 0);
        const uintptr_t curBld = *reinterpret_cast<const uintptr_t*>(vehPtr + g_off.vehCurBld);
        vv.parkedBuilding = reinterpret_cast<void*>(curBld);
        if (curBld)
        {
            const uintptr_t td = *reinterpret_cast<const uintptr_t*>(curBld + g_off.bldDesc);
            if (td)
            {
                vv.parkedBuildingTypeId = *reinterpret_cast<const int32_t*>(td + g_off.descType);
            }
        }
        const int32_t stopIdx = *reinterpret_cast<const int32_t*>(vehPtr + g_off.vehStopIdx);
        const uintptr_t stopsB = *reinterpret_cast<const uintptr_t*>(vehPtr + g_off.vehStopsBegin);
        const uintptr_t stopsE = *reinterpret_cast<const uintptr_t*>(vehPtr + g_off.vehStopsEnd);
        const uintptr_t ordB = *reinterpret_cast<const uintptr_t*>(vehPtr + g_off.vehOrdersBegin);
        const uintptr_t ordE = *reinterpret_cast<const uintptr_t*>(vehPtr + g_off.vehOrdersEnd);
        vv.isIdle = (stopIdx == -1);
        vv.hasAssignedLine = (stopsE > stopsB) || (ordE > ordB);

        const uintptr_t vtPtr = *reinterpret_cast<const uintptr_t*>(vehPtr + g_off.vehType);
        if (vtPtr)
        {
            const int32_t vehCat = *reinterpret_cast<const int32_t*>(vtPtr + g_off.vehTypeCategory);
            vv.canBePersonalCar =
                vv.isPersonalCar ||
                (vehCat != 3 && vehCat != 4 && vehCat != 5 &&
                 (vv.parkedBuildingTypeId == BuildingTypeId::Parking ||
                  vv.parkedBuildingTypeId == BuildingTypeId::CarDealer ||
                  vv.parkedBuildingTypeId == BuildingTypeId::CustomHouse));
            vv.costUsd = *reinterpret_cast<const int32_t*>(vtPtr + g_off.vehTypeCostUsd);
            const float rawWeight = *reinterpret_cast<const float*>(vtPtr + g_off.vehTypeWeight);
            if (rawWeight >= 0.2f && rawWeight <= 500.0f)
            {
                vv.weightTonnes = rawWeight;
            }
            else if (vv.costUsd > 0)
            {
                vv.weightTonnes = std::clamp(static_cast<float>(vv.costUsd) / 1200.0f, 1.0f, 40.0f);
            }
            const double maxLife = ResolveVehicleMaxLife(vtPtr);
            const double remainingLife = *reinterpret_cast<const double*>(vehPtr + g_off.vehWear);
            if (maxLife > 0.001 && std::isfinite(remainingLife))
            {
                vv.wearRatio = std::clamp(static_cast<float>(1.0 - (remainingLife / maxLife)), 0.0f, 1.0f);
            }
        }
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

bool CaptureCrime(uintptr_t crPtr, CrimeCaseView& cv)
{
    __try
    {
        cv.severity = *reinterpret_cast<const int32_t*>(crPtr + g_off.crimeSeverity);
        cv.investigationProgress = *reinterpret_cast<const float*>(crPtr + g_off.crimeProgress);
        cv.suspectCitizen = reinterpret_cast<void*>(*reinterpret_cast<const uintptr_t*>(crPtr + g_off.crimeSuspect));
        cv.policeOrCourtBuilding = reinterpret_cast<void*>(*reinterpret_cast<const uintptr_t*>(crPtr + g_off.crimePoliceBld));
        cv.sceneBuilding = reinterpret_cast<void*>(*reinterpret_cast<const uintptr_t*>(crPtr + g_off.crimeSceneBld));
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

bool SafeReadResearchName(uintptr_t rec, char* outBuf, size_t cap)
{
    __try
    {
        std::memcpy(outBuf, reinterpret_cast<const void*>(rec), cap - 1);
        outBuf[cap - 1] = '\0';
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

bool CaptureVehicleTypeEntry(uintptr_t vt, int32_t indexId, VehicleTypeView& vtv)
{
    __try
    {
        const int32_t costUsd = *reinterpret_cast<const int32_t*>(vt + g_off.vehTypeCostUsd);
        const int32_t costRub = *reinterpret_cast<const int32_t*>(vt + g_off.vehTypeCostUsd + 4);
        bool isPersonal = false;
        const uintptr_t skBegin = *reinterpret_cast<const uintptr_t*>(vt + 0x8630);
        const uintptr_t skEnd = *reinterpret_cast<const uintptr_t*>(vt + 0x8638);
        if (skBegin && skEnd > skBegin && (skEnd - skBegin) <= 64 * 16)
        {
            const size_t skCount = (skEnd - skBegin) / 16;
            for (size_t s = 0; s < skCount; ++s)
            {
                if (*reinterpret_cast<const int32_t*>(skBegin + s * 16) == 0x21)
                {
                    isPersonal = true;
                    break;
                }
            }
        }
        if (isPersonal && costUsd >= 500)
        {
            char pathBuf[256] = {};
            std::memcpy(pathBuf, reinterpret_cast<const char*>(vt + 0x200), 255);
            pathBuf[255] = '\0';
            for (char& ch : pathBuf)
            {
                if (ch == '\0')
                {
                    break;
                }
                if (ch >= 'A' && ch <= 'Z')
                {
                    ch = static_cast<char>(ch - 'A' + 'a');
                }
                if (ch == '\\')
                {
                    ch = '/';
                }
            }
            if (std::strstr(pathBuf, "workshop") != nullptr || std::strstr(pathBuf, "784150") != nullptr)
            {
                return false;
            }
            vtv.typeId = indexId;
            vtv.costUsd = costUsd;
            vtv.isRoadPersonalCar = true;
            vtv.isWesternOrigin = (costRub == 0);
            return true;
        }
        return false;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

float ReadScrapMetalUsdPrice(uintptr_t addrResourceVector, uintptr_t resStride)
{
    if (!addrResourceVector || resStride < 0x80)
    {
        return 80.0f;
    }
    __try
    {
        const uintptr_t begin = *reinterpret_cast<const uintptr_t*>(addrResourceVector + 0x00);
        const uintptr_t end = *reinterpret_cast<const uintptr_t*>(addrResourceVector + 0x08);
        if (!begin || end <= begin)
        {
            return 80.0f;
        }
        const size_t count = (end - begin) / resStride;
        if (count == 0 || count > 512)
        {
            return 80.0f;
        }
        float steelFallback = 80.0f;
        for (size_t i = 0; i < count; ++i)
        {
            const uintptr_t rec = begin + i * resStride;
            const char* name = reinterpret_cast<const char*>(rec);
            char buf[32] = {};
            std::memcpy(buf, name, 31);
            buf[31] = '\0';
            if (_stricmp(buf, "waste_steel") == 0 || _stricmp(buf, "scrap") == 0)
            {
                const float sellUsd = *reinterpret_cast<const float*>(rec + 0x60);
                if (sellUsd > 1.0f && sellUsd < 50000.0f)
                {
                    return sellUsd;
                }
            }
            if (_stricmp(buf, "steel") == 0)
            {
                const float sellUsd = *reinterpret_cast<const float*>(rec + 0x60);
                if (sellUsd > 1.0f && sellUsd < 50000.0f)
                {
                    steelFallback = sellUsd * 0.5f;
                }
            }
        }
        return steelFallback;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return 80.0f;
    }
}

void WrapAlertBody(const wchar_t* body, wchar_t outLines[4][64])
{
    std::wstring text = body ? std::wstring(body) : L"";
    size_t lineIdx = 0;
    size_t pos = 0;
    while (pos < text.size() && lineIdx < 4)
    {
        const size_t nl = text.find(L'\n', pos);
        std::wstring seg = (nl == std::wstring::npos) ? text.substr(pos) : text.substr(pos, nl - pos);
        pos = (nl == std::wstring::npos) ? text.size() : (nl + 1);

        while (!seg.empty() && lineIdx < 4)
        {
            if (seg.size() <= 38)
            {
                wcsncpy_s(outLines[lineIdx++], 64, seg.c_str(), _TRUNCATE);
                break;
            }
            size_t split = seg.rfind(L' ', 38);
            if (split == std::wstring::npos || split == 0)
            {
                split = 38;
            }
            const std::wstring chunk = seg.substr(0, split);
            wcsncpy_s(outLines[lineIdx++], 64, chunk.c_str(), _TRUNCATE);
            size_t nextStart = split;
            while (nextStart < seg.size() && seg[nextStart] == L' ')
            {
                ++nextStart;
            }
            seg = seg.substr(nextStart);
        }
    }
}

class LiveCommitWorld final : public IShadowWorld
{
public:
    LiveCommitWorld(
        void* worldPtr,
        uintptr_t addrTreasury,
        uintptr_t addrCrimeCommit,
        uintptr_t addrCrimeDelete,
        uintptr_t addrDiscardVeh,
        uintptr_t addrNotifInit,
        uintptr_t addrNotifRebuild,
        uintptr_t addrGameOpNew,
        uintptr_t addrNotifVecInsert,
        uintptr_t offWorldNotifVec,
        uintptr_t addrCreateVeh,
        uintptr_t addrDetachCar)
        : m_world(worldPtr),
          m_addrTreasury(addrTreasury),
          m_addrCrimeCommit(addrCrimeCommit),
          m_addrCrimeDelete(addrCrimeDelete),
          m_addrDiscardVeh(addrDiscardVeh),
          m_addrNotifInit(addrNotifInit),
          m_addrNotifRebuild(addrNotifRebuild),
          m_addrGameOpNew(addrGameOpNew),
          m_addrNotifVecInsert(addrNotifVecInsert),
          m_offWorldNotifVec(offWorldNotifVec),
          m_addrCreateVeh(addrCreateVeh),
          m_addrDetachCar(addrDetachCar)
    {
    }

    std::vector<CitizenView> GetCitizens() override { return {}; }
    std::vector<BuildingView> GetBuildings() override { return {}; }
    std::vector<VehicleView> GetVehicles() override { return {}; }
    std::vector<VehicleTypeView> GetVehicleTypes() override { return {}; }
    std::vector<CrimeCaseView> GetActiveCrimes() override { return {}; }

    void ApplyCitizenEnrichment(
        void* citizenHandle,
        float deltaHappiness,
        float deltaHealth,
        bool fillNeeds,
        float deltaLoyalty) override
    {
        if (!citizenHandle)
        {
            return;
        }
        const uintptr_t base = reinterpret_cast<uintptr_t>(citizenHandle);
        __try
        {
            auto addClamped = [](uintptr_t addr, float delta)
            {
                if (delta == 0.0f)
                {
                    return;
                }
                float* p = reinterpret_cast<float*>(addr);
                *p = std::clamp(*p + delta, 0.0f, 1.0f);
            };
            addClamped(base + g_off.citHappiness, deltaHappiness);
            addClamped(base + g_off.citHealth, deltaHealth);
            addClamped(base + g_off.citLoyalty, deltaLoyalty);
            if (fillNeeds)
            {
                *reinterpret_cast<float*>(base + g_off.citFood) = 1.0f;
                *reinterpret_cast<float*>(base + g_off.citAlcohol) = 1.0f;
                *reinterpret_cast<float*>(base + g_off.citCulture) = 1.0f;
                *reinterpret_cast<float*>(base + g_off.citSport) = 1.0f;
            }
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
        }
    }

    void DeductBuildingGoods(void* buildingHandle, float tonnes) override
    {
        DeductBuildingStoredTonnes(reinterpret_cast<uintptr_t>(buildingHandle), tonnes);
    }

    void StripVehicleToZeroCondition(void* vehicleHandle, float targetWearRatio = 1.0f) override
    {
        if (!vehicleHandle)
        {
            return;
        }
        const uintptr_t veh = reinterpret_cast<uintptr_t>(vehicleHandle);
        __try
        {
            const uintptr_t vtPtr = *reinterpret_cast<const uintptr_t*>(veh + g_off.vehType);
            if (vtPtr != 0)
            {
                const double maxLife = ResolveVehicleMaxLife(vtPtr);
                if (maxLife > 0.0)
                {
                    const float clampedWear = std::clamp(targetWearRatio, 0.50f, 1.0f);
                    const double curRemaining = *reinterpret_cast<const double*>(veh + g_off.vehWear);
                    const double targetRemaining = maxLife * static_cast<double>(1.0f - clampedWear);
                    if (std::isfinite(curRemaining) && targetRemaining < curRemaining)
                    {
                        *reinterpret_cast<double*>(veh + g_off.vehWear) = targetRemaining;
                    }
                }
            }
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
        }
    }

    bool DestroyVehicleUncredited(void* vehicleHandle) override
    {
        if (!m_world || !m_addrDiscardVeh || !vehicleHandle)
        {
            return false;
        }
        using DiscardFn = void(__fastcall*)(void* world, void* veh, uint8_t b1, uint8_t b2);
        __try
        {
            reinterpret_cast<DiscardFn>(m_addrDiscardVeh)(m_world, vehicleHandle, 0, 0);
            return true;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return false;
        }
    }

    bool SpawnPersonalCarForCitizen(
        void* citizenHandle,
        int32_t vehicleTypeId,
        float wearRatio,
        void* buildingHandle = nullptr) override
    {
        if (!m_world || !m_addrCreateVeh || !citizenHandle || vehicleTypeId < 0)
        {
            return false;
        }
        __try
        {
            void* targetBld = buildingHandle;
            if (!targetBld)
            {
                targetBld = *reinterpret_cast<void* const*>(reinterpret_cast<uintptr_t>(citizenHandle) + g_off.citHome);
            }
            if (!targetBld)
            {
                return false;
            }

            // World + 0x128F8: std::vector<VehicleType> with stride 0xA0C8
            constexpr uintptr_t kWorldVehTypesOff = 0x128F8;
            constexpr size_t kVehTypeStride = 0xA0C8;
            const uintptr_t worldBase = reinterpret_cast<uintptr_t>(m_world);
            const uintptr_t vtBegin = *reinterpret_cast<const uintptr_t*>(worldBase + kWorldVehTypesOff);
            const uintptr_t vtEnd = *reinterpret_cast<const uintptr_t*>(worldBase + kWorldVehTypesOff + 8);
            if (!vtBegin || vtEnd <= vtBegin)
            {
                return false;
            }
            const size_t vtCount = (vtEnd - vtBegin) / kVehTypeStride;
            if (static_cast<size_t>(vehicleTypeId) >= vtCount)
            {
                return false;
            }
            const uintptr_t vtPtr = vtBegin + static_cast<size_t>(vehicleTypeId) * kVehTypeStride;

            using CreateVehFn = void*(__fastcall*)(
                void* world,
                void* vehType,
                void* building,
                uint8_t flag4,
                int32_t param5,
                uint8_t param6,
                uint8_t param7);
            void* newVeh = reinterpret_cast<CreateVehFn>(m_addrCreateVeh)(
                m_world,
                reinterpret_cast<void*>(vtPtr),
                targetBld,
                0,
                -1,
                0,
                0);
            if (!newVeh)
            {
                return false;
            }

            const double maxLife = ResolveVehicleMaxLife(vtPtr);
            if (maxLife > 0.0)
            {
                const float clampedWear = std::clamp(wearRatio, 0.0f, 1.0f);
                *reinterpret_cast<double*>(reinterpret_cast<uintptr_t>(newVeh) + g_off.vehWear) =
                    maxLife * static_cast<double>(1.0f - clampedWear);
            }

            const uintptr_t citAddr = reinterpret_cast<uintptr_t>(citizenHandle);
            const uintptr_t oldCar = *reinterpret_cast<const uintptr_t*>(citAddr + g_off.citPersonalCar);
            if (oldCar != 0 && m_addrDetachCar)
            {
                using DetachFn = void(__fastcall*)(void* world, void* citizen);
                reinterpret_cast<DetachFn>(m_addrDetachCar)(m_world, citizenHandle);
            }
            *reinterpret_cast<void**>(citAddr + g_off.citPersonalCar) = newVeh;
            *reinterpret_cast<void**>(reinterpret_cast<uintptr_t>(newVeh) + g_off.vehOwner) = citizenHandle;
            return true;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return false;
        }
    }

    bool DismissCrimeCase(void* crimeHandle) override
    {
        if (!m_world || !m_addrCrimeDelete || !crimeHandle)
        {
            return false;
        }
        using DeleteFn = void(__fastcall*)(void* world, void* crimeCase);
        __try
        {
            reinterpret_cast<DeleteFn>(m_addrCrimeDelete)(m_world, crimeHandle);
            return true;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return false;
        }
    }

    bool ReleasePrisoner(void* citizenHandle) override
    {
        if (!citizenHandle)
        {
            return false;
        }
        return SafeWrite(reinterpret_cast<uintptr_t>(citizenHandle) + g_off.citPrison, uintptr_t{0});
    }

    bool ImpoundPersonalCar(void* citizenHandle) override
    {
        if (!citizenHandle)
        {
            return false;
        }
        return SafeWrite(reinterpret_cast<uintptr_t>(citizenHandle) + g_off.citPersonalCar, uintptr_t{0});
    }

    void RegisterCrimeEvent(void* citizenHandle, void* /*buildingHandle*/, int32_t severity) override
    {
        if (!m_world || !m_addrCrimeCommit || !citizenHandle)
        {
            return;
        }
        using CommitFn = void(__fastcall*)(void* world, void* citizen, int32_t sev);
        __try
        {
            reinterpret_cast<CommitFn>(m_addrCrimeCommit)(m_world, citizenHandle, severity);
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
        }
    }

    void DeductTreasuryRub(double amountRub) override
    {
        if (!m_addrTreasury || amountRub <= 0.0)
        {
            return;
        }
        // player_treasury (g_GameObj): +0x5A8 = USD, +0x5B0 = RUB on WRSR 1.2.0.x
        constexpr uintptr_t kOffTreasuryRub = 0x5B0;
        double rub = 0.0;
        if (SafeRead(m_addrTreasury + kOffTreasuryRub, rub))
        {
            rub -= amountRub;
            SafeWrite(m_addrTreasury + kOffTreasuryRub, rub);
        }
    }

    void CreditTreasuryUsd(double amountUsd) override
    {
        if (!m_addrTreasury || amountUsd <= 0.0)
        {
            return;
        }
        constexpr uintptr_t kOffTreasuryUsd = 0x5A8;
        double usd = 0.0;
        if (SafeRead(m_addrTreasury + kOffTreasuryUsd, usd))
        {
            usd += amountUsd;
            SafeWrite(m_addrTreasury + kOffTreasuryUsd, usd);
        }
    }

    void PushHudAlert(const wchar_t* title, const wchar_t* body, float x, float z, int32_t color) override
    {
        ShadowRuntime::Instance().PushUiAlert(title, body);

        if (!m_world || !m_addrNotifInit || !m_addrNotifRebuild ||
            !m_addrGameOpNew || !m_addrNotifVecInsert || m_offWorldNotifVec == 0)
        {
            return;
        }
        wchar_t wrappedLines[4][64] = {};
        WrapAlertBody(body, wrappedLines);

        using OpNewFn = void*(__fastcall*)(size_t size);
        using InitFn = void(__fastcall*)(void* world, void* notifMsg);
        using VecInsertFn = void*(__fastcall*)(void* vec, void** outIt, void* pos, size_t count, void** valPtr);
        using RebuildFn = void(__fastcall*)(void* world);
        __try
        {
            auto* msg = static_cast<uint8_t*>(reinterpret_cast<OpNewFn>(m_addrGameOpNew)(0x4340));
            if (!msg)
            {
                return;
            }
            std::memset(msg, 0, 0x4340);
            reinterpret_cast<InitFn>(m_addrNotifInit)(m_world, msg);
            wcsncpy_s(reinterpret_cast<wchar_t*>(msg), 256, title ? title : L"Shadow Economy", _TRUNCATE);

            static constexpr size_t kLineOffsets[4] = {0x2200, 0x2600, 0x2A00, 0x2E00};
            for (size_t li = 0; li < 4; ++li)
            {
                if (wrappedLines[li][0] != L'\0')
                {
                    wcsncpy_s(reinterpret_cast<wchar_t*>(msg + kLineOffsets[li]), 512, wrappedLines[li], _TRUNCATE);
                }
            }

            const bool isJailbreak = (title && std::wcsstr(title, L"Jailbreak") != nullptr);
            const char* iconRelPath =
                isJailbreak ? "shadoweconomy/notif_jailbreak.png" : "shadoweconomy/notif_theft.png";
            strncpy_s(reinterpret_cast<char*>(msg + 0x421C), 256, iconRelPath, _TRUNCATE);
            *reinterpret_cast<float*>(msg + 0x4200) = x;
            *reinterpret_cast<float*>(msg + 0x4208) = z;
            *reinterpret_cast<int32_t*>(msg + 0x4324) = color;

            const uintptr_t vecBase = reinterpret_cast<uintptr_t>(m_world) + m_offWorldNotifVec;
            void* beginPos = *reinterpret_cast<void**>(vecBase);
            void* msgPtr = msg;
            void* outIt = nullptr;
            reinterpret_cast<VecInsertFn>(m_addrNotifVecInsert)(
                reinterpret_cast<void*>(vecBase),
                &outIt,
                beginPos,
                1,
                &msgPtr);

            *reinterpret_cast<uint64_t*>(vecBase + 0x34) = 0;
            *reinterpret_cast<uint8_t*>(vecBase + 0x30) = 0;
            reinterpret_cast<RebuildFn>(m_addrNotifRebuild)(m_world);
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
        }
    }

private:
    void* m_world = nullptr;
    uintptr_t m_addrTreasury = 0;
    uintptr_t m_addrCrimeCommit = 0;
    uintptr_t m_addrCrimeDelete = 0;
    uintptr_t m_addrDiscardVeh = 0;
    uintptr_t m_addrNotifInit = 0;
    uintptr_t m_addrNotifRebuild = 0;
    uintptr_t m_addrGameOpNew = 0;
    uintptr_t m_addrNotifVecInsert = 0;
    uintptr_t m_offWorldNotifVec = 0;
    uintptr_t m_addrCreateVeh = 0;
    uintptr_t m_addrDetachCar = 0;
};

} // namespace

ShadowRuntime& ShadowRuntime::Instance()
{
    static ShadowRuntime inst;
    return inst;
}

void ShadowRuntime::Initialize(const GrmlHostApi* host)
{
    m_host = host;
    if (!m_host)
    {
        return;
    }

    HMODULE hSelf = nullptr;
    if (GetModuleHandleExW(
            GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCWSTR>(&ShadowRuntime::Instance),
            &hSelf) &&
        hSelf)
    {
        wchar_t modPath[MAX_PATH] = {};
        if (GetModuleFileNameW(hSelf, modPath, MAX_PATH) > 0)
        {
            m_pluginDir = std::filesystem::path(modPath).parent_path().wstring();
        }
    }

    LoadShadowOffsets(m_pluginDir, m_host);

    const std::wstring defaultIni =
        m_pluginDir.empty() ? L"ShadowEconomy.ini"
                            : (std::filesystem::path(m_pluginDir) / L"ShadowEconomy.ini").wstring();

    wchar_t iniBuf[MAX_PATH] = {};
    if (m_host->GetPluginConfigPath &&
        m_host->GetPluginConfigPath(kModId, defaultIni.c_str(), iniBuf, MAX_PATH))
    {
        m_iniPath = iniBuf;
        std::lock_guard<std::mutex> lk(m_engineMutex);
        m_engine.LoadConfig(m_iniPath);
    }

    {
        std::lock_guard<std::mutex> lk(m_engineMutex);
        m_status.familyRemittancesDetected = (GetModuleHandleA("FamilyRemittances.dll") != nullptr);
    }

    if (m_host->RegisterSaveEvents)
    {
        m_host->RegisterSaveEvents(&ShadowRuntime::OnSaveLoad, &ShadowRuntime::OnSaveUnload, this);
        std::lock_guard<std::mutex> lk(m_engineMutex);
        m_status.saveCallbacksRegistered = true;
    }
    if (m_host->RegisterSaveWriteEvent)
    {
        m_host->RegisterSaveWriteEvent(&ShadowRuntime::OnSaveWrite, this);
    }

    StartWorkerThread();
    InstallResearchHooks();

    if (m_host->RegisterPostScanCallback)
    {
        m_host->RegisterPostScanCallback(&ShadowRuntime::OnPostScan, this);
    }
}

void ShadowRuntime::Shutdown()
{
    StopWorkerThread();
    m_host = nullptr;
}

void ShadowRuntime::StartWorkerThread()
{
    if (!m_worker.joinable())
    {
        m_worker = std::jthread([this](std::stop_token st) { WorkerThreadMain(st); });
    }
}

void ShadowRuntime::StopWorkerThread()
{
    if (m_worker.joinable())
    {
        m_worker.request_stop();
        m_workerCv.notify_all();
        m_worker.join();
    }
}

void ShadowRuntime::WorkerThreadMain(std::stop_token st)
{
    while (!st.stop_requested())
    {
        WorldSnapshot jobSnap;
        bool forced = false;
        uint64_t jobGen = 0;
        {
            std::unique_lock<std::mutex> lk(m_workerMutex);
            m_workerCv.wait(lk, [&]() { return m_jobPending || st.stop_requested(); });
            if (st.stop_requested())
            {
                break;
            }
            jobSnap = std::move(m_workerJobSnap);
            forced = m_jobForced;
            jobGen = m_jobGeneration;
            m_jobPending = false;
        }

        if (jobGen != m_saveGeneration.load(std::memory_order_acquire))
        {
            continue;
        }

        const double t0 = NowMs();
        std::vector<ShadowMutation> result;
        std::vector<std::string> dbgLogs;
        {
            std::lock_guard<std::mutex> elk(m_engineMutex);
            if (jobGen != m_saveGeneration.load(std::memory_order_acquire))
            {
                continue;
            }
            result = m_engine.ComputeDailyMutations(jobSnap, forced);
            dbgLogs = m_engine.TakeDebugLogs();
        }
        const double elapsed = NowMs() - t0;

        if (!dbgLogs.empty() && m_host && m_host->Log)
        {
            for (const auto& line : dbgLogs)
            {
                m_host->Log(1, kModId, "%s", line.c_str());
            }
        }

        {
            std::lock_guard<std::mutex> lk(m_workerMutex);
            if (jobGen == m_saveGeneration.load(std::memory_order_acquire))
            {
                m_readyMutations = std::move(result);
                m_completedWorkerMs = elapsed;
                m_mutationsReady = true;
            }
        }
    }
}

ShadowConfig ShadowRuntime::GetConfigCopy() const
{
    std::lock_guard<std::mutex> lk(m_engineMutex);
    return m_engine.Config();
}

void ShadowRuntime::UpdateConfig(const ShadowConfig& cfg)
{
    std::lock_guard<std::mutex> lk(m_engineMutex);
    const int32_t currentDir = m_engine.Config().directive; // Directive is pure research
    m_engine.Config() = cfg;
    m_engine.Config().directive = currentDir;
}

ShadowStats ShadowRuntime::GetStatsCopy() const
{
    std::lock_guard<std::mutex> lk(m_engineMutex);
    return m_engine.Stats();
}

std::vector<CriminalSummary> ShadowRuntime::GetTopCriminalsCopy() const
{
    std::lock_guard<std::mutex> lk(m_engineMutex);
    return m_engine.GetTopCriminals(50);
}

HookRuntimeStatus ShadowRuntime::GetStatusCopy() const
{
    std::lock_guard<std::mutex> lk(m_engineMutex);
    return m_status;
}

void ShadowRuntime::SaveConfigToIni()
{
    if (!m_iniPath.empty())
    {
        std::lock_guard<std::mutex> lk(m_engineMutex);
        m_engine.SaveConfig(m_iniPath);
    }
}

void ShadowRuntime::ResetConfigToDefaults()
{
    std::lock_guard<std::mutex> lk(m_engineMutex);
    m_engine.ResetConfigToDefaults();
}

void ShadowRuntime::TriggerManualDailyTick()
{
    m_manualTickRequested.store(true, std::memory_order_release);
}

std::wstring ShadowRuntime::BuildSidecarPath(const wchar_t* saveDir) const
{
    wchar_t localAppData[MAX_PATH] = {};
    if (FAILED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, localAppData)))
    {
        return {};
    }
    const std::filesystem::path savePath(saveDir ? saveDir : L"default");
    std::wstring saveName = savePath.filename().wstring();
    if (saveName.empty())
    {
        saveName = savePath.parent_path().filename().wstring();
    }
    if (saveName.empty())
    {
        saveName = L"default";
    }
    const std::filesystem::path dir =
        std::filesystem::path(localAppData) / L"GRML" / L"mod_data" / L"shadoweconomy" / saveName;
    return (dir / L"shadoweconomy.bin").wstring();
}

void ShadowRuntime::PushUiAlert(const wchar_t* title, const wchar_t* body)
{
    const std::string t8 = WideToUtf8Local(title ? std::wstring(title) : L"Shadow Economy");
    const std::string b8 = WideToUtf8Local(body ? std::wstring(body) : L"");

    {
        std::lock_guard<std::mutex> lk(m_engineMutex);
        ShadowAlertEntry entry{};
        entry.day = m_engine.Stats().lastProcessedDay;
        entry.title = t8;
        entry.body = b8;
        m_recentAlerts.push_back(std::move(entry));
        if (m_recentAlerts.size() > 15)
        {
            m_recentAlerts.erase(m_recentAlerts.begin());
        }
    }

    if (m_host && m_host->Log)
    {
        m_host->Log(2, kModId, "ALERT: %s - %s", t8.c_str(), b8.c_str());
    }
}

std::vector<ShadowAlertEntry> ShadowRuntime::GetRecentAlertsCopy() const
{
    std::lock_guard<std::mutex> lk(m_engineMutex);
    return m_recentAlerts;
}

void GRML_CALL ShadowRuntime::OnPostScan(void* userData)
{
    auto* self = static_cast<ShadowRuntime*>(userData);
    if (!self || !self->m_host || !self->m_host->ResolveNamedOffset)
    {
        return;
    }

    uintptr_t addrSimStep = 0;
    const bool reqOk =
        self->m_host->ResolveNamedOffset("in_game_flag", &self->m_addrInGameFlag) &&
        self->m_host->ResolveNamedOffset("sim_step", &addrSimStep) &&
        self->m_host->ResolveNamedOffset("game_date_day", &self->m_addrGameDateDay) &&
        self->m_host->ResolveNamedOffset("person_vector", &self->m_addrPersonVector) &&
        self->m_host->ResolveNamedOffset("buildings_vector", &self->m_addrBuildingsVector) &&
        self->m_host->ResolveNamedOffset("world_vehicles_off", &self->m_offWorldVehicles) &&
        self->m_host->ResolveNamedOffset("player_treasury", &self->m_addrPlayerTreasury);

    uint32_t optResolved = 0;
    uint32_t optTotal = 0;
    auto opt = [&](const char* name, uintptr_t& out)
    {
        ++optTotal;
        if (self->m_host->ResolveNamedOffset(name, &out) && out != 0)
        {
            ++optResolved;
        }
    };
    opt("world_crime_cases_off", self->m_addrWorldCrimeCasesOff);
    opt("crime_commit", self->m_addrCrimeCommit);
    opt("crime_delete_case", self->m_addrCrimeDeleteCase);
    opt("discard_vehicle_uncredited", self->m_addrDiscardVehicleUncredited);
    opt("drain_veh_delete_queue", self->m_addrDrainVehDeleteQueue);
    opt("create_vehicle", self->m_addrCreateVehicle);
    opt("personal_car_assign", self->m_addrPersonalCarAssign);
    opt("detach_personal_car", self->m_addrDetachPersonalCar);
    opt("notif_msg_init", self->m_addrNotifMsgInit);
    opt("notif_rebuild_popups", self->m_addrNotifRebuildPopups);
    opt("game_operator_new", self->m_addrGameOperatorNew);
    opt("notif_vec_insert", self->m_addrNotifVecInsert);
    opt("world_notif_vec_off", self->m_offWorldNotifVec);
    if (self->m_offWorldNotifVec == 0)
    {
        self->m_offWorldNotifVec = g_off.worldNotifVec;
    }
    opt("ResearchManager", self->m_addrResearchManager);
    opt("resource_vector", self->m_addrResourceVector);
    uintptr_t resStride = 0;
    if (self->m_host->ResolveNamedOffset("resource_stride", &resStride) && resStride >= 0x80 && resStride <= 0x2000)
    {
        self->m_resStride = resStride;
    }
    opt("world_crime_enabled_off", self->m_offWorldCrimeEnabled);
    if (self->m_offWorldCrimeEnabled == 0)
    {
        self->m_offWorldCrimeEnabled = g_off.worldCrimeEnabled;
    }

    {
        std::lock_guard<std::mutex> lk(self->m_engineMutex);
        self->m_status.offsetsResolved = reqOk;
        self->m_status.resolvedOptionalCount = optResolved;
        self->m_status.totalOptionalCount = optTotal;
    }

    if (self->m_host->Log)
    {
        self->m_host->Log(
            reqOk ? 1 : 3,
            kModId,
            "PostScan offsets: required=%s, optional=%u/%u",
            reqOk ? "OK" : "FAIL",
            optResolved,
            optTotal);
    }

    if (reqOk && addrSimStep != 0 && self->m_host->hooks && self->m_host->hooks->CreateHook)
    {
        if (self->m_host->hooks->CreateHook(
                kModId,
                "sim_step",
                reinterpret_cast<void*>(addrSimStep),
                reinterpret_cast<void*>(&ShadowRuntime::HookedSimStep),
                reinterpret_cast<void**>(&self->m_origSimStep)) != 0)
        {
            std::lock_guard<std::mutex> lk(self->m_engineMutex);
            self->m_status.simStepHooked = true;
        }
        else if (self->m_host->Log)
        {
            self->m_host->Log(3, kModId, "Failed to hook sim_step @ 0x%p", reinterpret_cast<void*>(addrSimStep));
        }
    }
}

void ShadowRuntime::ClearStagingAndCommitOnSimThread()
{
    m_stage = PipeStage::Idle;
    m_stagingSnap = WorldSnapshot{};
    m_cachedVehicleTypes.clear();
    m_vehicleTypesCached = false;
    m_lastVehicleTypeScanDay = -1000;
    m_buildingMetaCache.clear();
    m_relevantBuildingPtrs.clear();
    m_lastBuildingCount = 0;
    m_lastBuildingScanDay = -1000;
    m_buildingFullScanActive = false;
    m_stagingWorkMap.clear();
    m_captureCursor = 0;
    m_captureAccumMs = 0.0;
    m_stagingForced = false;
    m_commitQueue.clear();
    m_commitCursor = 0;
    m_lastScheduledDay = -1;
    m_manualTickRequested.store(false, std::memory_order_release);
}

void ShadowRuntime::ResetSessionState(bool clearSidecarAndName)
{
    m_saveGeneration.fetch_add(1, std::memory_order_acq_rel);
    m_resetRequested.store(true, std::memory_order_release);
    m_manualTickRequested.store(false, std::memory_order_release);

    {
        std::lock_guard<std::mutex> wlk(m_workerMutex);
        m_jobPending = false;
        m_mutationsReady = false;
        m_readyMutations.clear();
        m_workerJobSnap = WorldSnapshot{};
        m_completedWorkerMs = 0.0;
    }

    {
        std::lock_guard<std::mutex> lk(m_engineMutex);
        m_engine.ResetState();
        m_prevResearchMask = -1;
        m_status.lastSnapCitizens = 0;
        m_status.lastSnapBuildings = 0;
        m_status.lastSnapSkimTargets = 0;
        m_status.lastSnapVehicles = 0;
        m_status.lastSnapCrimes = 0;
        m_status.pendingMutations = 0;
        m_status.lastCaptureMs = 0.0;
        m_status.lastWorkerMs = 0.0;
        m_status.lastCommitMs = 0.0;
        m_status.pipeStage = 0;
        m_recentAlerts.clear();
        if (clearSidecarAndName)
        {
            m_currentSidecarPath.clear();
            m_status.activeSaveName.clear();
            m_pendingLoadSaveDir.clear();
            m_pendingLoadTickMs = 0;
        }
    }
}

void ShadowRuntime::ApplySaveLoadFromDir(const wchar_t* saveDir)
{
    m_lastSaveLoadMs.store(GetTickCount64(), std::memory_order_release);
    std::lock_guard<std::mutex> lk(m_engineMutex);
    m_currentSidecarPath = BuildSidecarPath(saveDir);
    if (!m_currentSidecarPath.empty())
    {
        const bool loaded = m_engine.LoadState(m_currentSidecarPath);
        m_lastScheduledDay = m_engine.Stats().lastProcessedDay;
        if (m_host && m_host->Log)
        {
            const std::filesystem::path sp(saveDir ? saveDir : L"");
            const auto u8 = sp.filename().u8string();
            const std::string name8(reinterpret_cast<const char*>(u8.data()), u8.size());
            m_host->Log(
                1,
                kModId,
                "Sidecar %s for '%s' (criminals=%llu, day=%d)",
                loaded ? "loaded" : "initialized fresh",
                name8.c_str(),
                static_cast<unsigned long long>(m_engine.Stats().activeCriminals),
                m_engine.Stats().lastProcessedDay);
        }
    }
    const std::filesystem::path sp(saveDir ? saveDir : L"");
    const auto u8 = sp.filename().u8string();
    m_status.activeSaveName =
        u8.empty() ? std::string() : std::string(reinterpret_cast<const char*>(u8.c_str()));
}

void ShadowRuntime::ConsumeDeferredSaveLoad()
{
    std::wstring deferredDir;
    {
        std::lock_guard<std::mutex> lk(m_engineMutex);
        if (!m_pendingLoadSaveDir.empty() && (GetTickCount64() - m_pendingLoadTickMs) < 10000ull)
        {
            deferredDir = std::move(m_pendingLoadSaveDir);
        }
        m_pendingLoadSaveDir.clear();
        m_pendingLoadTickMs = 0;
    }
    if (!deferredDir.empty())
    {
        ApplySaveLoadFromDir(deferredDir.c_str());
    }
}

void GRML_CALL ShadowRuntime::OnSaveLoad(const wchar_t* saveDir, void* userData)
{
    auto* self = static_cast<ShadowRuntime*>(userData);
    if (!self)
    {
        return;
    }

    // While already in-game, opening the Save/Load dialog or saving causes SOVIET64.exe to probe
    // .zip save headers, triggering spurious SaveEvents::Loaded callbacks. Defer applying the load
    // until HookedSimStep observes in_game_flag drop to 0 or worldPtr change.
    {
        std::lock_guard<std::mutex> lk(self->m_engineMutex);
        if (self->m_wasInGame)
        {
            self->m_pendingLoadSaveDir = saveDir ? saveDir : L"";
            self->m_pendingLoadTickMs = GetTickCount64();
            return;
        }
        self->m_pendingLoadSaveDir.clear();
        self->m_pendingLoadTickMs = 0;
    }

    self->ResetSessionState(true);
    self->ApplySaveLoadFromDir(saveDir);
}

void GRML_CALL ShadowRuntime::OnSaveUnload(const wchar_t* /*saveDir*/, void* userData)
{
    auto* self = static_cast<ShadowRuntime*>(userData);
    if (!self)
    {
        return;
    }
    // Ignore spurious Main Menu file probes emitted by the engine within ~1.5s of starting a save load
    if ((GetTickCount64() - self->m_lastSaveLoadMs.load(std::memory_order_acquire)) < 1500ull &&
        !self->m_wasInGame)
    {
        return;
    }
    self->ResetSessionState(true);
    if (self->m_host && self->m_host->Log)
    {
        self->m_host->Log(1, kModId, "Session state reset on save unload");
    }
}

void GRML_CALL ShadowRuntime::OnSaveWrite(const wchar_t* saveDir, void* userData)
{
    auto* self = static_cast<ShadowRuntime*>(userData);
    if (!self)
    {
        return;
    }
    std::lock_guard<std::mutex> lk(self->m_engineMutex);
    const std::wstring target =
        (saveDir && *saveDir) ? self->BuildSidecarPath(saveDir) : self->m_currentSidecarPath;
    if (!target.empty())
    {
        const bool ok = self->m_engine.SaveState(target);
        if (self->m_host && self->m_host->Log)
        {
            const std::filesystem::path sp(saveDir ? saveDir : L"");
            const auto u8 = sp.filename().u8string();
            const std::string name8(reinterpret_cast<const char*>(u8.data()), u8.size());
            self->m_host->Log(
                ok ? 1 : 3,
                kModId,
                "Sidecar %s for '%s' (criminals=%llu, day=%d, ticks=%llu)",
                ok ? "saved" : "save FAILED",
                name8.c_str(),
                static_cast<unsigned long long>(self->m_engine.Stats().activeCriminals),
                self->m_engine.Stats().lastProcessedDay,
                static_cast<unsigned long long>(self->m_engine.Stats().totalTicks));
        }
    }
}

void __fastcall ShadowRuntime::HookedSimStep(void* worldPtr, float dt)
{
    auto& rt = ShadowRuntime::Instance();
    const double t0 = NowMs();

    if (rt.m_origSimStep)
    {
        rt.m_origSimStep(worldPtr, dt);
    }

    uint8_t inGame = 0;
    const bool isInGame = (rt.m_addrInGameFlag && SafeRead(rt.m_addrInGameFlag, inGame) && inGame != 0);

    // Note: Do NOT reset on (!isInGame && rt.m_wasInGame) because opening the Pause/Save menu
    // can drop in_game_flag to 0 while the same world is still loaded. Real unloads fire OnSaveUnload,
    // and in-place save loads change worldPtr.
    if (isInGame && worldPtr != nullptr && rt.m_lastWorldPtr != nullptr && worldPtr != rt.m_lastWorldPtr)
    {
        // Switched World instance directly without OnSaveUnload
        rt.ResetSessionState(false);
        rt.ConsumeDeferredSaveLoad();
    }

    if (rt.m_resetRequested.exchange(false, std::memory_order_acq_rel))
    {
        rt.ClearStagingAndCommitOnSimThread();
    }

    rt.m_wasInGame = isInGame;
    if (isInGame && worldPtr != nullptr)
    {
        rt.m_lastWorldPtr = worldPtr;
    }
    else if (!isInGame)
    {
        rt.m_lastWorldPtr = nullptr;
    }

    if (isInGame)
    {
        bool crimeEnabled = true;
        if (worldPtr && rt.m_offWorldCrimeEnabled != 0)
        {
            int32_t flag = 1;
            if (SafeRead(reinterpret_cast<uintptr_t>(worldPtr) + rt.m_offWorldCrimeEnabled, flag))
            {
                crimeEnabled = (flag != 0);
            }
        }
        {
            std::lock_guard<std::mutex> lk(rt.m_engineMutex);
            rt.m_status.inGame = true;
            rt.m_status.crimeAndJusticeEnabled = crimeEnabled;
        }

        if (crimeEnabled)
        {
            if ((++rt.m_researchSyncCounter % 60u) == 1u)
            {
                rt.SyncInGameResearchDirectives();
            }

            int32_t currentDay = -1;
            if (rt.m_addrGameDateDay != 0 && SafeRead(rt.m_addrGameDateDay, currentDay) && currentDay >= 0)
            {
                rt.AdvancePipeline(worldPtr, currentDay);
            }
        }
    }
    else
    {
        std::lock_guard<std::mutex> lk(rt.m_engineMutex);
        rt.m_status.inGame = false;
        rt.m_status.crimeAndJusticeEnabled = true;
    }

    const double elapsedMs = NowMs() - t0;
    {
        std::lock_guard<std::mutex> lk(rt.m_engineMutex);
        if (elapsedMs > rt.m_status.peakSimStepMs)
        {
            rt.m_status.peakSimStepMs = elapsedMs;
        }
    }

    if (rt.m_host && rt.m_host->ui && rt.m_host->ui->ReportHookTiming)
    {
        rt.m_host->ui->ReportHookTiming(kModId, "sim_step", 1, elapsedMs);
    }
}

void ShadowRuntime::AdvancePipeline(void* worldPtr, int32_t currentDay)
{
    bool enabled = true;
    int32_t rolloverDays = 1;
    {
        std::lock_guard<std::mutex> lk(m_engineMutex);
        enabled = m_engine.Config().enabled;
        rolloverDays = m_engine.Config().rolloverIntervalDays;
        m_status.pipeStage = static_cast<uint32_t>(m_stage);
    }
    if (!enabled)
    {
        return;
    }

    switch (m_stage)
    {
    case PipeStage::Idle:
    {
        const bool manual = m_manualTickRequested.exchange(false, std::memory_order_acq_rel);
        const bool dayDue = manual || (m_lastScheduledDay < 0) ||
                            ((currentDay - m_lastScheduledDay) >= rolloverDays);
        if (dayDue)
        {
            m_lastScheduledDay = currentDay;
            m_stagingForced = manual;
            m_stagingSnap = WorldSnapshot{};
            m_stagingSnap.currentDay = currentDay;
            m_stagingSnap.scrapMetalUsdPerTonne = ReadScrapMetalUsdPrice(m_addrResourceVector, m_resStride);
            m_stagingWorkMap.clear();
            m_captureCursor = 0;
            m_captureAccumMs = 0.0;
            m_stage = PipeStage::CapturingBuildings;
        }
        break;
    }

    case PipeStage::CapturingBuildings:
    {
        const double t0 = NowMs();
        PtrVec vec{};
        if (m_addrBuildingsVector && SafeRead(m_addrBuildingsVector, vec) && vec.begin != 0 && vec.end > vec.begin)
        {
            const size_t total = (vec.end - vec.begin) / sizeof(uintptr_t);
            if (total <= 500000)
            {
                if (m_captureCursor == 0)
                {
                    m_buildingFullScanActive =
                        m_relevantBuildingPtrs.empty() || (total != m_lastBuildingCount) ||
                        ((m_stagingSnap.currentDay - m_lastBuildingScanDay) >= 90);
                    if (m_buildingFullScanActive)
                    {
                        m_relevantBuildingPtrs.clear();
                        m_buildingMetaCache.clear();
                        m_lastBuildingCount = total;
                        m_lastBuildingScanDay = m_stagingSnap.currentDay;
                    }
                    m_stagingSnap.buildings.reserve(
                        m_buildingFullScanActive ? total : m_relevantBuildingPtrs.size());
                }

                const size_t scanTotal = m_buildingFullScanActive ? total : m_relevantBuildingPtrs.size();
                const size_t endIdx = (std::min)(scanTotal, m_captureCursor + kBuildingBatchSize);
                uint32_t skimFound = 0;

                for (size_t i = m_captureCursor; i < endIdx; ++i)
                {
                    uintptr_t bldPtr = 0;
                    if (m_buildingFullScanActive)
                    {
                        if (!SafeRead(vec.begin + i * sizeof(uintptr_t), bldPtr) || bldPtr == 0)
                        {
                            continue;
                        }
                    }
                    else
                    {
                        bldPtr = m_relevantBuildingPtrs[i];
                        if (bldPtr == 0)
                        {
                            continue;
                        }
                    }

                    CachedBuildingStatic meta{};
                    auto cIt = m_buildingMetaCache.find(bldPtr);
                    if (cIt != m_buildingMetaCache.end())
                    {
                        meta = cIt->second;
                    }
                    else
                    {
                        if (!CaptureBuildingBase(bldPtr, meta.typeId, meta.x, meta.z))
                        {
                            continue;
                        }
                        meta.isSkimCandidate =
                            (meta.typeId == BuildingTypeId::Shop || meta.typeId == BuildingTypeId::Storage ||
                             meta.typeId == BuildingTypeId::Factory);
                        meta.isParking = (meta.typeId == BuildingTypeId::Parking);
                        meta.scanWorkers =
                            (meta.typeId == BuildingTypeId::PoliceStation ||
                             meta.typeId == BuildingTypeId::SecretPolice ||
                             meta.typeId == BuildingTypeId::Prison ||
                             meta.typeId == BuildingTypeId::CityHall ||
                             meta.typeId == BuildingTypeId::CourtHouse);
                        meta.isRelevant =
                            meta.isSkimCandidate || meta.isParking || meta.scanWorkers ||
                            (meta.typeId == BuildingTypeId::Living) || (meta.typeId == BuildingTypeId::Hotel);
                        m_buildingMetaCache.emplace(bldPtr, meta);
                        if (m_buildingFullScanActive && meta.isRelevant)
                        {
                            m_relevantBuildingPtrs.push_back(bldPtr);
                        }
                    }
                    if (!meta.isRelevant)
                    {
                        continue;
                    }

                    BuildingView bv{};
                    bv.handle = reinterpret_cast<void*>(bldPtr);
                    bv.typeId = meta.typeId;
                    bv.x = meta.x;
                    bv.z = meta.z;

                    if (meta.isSkimCandidate)
                    {
                        bv.storedTonnes = ReadBuildingStoredTonnes(bldPtr, meta.typeId);
                    }
                    if (meta.isParking)
                    {
                        bv.hasFreeParkingSlot = ReadParkingHasFreeSlot(bldPtr);
                    }
                    if (bv.storedTonnes > 0.1f)
                    {
                        ++skimFound;
                    }

                    // Only scan workers on staffed Police, Secret Police, Prison, City Hall, or Courthouse
                    const bool scanWorkers = meta.scanWorkers;
                    const int32_t typeId = meta.typeId;
                    if (scanWorkers)
                    {
                        PtrVec workers{};
                        if (SafeRead(bldPtr + g_off.bldWorkersVec, workers) && workers.begin != 0 && workers.end > workers.begin)
                        {
                            const size_t wc = (workers.end - workers.begin) / sizeof(uintptr_t);
                            if (wc > 0 && wc < 5000)
                            {
                                bv.workerCount = static_cast<int32_t>(wc);
                                double sumLoy = 0.0;
                                int32_t valid = 0;
                                for (size_t w = 0; w < wc; ++w)
                                {
                                    uintptr_t wPtr = 0;
                                    float loy = 0.5f;
                                    if (SafeRead(workers.begin + w * sizeof(uintptr_t), wPtr) && wPtr != 0)
                                    {
                                        m_stagingWorkMap[reinterpret_cast<void*>(wPtr)] = {bv.handle, typeId};
                                        if (SafeRead(wPtr + g_off.citLoyalty, loy))
                                        {
                                            sumLoy += loy;
                                            ++valid;
                                        }
                                    }
                                }
                                if (valid > 0)
                                {
                                    bv.avgWorkerLoyalty = static_cast<float>(sumLoy / valid);
                                }
                            }
                        }
                    }

                    m_stagingSnap.buildings.push_back(bv);
                }

                {
                    std::lock_guard<std::mutex> lk(m_engineMutex);
                    if (m_captureCursor == 0)
                    {
                        m_status.lastSnapSkimTargets = skimFound;
                    }
                    else
                    {
                        m_status.lastSnapSkimTargets += skimFound;
                    }
                }

                m_captureCursor = endIdx;
                m_captureAccumMs += (NowMs() - t0);
                if (m_captureCursor < scanTotal)
                {
                    break;
                }
            }
        }
        m_captureCursor = 0;
        m_stage = PipeStage::CapturingCitizens;
        break;
    }

    case PipeStage::CapturingCitizens:
    {
        const double t0 = NowMs();
        PtrVec vec{};
        if (m_addrPersonVector && SafeRead(m_addrPersonVector, vec) && vec.begin != 0 && vec.end > vec.begin)
        {
            const size_t total = (vec.end - vec.begin) / sizeof(uintptr_t);
            if (total <= 2000000)
            {
                if (m_captureCursor == 0)
                {
                    m_stagingSnap.citizens.reserve(total);
                }
                const size_t endIdx = (std::min)(total, m_captureCursor + kCitizenBatchSize);
                for (size_t i = m_captureCursor; i < endIdx; ++i)
                {
                    uintptr_t citPtr = 0;
                    if (!SafeRead(vec.begin + i * sizeof(uintptr_t), citPtr) || citPtr == 0)
                    {
                        continue;
                    }
                    CitizenView cv{};
                    cv.index = static_cast<uint32_t>(i);
                    cv.handle = reinterpret_cast<void*>(citPtr);
                    if (CaptureCitizen(citPtr, cv))
                    {
                        auto wIt = m_stagingWorkMap.find(cv.handle);
                        if (wIt != m_stagingWorkMap.end())
                        {
                            cv.workBuilding = wIt->second.first;
                            cv.workBuildingTypeId = wIt->second.second;
                            cv.hasJob = true;
                        }
                        m_stagingSnap.citizens.push_back(cv);
                    }
                }
                m_captureCursor = endIdx;
                m_captureAccumMs += (NowMs() - t0);
                if (m_captureCursor < total)
                {
                    break;
                }
            }
        }
        m_stagingWorkMap.clear();
        m_captureCursor = 0;
        m_stage = PipeStage::CapturingVehicles;
        break;
    }

    case PipeStage::CapturingVehicles:
    {
        const double t0 = NowMs();
        PtrVec vehVec{};
        const uintptr_t vehVecAddr = (worldPtr && m_offWorldVehicles)
                                         ? (reinterpret_cast<uintptr_t>(worldPtr) + m_offWorldVehicles + 8u)
                                         : 0;
        if (vehVecAddr && SafeRead(vehVecAddr, vehVec) && vehVec.begin != 0 && vehVec.end > vehVec.begin)
        {
            const size_t total = (vehVec.end - vehVec.begin) / sizeof(uintptr_t);
            if (total <= 500000)
            {
                if (m_captureCursor == 0)
                {
                    m_stagingSnap.vehicles.reserve(total);
                }
                const size_t endIdx = (std::min)(total, m_captureCursor + kVehicleBatchSize);
                for (size_t i = m_captureCursor; i < endIdx; ++i)
                {
                    uintptr_t vehPtr = 0;
                    if (!SafeRead(vehVec.begin + i * sizeof(uintptr_t), vehPtr) || vehPtr == 0)
                    {
                        continue;
                    }
                    VehicleView vv{};
                    vv.index = static_cast<uint32_t>(i);
                    vv.handle = reinterpret_cast<void*>(vehPtr);
                    if (CaptureVehicle(vehPtr, vv))
                    {
                        m_stagingSnap.vehicles.push_back(vv);
                    }
                }
                m_captureCursor = endIdx;
                m_captureAccumMs += (NowMs() - t0);
                if (m_captureCursor < total)
                {
                    break;
                }
            }
        }

        // Capture VehicleTypes every ~3 months (90 days) in-game (World + 0x128F8, stride 0xA0C8)
        if (worldPtr && (!m_vehicleTypesCached || (m_stagingSnap.currentDay - m_lastVehicleTypeScanDay) >= 90))
        {
            constexpr uintptr_t kWorldVehTypesOff = 0x128F8;
            constexpr size_t kVehTypeStride = 0xA0C8;
            PtrVec vtVec{};
            if (SafeRead(reinterpret_cast<uintptr_t>(worldPtr) + kWorldVehTypesOff, vtVec) &&
                vtVec.begin != 0 && vtVec.end > vtVec.begin)
            {
                const size_t vtCount = (vtVec.end - vtVec.begin) / kVehTypeStride;
                if (vtCount > 0 && vtCount <= 16384)
                {
                    m_cachedVehicleTypes.clear();
                    m_cachedVehicleTypes.reserve(64);
                    for (size_t i = 0; i < vtCount; ++i)
                    {
                        VehicleTypeView vtv{};
                        if (CaptureVehicleTypeEntry(vtVec.begin + i * kVehTypeStride, static_cast<int32_t>(i), vtv))
                        {
                            m_cachedVehicleTypes.push_back(vtv);
                        }
                    }
                    m_vehicleTypesCached = true;
                    m_lastVehicleTypeScanDay = m_stagingSnap.currentDay;
                }
            }
        }
        m_stagingSnap.vehicleTypes = m_cachedVehicleTypes;

        // Also capture active crime cases (tiny vector)
        if (worldPtr && m_addrWorldCrimeCasesOff)
        {
            PtrVec cvec{};
            if (SafeRead(reinterpret_cast<uintptr_t>(worldPtr) + m_addrWorldCrimeCasesOff, cvec) &&
                cvec.begin != 0 && cvec.end > cvec.begin)
            {
                const size_t cCount = (cvec.end - cvec.begin) / sizeof(uintptr_t);
                if (cCount <= 50000)
                {
                    m_stagingSnap.crimes.reserve(cCount);
                    for (size_t i = 0; i < cCount; ++i)
                    {
                        uintptr_t crPtr = 0;
                        if (!SafeRead(cvec.begin + i * sizeof(uintptr_t), crPtr) || crPtr == 0)
                        {
                            continue;
                        }
                        CrimeCaseView cv{};
                        cv.handle = reinterpret_cast<void*>(crPtr);
                        if (CaptureCrime(crPtr, cv))
                        {
                            m_stagingSnap.crimes.push_back(cv);
                        }
                    }
                }
            }
        }

        m_captureAccumMs += (NowMs() - t0);
        {
            std::lock_guard<std::mutex> lk(m_engineMutex);
            m_status.lastSnapBuildings = static_cast<uint32_t>(m_stagingSnap.buildings.size());
            m_status.lastSnapCitizens = static_cast<uint32_t>(m_stagingSnap.citizens.size());
            m_status.lastSnapVehicles = static_cast<uint32_t>(m_stagingSnap.vehicles.size());
            m_status.lastSnapCrimes = static_cast<uint32_t>(m_stagingSnap.crimes.size());
            m_status.lastCaptureMs = m_captureAccumMs;
        }

        // Dispatch snapshot to background worker thread
        {
            std::lock_guard<std::mutex> wlk(m_workerMutex);
            m_workerJobSnap = std::move(m_stagingSnap);
            m_jobForced = m_stagingForced;
            m_jobGeneration = m_saveGeneration.load(std::memory_order_acquire);
            m_mutationsReady = false;
            m_jobPending = true;
        }
        m_workerCv.notify_one();
        m_captureCursor = 0;
        m_stage = PipeStage::Computing;
        break;
    }

    case PipeStage::Computing:
    {
        bool ready = false;
        double workerMs = 0.0;
        {
            std::lock_guard<std::mutex> wlk(m_workerMutex);
            if (m_mutationsReady)
            {
                m_commitQueue = std::move(m_readyMutations);
                m_commitCursor = 0;
                m_mutationsReady = false;
                workerMs = m_completedWorkerMs;
                ready = true;
            }
        }
        if (ready)
        {
            std::lock_guard<std::mutex> lk(m_engineMutex);
            m_status.lastWorkerMs = workerMs;
            m_status.pendingMutations = static_cast<uint32_t>(m_commitQueue.size());
            m_status.lastCommitMs = 0.0;
            m_stage = m_commitQueue.empty() ? PipeStage::Idle : PipeStage::Committing;
        }
        break;
    }

    case PipeStage::Committing:
    {
        const double t0 = NowMs();
        const size_t endIdx = (std::min)(m_commitQueue.size(), m_commitCursor + kMaxCommitsPerTick);
        LiveCommitWorld commitWorld(
            worldPtr,
            m_addrPlayerTreasury,
            m_addrCrimeCommit,
            m_addrCrimeDeleteCase,
            m_addrDiscardVehicleUncredited,
            m_addrNotifMsgInit,
            m_addrNotifRebuildPopups,
            m_addrGameOperatorNew,
            m_addrNotifVecInsert,
            m_offWorldNotifVec,
            m_addrCreateVehicle,
            m_addrDetachPersonalCar);

        std::vector<ShadowMutation> slice(
            m_commitQueue.begin() + static_cast<ptrdiff_t>(m_commitCursor),
            m_commitQueue.begin() + static_cast<ptrdiff_t>(endIdx));
        ShadowEngine::ApplyMutations(slice, commitWorld);
        m_commitCursor = endIdx;

        const double dtMs = NowMs() - t0;
        const size_t remaining = (m_commitQueue.size() > m_commitCursor)
                                     ? (m_commitQueue.size() - m_commitCursor)
                                     : 0;
        {
            std::lock_guard<std::mutex> lk(m_engineMutex);
            m_status.lastCommitMs += dtMs;
            m_status.pendingMutations = static_cast<uint32_t>(remaining);
        }

        if (m_commitCursor >= m_commitQueue.size())
        {
            m_commitQueue.clear();
            m_commitCursor = 0;
            m_stage = PipeStage::Idle;
        }
        break;
    }
    }
}

void ShadowRuntime::InstallResearchHooks()
{
    if (!m_host || !m_host->hooks || !m_host->hooks->CreateHook)
    {
        return;
    }

    // Hook ucrtbase.dll!fopen (used by SOVIET64.exe for media_soviet/research/research.ini & icons)
    HMODULE hCrt = GetModuleHandleA("ucrtbase.dll");
    if (!hCrt)
    {
        hCrt = GetModuleHandleA("api-ms-win-crt-stdio-l1-1-0.dll");
    }
    if (hCrt)
    {
        if (auto* target = reinterpret_cast<void*>(GetProcAddress(hCrt, "fopen")))
        {
            if (m_host->hooks->CreateHook(
                    kModId,
                    "fopen_research",
                    target,
                    reinterpret_cast<void*>(&ShadowRuntime::HookedFopen),
                    reinterpret_cast<void**>(&m_origFopen)) != 0)
            {
                std::lock_guard<std::mutex> lk(m_engineMutex);
                m_status.fopenHooked = true;
            }
        }
    }

    if (HMODULE hK32 = GetModuleHandleW(L"kernel32.dll"))
    {
        if (auto* target = reinterpret_cast<void*>(GetProcAddress(hK32, "CreateFileW")))
        {
            if (m_host->hooks->CreateHook(
                    kModId,
                    "CreateFileW_research",
                    target,
                    reinterpret_cast<void*>(&ShadowRuntime::HookedCreateFileW),
                    reinterpret_cast<void**>(&m_origCreateFileW)) != 0)
            {
                std::lock_guard<std::mutex> lk(m_engineMutex);
                m_status.createFileWHooked = true;
            }
        }
    }

    if (HMODULE hC3D = GetModuleHandleA("C3DDLL64.dll"))
    {
        if (auto* target = reinterpret_cast<void*>(
                GetProcAddress(hC3D, "?GetString@C3D_LANGUAGE@@QEAAPEA_WH@Z")))
        {
            if (m_host->hooks->CreateHook(
                    kModId,
                    "C3D_GetString",
                    target,
                    reinterpret_cast<void*>(&ShadowRuntime::HookedGetString),
                    reinterpret_cast<void**>(&m_origGetString)) != 0)
            {
                std::lock_guard<std::mutex> lk(m_engineMutex);
                m_status.getStringHooked = true;
            }
        }
    }
}

FILE* __cdecl ShadowRuntime::HookedFopen(const char* filename, const char* mode)
{
    WRSR_PROFILE_HOOK("ShadowEconomy::Fopen");
    auto& rt = ShadowRuntime::Instance();
    if (!rt.m_origFopen)
    {
        return nullptr;
    }

    if (filename && mode && mode[0] == 'r')
    {
        if (EndsWithPathInsensitive(filename, "media_soviet/research/research.ini"))
        {
            // Read source research.ini via Win32 (NEVER pass ucrtbase.dll FILE* into /MT static CRT fread/fclose!)
            HANDLE srcH = CreateFileA(
                filename,
                GENERIC_READ,
                FILE_SHARE_READ | FILE_SHARE_WRITE,
                nullptr,
                OPEN_EXISTING,
                FILE_ATTRIBUTE_NORMAL,
                nullptr);
            if (srcH != INVALID_HANDLE_VALUE)
            {
                LARGE_INTEGER fsz{};
                std::string buf;
                if (GetFileSizeEx(srcH, &fsz) && fsz.QuadPart > 0 && fsz.QuadPart < 16 * 1024 * 1024)
                {
                    buf.resize(static_cast<size_t>(fsz.QuadPart));
                    DWORD got = 0;
                    if (ReadFile(srcH, buf.data(), static_cast<DWORD>(buf.size()), &got, nullptr))
                    {
                        buf.resize(got);
                    }
                    else
                    {
                        buf.clear();
                    }
                }
                CloseHandle(srcH);

                if (!buf.empty())
                {
                    if (buf.find("shadow_ministry_doctrine") == std::string::npos)
                    {
                        buf.append(kShadowResearchFragment);
                    }

                    wchar_t localAppData[MAX_PATH] = {};
                    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, localAppData)))
                    {
                        const std::filesystem::path mergedDir =
                            std::filesystem::path(localAppData) / L"GRML" / L"mod_data" / L"shadoweconomy";
                        std::error_code ec;
                        std::filesystem::create_directories(mergedDir, ec);
                        const std::filesystem::path mergedPath = mergedDir / L"research_merged.ini";
                        HANDLE outH = CreateFileW(
                            mergedPath.c_str(),
                            GENERIC_WRITE,
                            0,
                            nullptr,
                            CREATE_ALWAYS,
                            FILE_ATTRIBUTE_NORMAL,
                            nullptr);
                        if (outH != INVALID_HANDLE_VALUE)
                        {
                            DWORD written = 0;
                            const BOOL okW = WriteFile(outH, buf.data(), static_cast<DWORD>(buf.size()), &written, nullptr);
                            CloseHandle(outH);
                            if (okW && written == buf.size())
                            {
                                const std::string mergedUtf8 = WideToUtf8Local(mergedPath.wstring());
                                return rt.m_origFopen(mergedUtf8.c_str(), mode);
                            }
                        }
                    }
                }
            }
        }

        if (!rt.m_pluginDir.empty())
        {
            static constexpr const char* kIconNamesA[] = {
                "shadow_ministry_doctrine.png",
                "shadow_directive_tolerance.png",
                "shadow_directive_policing.png",
                "shadow_directive_taskforce.png",
                "notif_theft.png",
                "notif_jailbreak.png",
            };
            for (const char* icon : kIconNamesA)
            {
                if (EndsWithPathInsensitive(filename, icon))
                {
                    const bool isNotif = (std::strncmp(icon, "notif_", 6) == 0);
                    const std::filesystem::path localIcon =
                        std::filesystem::path(rt.m_pluginDir) / L"vfs" / L"media_soviet" /
                        (isNotif ? L"shadoweconomy" : L"research") / icon;
                    if (std::filesystem::exists(localIcon))
                    {
                        const std::string localUtf8 = WideToUtf8Local(localIcon.wstring());
                        return rt.m_origFopen(localUtf8.c_str(), mode);
                    }
                    break;
                }
            }
        }
    }

    return rt.m_origFopen(filename, mode);
}

HANDLE WINAPI ShadowRuntime::HookedCreateFileW(
    LPCWSTR lpFileName,
    DWORD dwDesiredAccess,
    DWORD dwShareMode,
    LPSECURITY_ATTRIBUTES lpSecurityAttributes,
    DWORD dwCreationDisposition,
    DWORD dwFlagsAndAttributes,
    HANDLE hTemplateFile)
{
    WRSR_PROFILE_HOOK("ShadowEconomy::CreateFileW");
    auto& rt = ShadowRuntime::Instance();
    if (!rt.m_origCreateFileW)
    {
        return INVALID_HANDLE_VALUE;
    }

    if (lpFileName && (dwDesiredAccess & GENERIC_READ) && !(dwDesiredAccess & GENERIC_WRITE))
    {
        if (EndsWithInsensitiveW(lpFileName, L"media_soviet\\research\\research.ini") ||
            EndsWithInsensitiveW(lpFileName, L"media_soviet/research/research.ini"))
        {
            HANDLE origH = rt.m_origCreateFileW(
                lpFileName, dwDesiredAccess, dwShareMode, lpSecurityAttributes,
                dwCreationDisposition, dwFlagsAndAttributes, hTemplateFile);
            if (origH != INVALID_HANDLE_VALUE)
            {
                LARGE_INTEGER sz{};
                if (GetFileSizeEx(origH, &sz) && sz.QuadPart > 0 && sz.QuadPart < 16 * 1024 * 1024)
                {
                    std::string buf(static_cast<size_t>(sz.QuadPart), '\0');
                    DWORD bytesRead = 0;
                    if (ReadFile(origH, buf.data(), static_cast<DWORD>(buf.size()), &bytesRead, nullptr))
                    {
                        buf.resize(bytesRead);
                        if (buf.find("shadow_ministry_doctrine") == std::string::npos)
                        {
                            buf.append(kShadowResearchFragment);
                        }
                        wchar_t localAppData[MAX_PATH] = {};
                        if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, localAppData)))
                        {
                            const std::filesystem::path mergedDir =
                                std::filesystem::path(localAppData) / L"GRML" / L"mod_data" / L"shadoweconomy";
                            std::error_code ec;
                            std::filesystem::create_directories(mergedDir, ec);
                            const std::filesystem::path mergedPath = mergedDir / L"research_merged.ini";
                            HANDLE outH = rt.m_origCreateFileW(
                                mergedPath.c_str(),
                                GENERIC_WRITE,
                                0,
                                nullptr,
                                CREATE_ALWAYS,
                                FILE_ATTRIBUTE_NORMAL,
                                nullptr);
                            if (outH != INVALID_HANDLE_VALUE)
                            {
                                DWORD written = 0;
                                WriteFile(outH, buf.data(), static_cast<DWORD>(buf.size()), &written, nullptr);
                                CloseHandle(outH);
                                CloseHandle(origH);
                                return rt.m_origCreateFileW(
                                    mergedPath.c_str(), dwDesiredAccess, dwShareMode, lpSecurityAttributes,
                                    OPEN_EXISTING, dwFlagsAndAttributes, hTemplateFile);
                            }
                        }
                    }
                }
                return origH;
            }
        }

        if (!rt.m_pluginDir.empty())
        {
            static constexpr const wchar_t* kIconNames[] = {
                L"shadow_ministry_doctrine.png",
                L"shadow_directive_tolerance.png",
                L"shadow_directive_policing.png",
                L"shadow_directive_taskforce.png",
                L"notif_theft.png",
                L"notif_jailbreak.png",
            };
            for (const wchar_t* icon : kIconNames)
            {
                if (EndsWithInsensitiveW(lpFileName, icon))
                {
                    const bool isNotif = (std::wcsncmp(icon, L"notif_", 6) == 0);
                    const std::filesystem::path localIcon =
                        std::filesystem::path(rt.m_pluginDir) / L"vfs" / L"media_soviet" /
                        (isNotif ? L"shadoweconomy" : L"research") / icon;
                    if (std::filesystem::exists(localIcon))
                    {
                        return rt.m_origCreateFileW(
                            localIcon.c_str(), dwDesiredAccess, dwShareMode, lpSecurityAttributes,
                            dwCreationDisposition, dwFlagsAndAttributes, hTemplateFile);
                    }
                    break;
                }
            }
        }
    }

    return rt.m_origCreateFileW(
        lpFileName, dwDesiredAccess, dwShareMode, lpSecurityAttributes,
        dwCreationDisposition, dwFlagsAndAttributes, hTemplateFile);
}

const wchar_t* __fastcall ShadowRuntime::HookedGetString(void* selfPtr, int32_t stringId)
{
    WRSR_PROFILE_HOOK("ShadowEconomy::GetString");
    switch (stringId)
    {
    case 9300100:
        return L"MVD: Shadow Economy Doctrine";
    case 9300101:
        return L"Establishes Ministry of Internal Affairs oversight of underground smuggling, chop-shops, and police corruption.";
    case 9300102:
        return L"Directive 0: Corrupt Tolerance";
    case 9300103:
        return L"Turn a blind eye to underground skimming (+35% black-market activity, looser police bribery thresholds). Mutually exclusive with other directives.";
    case 9300104:
        return L"Directive 1: Routine Policing";
    case 9300105:
        return L"Standard republic policing against smuggling and vehicle theft. Mutually exclusive with other directives.";
    case 9300106:
        return L"Directive 2: Anti-Smuggling Taskforce";
    case 9300107:
        return L"Deploy special investigators (daily RUB budget, -45% skimming, stricter police loyalty checks). Mutually exclusive with other directives.";
    default:
        break;
    }

    auto& rt = ShadowRuntime::Instance();
    return rt.m_origGetString ? rt.m_origGetString(selfPtr, stringId) : L"";
}

void ShadowRuntime::SyncInGameResearchDirectives()
{
    if (!m_addrResearchManager)
    {
        return;
    }

    PtrVec vec{};
    if (!SafeRead(m_addrResearchManager, vec) || vec.begin == 0 || vec.end <= vec.begin)
    {
        return;
    }

    const size_t count = (vec.end - vec.begin) / g_off.researchStride;
    if (count > 512)
    {
        return;
    }

    uintptr_t recPtrs[3] = {0, 0, 0};
    bool done[3] = {false, false, false};
    uint32_t found = 0;

    for (size_t i = 0; i < count; ++i)
    {
        const uintptr_t rec = vec.begin + i * g_off.researchStride;
        char nameBuf[64] = {};
        if (!SafeReadResearchName(rec, nameBuf, sizeof(nameBuf)))
        {
            continue;
        }

        int idx = -1;
        if (std::strcmp(nameBuf, "shadow_directive_tolerance") == 0)
        {
            idx = 0;
        }
        else if (std::strcmp(nameBuf, "shadow_directive_policing") == 0)
        {
            idx = 1;
        }
        else if (std::strcmp(nameBuf, "shadow_directive_taskforce") == 0)
        {
            idx = 2;
        }

        if (idx >= 0)
        {
            recPtrs[idx] = rec;
            ++found;
            float prog = 0.0f;
            if (SafeRead(rec + g_off.researchProgress, prog))
            {
                done[idx] = (prog >= 1.0f);
            }
        }
    }

    int32_t toReset = 0;
    {
        std::lock_guard<std::mutex> lk(m_engineMutex);
        m_status.researchNodesFound = found;
        if (found > 0)
        {
            toReset = m_engine.SyncDirectiveFromResearch(m_prevResearchMask, done[0], done[1], done[2]);
        }
    }

    for (int d = 0; d < 3; ++d)
    {
        if ((toReset & (1 << d)) && recPtrs[d] != 0)
        {
            SafeWrite(recPtrs[d] + g_off.researchProgress, 0.0f);
        }
    }
}

} // namespace ShadowEconomy

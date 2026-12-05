// language: C++, file: naraka_ext.cpp, runtime: MinGW-w64 / C++20, target: Windows 11 x64
// *Compile: x86_64-w64-mingw32-g++ -std=c++20 -O2 -Wall -Wextra -municode -mwindows naraka_ext.cpp -o build/naraka_ext.exe -luser32 -lgdi32 -ldwmapi*

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <tlhelp32.h>
#include <dwmapi.h>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <string>
#include <string_view>
#include <vector>
#include <array>
#include <unordered_map>
#include <thread>
#include <chrono>
#include <atomic>
#include <mutex>
#include <algorithm>

// ============================================================================
// 1. CONSTANTS FROM .rdata FLOAT POOL (0x140022940 .. 0x1400229cc)
// ============================================================================
namespace Constants {
    constexpr float RAD_TO_DEG                  = 57.29578f; // 0x1400229a8 (0x42652ee1)
    constexpr float FALLBACK_SPLIT_DIST_M       = 2.0f;      // 0x140022970 (0x40000000)
    constexpr float FALLBACK_ANGLE_CLOSE_DEG    = 180.0f;    // 0x1400229b4 (0x43340000)
    constexpr float FALLBACK_ANGLE_FAR_DEG      = 100.0f;    // 0x1400229b0 (0x42c80000)

    // Table 7 charge-progress windows & ranges (0x14085449b .. 0x1408544ff)
    constexpr float T7_WIN1_MIN                 = 0.95f;     // 0x140022960 (0x3f733333)
    constexpr float T7_WIN1_MAX                 = 1.50f;     // 0x14002296c (0x3fc00000)
    constexpr float T7_WIN1_RANGE_M             = 9.50f;     // 0x1400229a0 (0x41180000)
    constexpr float T7_WIN2_MIN                 = 1.00f;     // 0x140022964 (0x3f800000)
    constexpr float T7_WIN2_MAX                 = 1.40f;     // 0x140022968 (0x3fb33333)
    constexpr float T7_WIN2_RANGE_M             = 7.50f;     // 0x140022994 (0x40f00000)

    // Hotkeys
    constexpr int VK_TOGGLE_ESP                 = VK_F1;
    constexpr int VK_TOGGLE_PARRY               = VK_F2;
    constexpr int VK_TOGGLE_SELFTEST            = VK_F3;
    constexpr int VK_EXIT_APP                   = VK_END;
    constexpr int VK_HOLD_COMBO                 = VK_XBUTTON2; // Mouse5
}

// ============================================================================
// 2. RUNTIME OFFSETS CONFIG (LOADED FROM offsets.ini BESIDE EXE)
// ============================================================================
struct RuntimeOffsets {
    uintptr_t entity_manager_rva    = 0x00000000; // Must be supplied from live GameAssembly_Super[_IBT].dll dump
    uintptr_t main_camera_rva       = 0x00000000; // Must be supplied from live GameAssembly_Super[_IBT].dll dump

    uintptr_t ent_list_array        = 0x18;
    uintptr_t ent_list_count        = 0x10;
    uintptr_t ent_position          = 0x90;
    uintptr_t ent_rotation_quat     = 0xA0;
    uintptr_t ent_health            = 0x140;
    uintptr_t ent_max_health        = 0x144;
    uintptr_t ent_armor             = 0x148;
    uintptr_t ent_team_id           = 0x154;
    uintptr_t ent_is_local          = 0x158;
    uintptr_t ent_weapon_id         = 0x180;
    uintptr_t ent_anim_controller   = 0x1C8;
    uintptr_t anim_name_il2cpp_str  = 0x20;
    uintptr_t anim_elapsed_time     = 0x4C;
    uintptr_t camera_view_proj      = 0x2E4;

    bool      ini_created           = false;
    bool      ini_loaded            = false;
};

namespace IniConfig {

std::wstring GetExeDirectory() {
    wchar_t buf[MAX_PATH]{};
    DWORD len = GetModuleFileNameW(nullptr, buf, MAX_PATH);
    if (len == 0 || len >= MAX_PATH) return L".";
    std::wstring full(buf, len);
    size_t pos = full.find_last_of(L"\\/");
    return (pos == std::wstring::npos) ? L"." : full.substr(0, pos);
}

std::string TrimAscii(std::string_view sv) {
    size_t start = 0;
    while (start < sv.size() && (sv[start] == ' ' || sv[start] == '\t' || sv[start] == '\r' || sv[start] == '\n'))
        ++start;
    size_t end = sv.size();
    while (end > start && (sv[end - 1] == ' ' || sv[end - 1] == '\t' || sv[end - 1] == '\r' || sv[end - 1] == '\n'))
        --end;
    return std::string(sv.substr(start, end - start));
}

bool WriteDefaultOffsetsIni(const std::wstring& path) {
    FILE* fp = _wfopen(path.c_str(), L"wb");
    if (!fp) return false;

    static const char kTemplate[] =
        "; Naraka: Bladepoint External 6-Tier Combat & ESP Offsets\r\n"
        "; Populate RVA values from your live IL2CPP dump of GameAssembly_Super.dll / GameAssembly_Super_IBT.dll.\r\n"
        "; All integer values accept hex (0x...) or decimal.\r\n\r\n"
        "[RVA]\r\n"
        "ENTITY_MANAGER_RVA=0x00000000\r\n"
        "MAIN_CAMERA_RVA=0x00000000\r\n\r\n"
        "[Entity]\r\n"
        "ENT_LIST_ARRAY=0x18\r\n"
        "ENT_LIST_COUNT=0x10\r\n"
        "ENT_POSITION=0x90\r\n"
        "ENT_ROTATION_QUAT=0xA0\r\n"
        "ENT_HEALTH=0x140\r\n"
        "ENT_MAX_HEALTH=0x144\r\n"
        "ENT_ARMOR=0x148\r\n"
        "ENT_TEAM_ID=0x154\r\n"
        "ENT_IS_LOCAL=0x158\r\n"
        "ENT_WEAPON_ID=0x180\r\n"
        "ENT_ANIM_CONTROLLER=0x1C8\r\n\r\n"
        "[Animator]\r\n"
        "ANIM_NAME_IL2CPP_STR=0x20\r\n"
        "ANIM_ELAPSED_TIME=0x4C\r\n\r\n"
        "[Camera]\r\n"
        "CAMERA_VIEW_PROJ=0x2E4\r\n";

    std::fwrite(kTemplate, 1, sizeof(kTemplate) - 1, fp);
    std::fclose(fp);
    return true;
}

void LoadOrCreateOffsetsIni(RuntimeOffsets& out) {
    std::wstring ini_path = GetExeDirectory() + L"\\offsets.ini";
    DWORD attrs = GetFileAttributesW(ini_path.c_str());
    if (attrs == INVALID_FILE_ATTRIBUTES) {
        out.ini_created = WriteDefaultOffsetsIni(ini_path);
        return;
    }

    FILE* fp = _wfopen(ini_path.c_str(), L"rb");
    if (!fp) return;

    char line_buf[512]{};
    while (std::fgets(line_buf, sizeof(line_buf), fp)) {
        std::string line = TrimAscii(line_buf);
        if (line.empty() || line[0] == ';' || line[0] == '#' || line[0] == '[') continue;

        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;

        std::string key = TrimAscii(std::string_view(line).substr(0, eq));
        std::string val = TrimAscii(std::string_view(line).substr(eq + 1));
        if (key.empty() || val.empty()) continue;

        uintptr_t parsed = static_cast<uintptr_t>(std::strtoull(val.c_str(), nullptr, 0));

        if      (key == "ENTITY_MANAGER_RVA")   out.entity_manager_rva   = parsed;
        else if (key == "MAIN_CAMERA_RVA")      out.main_camera_rva      = parsed;
        else if (key == "ENT_LIST_ARRAY")       out.ent_list_array       = parsed;
        else if (key == "ENT_LIST_COUNT")       out.ent_list_count       = parsed;
        else if (key == "ENT_POSITION")         out.ent_position         = parsed;
        else if (key == "ENT_ROTATION_QUAT")    out.ent_rotation_quat    = parsed;
        else if (key == "ENT_HEALTH")           out.ent_health           = parsed;
        else if (key == "ENT_MAX_HEALTH")       out.ent_max_health       = parsed;
        else if (key == "ENT_ARMOR")            out.ent_armor            = parsed;
        else if (key == "ENT_TEAM_ID")          out.ent_team_id          = parsed;
        else if (key == "ENT_IS_LOCAL")         out.ent_is_local         = parsed;
        else if (key == "ENT_WEAPON_ID")        out.ent_weapon_id        = parsed;
        else if (key == "ENT_ANIM_CONTROLLER")  out.ent_anim_controller  = parsed;
        else if (key == "ANIM_NAME_IL2CPP_STR") out.anim_name_il2cpp_str = parsed;
        else if (key == "ANIM_ELAPSED_TIME")    out.anim_elapsed_time    = parsed;
        else if (key == "CAMERA_VIEW_PROJ")     out.camera_view_proj     = parsed;
    }

    std::fclose(fp);
    out.ini_loaded = true;
}

} // namespace IniConfig

// ============================================================================
// 3. MATH & ENGINE DATA STRUCTURES
// ============================================================================
struct Vec3 {
    float x = 0.0f, y = 0.0f, z = 0.0f;
    Vec3 operator-(const Vec3& o) const { return { x - o.x, y - o.y, z - o.z }; }
    float HorizontalDist(const Vec3& o) const {
        float dx = x - o.x;
        float dz = z - o.z;
        return std::sqrt(dx * dx + dz * dz);
    }
    float Length3D() const { return std::sqrt(x * x + y * y + z * z); }
};

struct Quat {
    float x = 0.0f, y = 0.0f, z = 0.0f, w = 1.0f;
};

struct Vec2 { float x = 0.0f, y = 0.0f; };
struct Matrix4x4 { float m[4][4]{}; };

enum WeaponId : uint8_t {
    WEAPON_LONGSWORD           = 101, // sw
    WEAPON_KATANA              = 102, // katana
    WEAPON_GREATSWORD          = 103, // blade
    WEAPON_SPEAR               = 105, // spear
    WEAPON_DAGGER              = 106, // dagger
    WEAPON_NUNCHUCKS           = 116, // nunchucks
    WEAPON_DUAL_BLADES         = 118, // twinblades
    WEAPON_POLESWORD           = 119, // saber
    WEAPON_STAFF               = 120, // rod
    WEAPON_DUAL_HALBERDS       = 121, // dualhalberd
    WEAPON_FAN                 = 122, // fan
    WEAPON_HENG_SWORD          = 123, // hengdao
    WEAPON_FISTBLADES          = 124, // punch
    WEAPON_FLYING_KNIVES       = 127, // knife
    WEAPON_CHAIN_WHIP          = 128, // chainsword
    WEAPON_MECHANICAL_UMBRELLA = 130  // jiguansan
};

struct Rule40B {
    uint8_t           weapon_id;
    std::wstring_view anim;
    uint32_t          action_mode;
    float             max_range_m;
    float             max_angle_deg;
};

struct Rule56B {
    uint8_t           weapon_id;
    std::wstring_view anim;
    float             max_range_m;
    float             close_split_dist_m;
    float             far_split_dist_m;
    uint32_t          close_mode;
    uint32_t          far_mode;
    uint32_t          split_flag;
};

struct HeroRule32B {
    std::wstring_view anim_substr;
    float             max_range_m;
    uint32_t          delay_ms;
    uint32_t          cooldown_ms;
};

struct ChargeRule16B {
    uint8_t           weapon_id;
    std::wstring_view anim;
};

struct CombatDecision {
    bool         matched       = false;
    bool         is_hero_rule  = false;
    uint32_t     action_mode   = 1;
    float        max_range_m   = 0.0f;
    float        max_angle_deg = 100.0f;
    uint32_t     delay_ms      = 0;
    uint32_t     cooldown_ms   = 400;
    std::wstring rule_source;
};

struct EntitySnapshot {
    uintptr_t    address      = 0;
    Vec3         pos{};
    Quat         rot{};
    float        hp           = 0.0f;
    float        max_hp       = 0.0f;
    float        armor        = 0.0f;
    int32_t      team_id      = 0;
    bool         is_local     = false;
    uint8_t      weapon_id    = 0;
    float        anim_time    = 0.0f;
    std::wstring anim;
};

// ============================================================================
// 4. STATICALLY DECODED .rdata COMBAT TABLES (tables_detailed_en.json)
// ============================================================================
namespace CombatTables {

constexpr std::array<Rule40B, 102> kTable3Primary = {{
    { 101, L"male_sw_attack_light_03", 1, 7.0f, 100.0f },
    { 101, L"male_sw_attack_heavy_03", 1, 7.0f, 100.0f },
    { 101, L"male_sw_attack_light_copy_03", 1, 9.0f, 100.0f },
    { 101, L"male_sw_attack_light_copy_03_02", 1, 9.0f, 100.0f },
    { 101, L"male_sw_attack_heavy_copy_03", 1, 9.0f, 100.0f },
    { 101, L"male_sw_attack_heavy_copy_03_02", 1, 9.0f, 100.0f },
    { 101, L"male_sw_attack_hold_light_soul_01", 6, 10.0f, 100.0f },
    { 101, L"male_sw_attack_hold_heavy_soul_01", 6, 10.0f, 100.0f },
    { 101, L"male_sw_attack_hold_heavy_soul_02", 6, 10.0f, 100.0f },
    { 101, L"male_sw_attack_light_soul_04", 6, 11.0f, 100.0f },
    { 102, L"male_katana_attack_light_03", 1, 5.0f, 100.0f },
    { 102, L"male_katana_attack_heavy_03", 1, 5.0f, 100.0f },
    { 102, L"male_katana_attack_hold_light_01", 5, 6.0f, 100.0f },
    { 102, L"male_katana_attack_hold_light_02", 5, 6.0f, 100.0f },
    { 102, L"male_katana_attack_hold_heavy_01", 5, 6.0f, 100.0f },
    { 102, L"male_katana_attack_hold_heavy_02", 5, 6.0f, 100.0f },
    { 102, L"male_katana_attack_heavy_09", 1, 20.0f, 180.0f },
    { 102, L"male_katana_attack_heavy_soul_09", 1, 20.0f, 180.0f },
    { 102, L"male_katana_attack_heavy_09_pre", 1, 20.0f, 180.0f },
    { 102, L"male_katana_attack_heavy_soul_03", 1, 6.0f, 100.0f },
    { 102, L"male_katana_attack_hold_light_soul_03", 6, 5.0f, 100.0f },
    { 123, L"male_hengdao_attack_light_03", 1, 5.0f, 100.0f },
    { 123, L"male_hengdao_attack_heavy_03", 1, 5.0f, 100.0f },
    { 123, L"male_hengdao_attack_hold_light_01", 5, 6.0f, 100.0f },
    { 123, L"male_hengdao_attack_hold_heavy_01", 7, 6.0f, 100.0f },
    { 123, L"male_hengdao_attack_hold_heavy_02", 7, 6.0f, 100.0f },
    { 123, L"male_hengdao_attack_light_05", 1, 7.0f, 100.0f },
    { 123, L"male_hengdao_attack_hold_light_soul_01", 1, 9.0f, 100.0f },
    { 123, L"male_hengdao_attack_light_soul_05", 1, 9.0f, 100.0f },
    { 123, L"male_hengdao_crouch_attack_heavy_soul_01_1_pre", 1, 5.0f, 100.0f },
    { 123, L"male_hengdao_attack_hold_heavy_soul_02", 99, 9.0f, 100.0f },
    { 103, L"male_blade_attack_light_02", 1, 4.0f, 100.0f },
    { 103, L"female_blade_attack_light_02", 1, 4.0f, 100.0f },
    { 103, L"male_blade_attack_heavy_02", 1, 4.0f, 100.0f },
    { 103, L"female_blade_attack_heavy_02", 1, 4.0f, 100.0f },
    { 103, L"female_blade_attack_heavy_04", 1, 5.0f, 100.0f },
    { 103, L"male_blade_attack_heavy_04", 1, 5.0f, 100.0f },
    { 103, L"male_blade_attack_hold_light_01", 1, 6.0f, 100.0f },
    { 103, L"female_blade_attack_hold_light_01", 1, 6.0f, 100.0f },
    { 103, L"male_blade_attack_hold_light_02", 2, 5.5f, 100.0f },
    { 103, L"female_blade_attack_hold_light_02", 2, 5.5f, 100.0f },
    { 103, L"male_blade_attack_hold_light_03", 2, 8.0f, 100.0f },
    { 103, L"female_blade_attack_hold_light_03", 2, 8.0f, 100.0f },
    { 103, L"male_blade_attack_hold_light_soul_01", 1, 6.0f, 100.0f },
    { 103, L"female_blade_attack_hold_light_soul_01", 1, 6.0f, 100.0f },
    { 103, L"male_blade_attack_hold_light_copy_02", 2, 5.5f, 100.0f },
    { 103, L"male_blade_attack_heavy_05", 3, 10.0f, 100.0f },
    { 103, L"female_blade_attack_heavy_05", 3, 10.0f, 100.0f },
    { 103, L"female_blade_attack_heavy_05_2", 3, 10.0f, 100.0f },
    { 103, L"female_blade_attack_heavy_05_3", 3, 10.0f, 100.0f },
    { 103, L"male_blade_attack_heavy_06", 1, 10.0f, 100.0f },
    { 103, L"male_blade_attack_heavy_06_2", 1, 10.0f, 100.0f },
    { 103, L"male_blade_attack_heavy_06_3", 1, 10.0f, 100.0f },
    { 103, L"female_blade_attack_heavy_06", 1, 10.0f, 100.0f },
    { 103, L"female_blade_attack_heavy_06_2", 1, 10.0f, 100.0f },
    { 103, L"female_blade_attack_heavy_06_3", 1, 10.0f, 100.0f },
    { 103, L"male_blade_attack_heavy_copy_05", 3, 6.0f, 100.0f },
    { 103, L"male_blade_attack_heavy_copy_05_2", 3, 6.0f, 100.0f },
    { 103, L"male_blade_attack_heavy_copy_05_3", 3, 6.0f, 100.0f },
    { 103, L"female_blade_attack_heavy_copy_05", 3, 6.0f, 100.0f },
    { 103, L"female_blade_attack_heavy_copy_05_3", 3, 6.0f, 100.0f },
    { 103, L"male_blade_attack_heavy_copy_06", 3, 6.0f, 100.0f },
    { 103, L"male_blade_attack_heavy_copy_06_2", 3, 6.0f, 100.0f },
    { 103, L"male_blade_attack_heavy_copy_06_3", 3, 6.0f, 100.0f },
    { 103, L"female_blade_attack_heavy_copy_06_2", 3, 6.0f, 100.0f },
    { 103, L"female_blade_attack_heavy_copy_06_3", 3, 6.0f, 100.0f },
    { 103, L"male_blade_attack_heavy_03", 5, 5.0f, 100.0f },
    { 103, L"female_blade_attack_heavy_03", 5, 5.0f, 100.0f },
    { 103, L"male_blade_attack_light_06", 1, 5.0f, 100.0f },
    { 103, L"female_blade_attack_light_06", 1, 5.0f, 100.0f },
    { 103, L"male_blade_attack_hold_light_soul_03_1", 2, 8.0f, 100.0f },
    { 103, L"male_blade_attack_hold_light_soul_03_2", 2, 8.0f, 100.0f },
    { 103, L"male_blade_attack_hold_light_soul_03_3", 2, 8.0f, 100.0f },
    { 103, L"male_blade_attack_hold_light_soul_03_4", 2, 8.0f, 100.0f },
    { 103, L"male_blade_origin_attack_light_01", 1, 6.0f, 100.0f },
    { 103, L"male_blade_origin_attack_hold_light_01", 1, 6.0f, 100.0f },
    { 119, L"male_saber_attack_light_02", 1, 6.0f, 100.0f },
    { 119, L"female_saber_attack_light_02", 1, 6.0f, 100.0f },
    { 119, L"male_saber_attack_heavy_02", 1, 6.0f, 100.0f },
    { 119, L"female_saber_attack_heavy_02", 1, 6.0f, 100.0f },
    { 119, L"male_saber_attack_hold_light_01", 4, 6.0f, 180.0f },
    { 119, L"male_saber_attack_hold_light_02", 4, 6.0f, 180.0f },
    { 119, L"male_saber_attack_hold_light_03", 4, 6.0f, 180.0f },
    { 119, L"female_saber_attack_hold_light_01", 4, 6.0f, 180.0f },
    { 119, L"female_saber_attack_hold_light_02", 4, 6.0f, 180.0f },
    { 119, L"female_saber_attack_hold_light_03", 4, 6.0f, 180.0f },
    { 119, L"male_saber_attack_hold_heavy_01", 1, 7.0f, 100.0f },
    { 119, L"male_saber_attack_hold_heavy_02", 1, 7.0f, 100.0f },
    { 119, L"male_saber_attack_hold_heavy_03", 1, 7.0f, 100.0f },
    { 119, L"female_saber_attack_hold_heavy_01", 1, 7.0f, 100.0f },
    { 119, L"female_saber_attack_hold_heavy_02", 1, 7.0f, 100.0f },
    { 119, L"female_saber_attack_hold_heavy_03", 1, 7.0f, 100.0f },
    { 119, L"male_saber_attack_hold_light_soul_01", 7, 8.0f, 100.0f },
    { 119, L"male_saber_attack_hold_light_soul_02", 7, 8.0f, 100.0f },
    { 119, L"female_saber_attack_hold_light_soul_01", 7, 8.0f, 100.0f },
    { 119, L"female_saber_attack_hold_light_soul_02", 7, 8.0f, 100.0f },
    { 119, L"female_saber_attack_hold_light_soul_03", 7, 8.0f, 100.0f },
    { 119, L"female_saber_attack_heavy_04", 1, 5.0f, 100.0f },
    { 119, L"male_saber_attack_heavy_04", 1, 5.0f, 100.0f },
    { 119, L"male_saber_attack_heavy_03", 5, 6.0f, 100.0f },
    { 119, L"female_saber_attack_heavy_03", 5, 6.0f, 100.0f },
    { 119, L"male_saber_attack_light_06", 1, 6.0f, 100.0f }
}};

constexpr std::array<Rule40B, 109> kTable3Secondary = {{
    { 119, L"female_saber_attack_light_06", 1, 6.0f, 100.0f },
    { 119, L"female_saber_attack_heavy_09", 1, 6.0f, 100.0f },
    { 119, L"male_saber_attack_heavy_09", 1, 6.0f, 100.0f },
    { 119, L"male_saber_attack_hold_heavy_soul_03", 1, 8.0f, 100.0f },
    { 119, L"female_saber_attack_hold_heavy_soul_03", 1, 8.0f, 100.0f },
    { 119, L"female_saber_attack_light_03", 6, 6.0f, 100.0f },
    { 119, L"male_saber_attack_light_03", 6, 6.0f, 100.0f },
    { 119, L"male_saber_origin_attack_light_01", 1, 6.0f, 100.0f },
    { 119, L"male_saber_origin_attack_hold_light_01", 1, 6.0f, 100.0f },
    { 119, L"male_saber_attack_heavy_09_soul_01", 1, 6.0f, 100.0f },
    { 119, L"male_saber_attack_heavy_09_soul_01_3", 1, 6.0f, 100.0f },
    { 119, L"male_saber_attack_heavy_09_soul_01_2", 1, 6.0f, 100.0f },
    { 105, L"male_spear_attack_light_03", 1, 4.0f, 100.0f },
    { 105, L"male_spear_attack_heavy_03", 1, 6.0f, 100.0f },
    { 105, L"male_spear_attack_hold_heavy_01", 1, 7.0f, 100.0f },
    { 105, L"male_spear_attack_hold_light_03_soul_01", 1, 10.0f, 30.0f },
    { 105, L"male_spear_attack_hold_light_03_soul_02", 1, 10.0f, 30.0f },
    { 105, L"male_spear_attack_hold_heavy_03_soul_01", 1, 10.0f, 30.0f },
    { 105, L"male_spear_attack_hold_heavy_03_soul_02", 1, 10.0f, 30.0f },
    { 105, L"male_spear_attack_hold_heavy_soul_01", 1, 6.0f, 100.0f },
    { 105, L"male_spear_attack_heavy_soul_03", 1, 6.0f, 100.0f },
    { 105, L"male_spear_attack_light_soul_03", 1, 6.0f, 100.0f },
    { 105, L"male_spear_attack_hold_light_soul_01", 6, 6.0f, 100.0f },
    { 105, L"male_spear_origin_attack_light_01", 1, 6.0f, 100.0f },
    { 105, L"male_spear_origin_attack_hold_light_01", 1, 6.0f, 100.0f },
    { 105, L"male_spear_origin_attack_hold_light_02", 1, 6.0f, 100.0f },
    { 105, L"male_spear_origin_attack_hold_light_03", 1, 6.0f, 100.0f },
    { 120, L"male_rod_attack_light_03", 1, 6.0f, 100.0f },
    { 120, L"male_rod_attack_heavy_03", 1, 6.0f, 100.0f },
    { 120, L"male_rod_attack_hold_heavy_01", 6, 8.0f, 100.0f },
    { 120, L"male_rod_attack_light_soul_03", 1, 6.0f, 100.0f },
    { 120, L"male_rod_attack_hold_light_soul_01", 6, 8.0f, 100.0f },
    { 120, L"male_rod_attack_heavy_soul_05", 99, 6.0f, 100.0f },
    { 120, L"male_rod_attack_hold_light_03_soul_01", 5, 4.0f, 100.0f },
    { 120, L"male_rod_attack_light_soul_05", 99, 6.0f, 100.0f },
    { 120, L"male_rod_attack_heavy_soul_03", 1, 6.0f, 100.0f },
    { 120, L"male_rod_origin_attack_light_01", 1, 6.0f, 100.0f },
    { 120, L"male_rod_switch_attack_light_01", 1, 6.0f, 100.0f },
    { 120, L"male_rod_origin_attack_hold_light_01", 1, 6.0f, 100.0f },
    { 120, L"male_rod_origin_attack_hold_light_02", 1, 6.0f, 100.0f },
    { 120, L"male_rod_origin_attack_hold_light_03", 1, 6.0f, 100.0f },
    { 106, L"male_dagger_attack_light_03", 1, 5.0f, 100.0f },
    { 106, L"male_dagger_attack_heavy_03", 1, 5.0f, 100.0f },
    { 106, L"male_dagger_attack_hold_light_soul_02", 6, 8.0f, 100.0f },
    { 106, L"male_dagger_attack_hold_heavy_02", 5, 4.0f, 100.0f },
    { 106, L"male_dagger_flashstep_attack_light_01", 1, 8.0f, 100.0f },
    { 106, L"male_dagger_attack_hold_heavy_01", 6, 6.0f, 100.0f },
    { 106, L"male_dagger_attack_hold_heavy_soul_01", 1, 6.0f, 100.0f },
    { 106, L"male_dagger_attack_hold_heavy_soul_01_2", 1, 6.0f, 100.0f },
    { 106, L"male_dagger_attack_hold_light_soul_02", 6, 9.0f, 100.0f },
    { 106, L"male_dagger_flashjump_attack_soul_01", 1, 5.0f, 100.0f },
    { 122, L"male_fan_attack_light_03", 1, 5.0f, 100.0f },
    { 122, L"male_fan_attack_heavy_03", 1, 5.0f, 100.0f },
    { 122, L"male_fan_attack_hold_light_01", 4, 10.0f, 100.0f },
    { 122, L"male_fan_attack_hold_heavy_01", 4, 10.0f, 100.0f },
    { 122, L"male_fan_attack_light_soul_03", 1, 8.0f, 100.0f },
    { 122, L"male_fan_attack_hold_light_soul_01", 6, 10.0f, 100.0f },
    { 122, L"male_fan_flashstep_attack_light_02", 99, 6.0f, 100.0f },
    { 122, L"male_fan_attack_hold_heavy_soul_01", 1, 10.0f, 100.0f },
    { 122, L"male_fan_attack_light_04", 1, 8.0f, 100.0f },
    { 122, L"male_fan_flashstep_attack_heavy_soul_01_2", 1, 6.0f, 100.0f },
    { 116, L"male_nunchucks_attack_light_03", 1, 5.0f, 100.0f },
    { 116, L"male_nunchucks_attack_hold_light_01", 3, 8.0f, 100.0f },
    { 116, L"male_nunchucks_attack_swing_light_01", 3, 8.0f, 100.0f },
    { 116, L"male_nunchucks_attack_heavy_enhance_01", 5, 5.0f, 100.0f },
    { 116, L"male_nunchucks_attack_hold_light_soul_02", 3, 8.0f, 100.0f },
    { 116, L"male_nunchucks_attack_hold_heavy_01", 99, 7.0f, 100.0f },
    { 116, L"male_nunchucks_attack_hold_light_soul_01", 99, 5.0f, 100.0f },
    { 116, L"male_nunchucks_attack_light_03_soul_01", 1, 5.0f, 100.0f },
    { 118, L"male_twinblades_attack_heavy_03", 1, 6.0f, 100.0f },
    { 118, L"male_twinblades_attack_hold_light_01", 1, 8.0f, 100.0f },
    { 118, L"male_twinblades_attack_hold_heavy_01", 5, 6.0f, 100.0f },
    { 118, L"male_twinblades_attack_hold_heavy_02", 5, 6.0f, 100.0f },
    { 118, L"male_twinblades_attack_light_03_soul", 1, 6.0f, 100.0f },
    { 118, L"male_twinblades_attack_hold_light_01_soul", 1, 8.0f, 100.0f },
    { 118, L"male_twinblades_attack_hold_heavy_01_soul", 99, 8.0f, 100.0f },
    { 118, L"male_twinblades_attack_heavy_04", 1, 6.0f, 100.0f },
    { 118, L"male_twinblades_attack_heavy_06", 1, 6.0f, 100.0f },
    { 118, L"male_twinblades_attack_light_soul_09", 1, 6.0f, 100.0f },
    { 121, L"male_dualhalberd_attack_light_03", 1, 6.0f, 100.0f },
    { 121, L"male_dualhalberd_attack_heavy_03", 1, 6.0f, 100.0f },
    { 121, L"male_dualhalberd_attack_hold_light_01", 1, 8.0f, 100.0f },
    { 121, L"male_dualhalberd_attack_light_08", 1, 6.0f, 100.0f },
    { 121, L"male_dualhalberd_attack_heavy_soul_09", 1, 6.0f, 100.0f },
    { 121, L"male_dualhalberd_attack_hold_light_01_soul_copy", 1, 6.0f, 100.0f },
    { 121, L"male_dualhalberd_attack_light_09", 1, 6.0f, 100.0f },
    { 121, L"male_dualhalberd_attack_heavy_09", 1, 6.0f, 100.0f },
    { 121, L"male_dualhalberd_attack_hold_light_soul_02", 6, 10.0f, 100.0f },
    { 124, L"male_punch_attack_light_03", 1, 5.0f, 100.0f },
    { 124, L"male_punch_attack_heavy_03", 1, 5.0f, 100.0f },
    { 124, L"male_punch_attack_hold_light_01", 11, 7.0f, 100.0f },
    { 124, L"male_punch_attack_hold_light_02", 11, 7.0f, 100.0f },
    { 124, L"male_punch_attack_hold_light_03", 11, 7.0f, 100.0f },
    { 124, L"male_punch_attack_hold_heavy_01", 1, 7.0f, 100.0f },
    { 124, L"male_punch_attack_hold_heavy_02", 1, 7.0f, 100.0f },
    { 124, L"male_punch_attack_hold_heavy_03", 1, 7.0f, 100.0f },
    { 124, L"male_punch_attack_light_soul_03", 1, 5.0f, 100.0f },
    { 124, L"male_punch_attack_hold_heavy_soul_02", 1, 9.0f, 100.0f },
    { 127, L"male_knife_attack_light_03", 1, 5.0f, 100.0f },
    { 127, L"male_knife_attack_heavy_03", 3, 5.0f, 100.0f },
    { 127, L"male_knife_attack_hold_light_01_90", 1, 10.0f, 100.0f },
    { 127, L"male_knife_attack_hold_light_02_90", 6, 10.0f, 180.0f },
    { 127, L"male_knife_attack_hold_heavy_01_90", 1, 10.0f, 100.0f },
    { 127, L"male_knife_attack_hold_light_01_soul_01", 1, 10.0f, 100.0f },
    { 127, L"male_knife_attack_heavy_06", 1, 7.0f, 100.0f },
    { 127, L"male_knife_attack_hold_heavy_soul_01_90", 1, 9.0f, 100.0f },
    { 127, L"male_knife_attack_light_03_soul", 1, 5.0f, 100.0f }
}};

constexpr std::array<Rule40B, 20> kTable3Tail = {{
    { 127, L"male_knife_attack_hold_light_soul_02_01_90", 1, 10.0f, 100.0f },
    { 127, L"male_knife_attack_hold_light_soul_02_02_90", 1, 10.0f, 100.0f },
    { 128, L"male_chainsword_attack_light_03", 1, 7.0f, 100.0f },
    { 128, L"male_chainsword_attack_heavy_03", 1, 7.0f, 100.0f },
    { 128, L"male_chainsword_attack_hold_light_01", 1, 9.0f, 100.0f },
    { 128, L"male_chainsword_attack_hold_light_02", 1, 9.0f, 100.0f },
    { 128, L"male_chainsword_attack_hold_heavy_01", 6, 9.0f, 100.0f },
    { 128, L"male_chainsword_attack_hold_heavy_02", 6, 9.0f, 100.0f },
    { 128, L"male_chainsword_attack_light_09", 1, 7.0f, 100.0f },
    { 128, L"male_chainsword_attack_hold_light_soul_02", 1, 7.0f, 100.0f },
    { 128, L"male_chainsword_attack_hold_heavy_soul_01", 1, 7.0f, 100.0f },
    { 128, L"male_chainsword_attack_hold_heavy_soul_02", 1, 7.0f, 100.0f },
    { 128, L"male_chainsword_attack_light_soul_03", 1, 7.0f, 100.0f },
    { 130, L"male_jiguansan_san_attack_light_03", 1, 7.0f, 100.0f },
    { 130, L"male_jiguansan_san_attack_hold_light_01", 1, 7.0f, 100.0f },
    { 130, L"male_jiguansan_san_attack_hold_heavy_01", 1, 7.0f, 100.0f },
    { 130, L"male_jiguansan_dun_attack_light_02", 1, 7.0f, 100.0f },
    { 130, L"male_jiguansan_dun_attack_hold_light_01", 1, 7.0f, 100.0f },
    { 130, L"male_jiguansan_dun_attack_hold_heavy_01", 1, 7.0f, 100.0f },
    { 130, L"male_jiguansan_fu_attack_light_02", 1, 7.0f, 100.0f }
}};

constexpr std::array<Rule40B, 2> kTable3End = {{
    { 130, L"male_jiguansan_fu_attack_hold_light_01", 1, 7.0f, 100.0f },
    { 130, L"male_jiguansan_fu_attack_hold_heavy_01", 1, 7.0f, 100.0f }
}};

constexpr std::array<Rule56B, 63> kTable4DualZone = {{
    { 101, L"male_sw_attack_hold_light_soul_02", 10.0f, 5.0f, 5.0f, 1, 2, 0 },
    { 101, L"male_sw_attack_light_soul_04_be_execute", 10.0f, 5.0f, 5.0f, 1, 2, 0 },
    { 102, L"male_katana_attack_light_soul_03", 5.0f, 4.0f, 4.0f, 1, 2, 1 },
    { 102, L"male_katana_attack_hold_light_soul_02", 10.0f, 4.0f, 4.0f, 1, 2, 1 },
    { 102, L"male_katana_attack_hold_heavy_soul_02", 10.0f, 4.0f, 4.0f, 1, 2, 1 },
    { 103, L"male_blade_attack_heavy_07", 6.0f, -1.0f, -1.0f, 1, 1, 1 },
    { 103, L"female_blade_attack_heavy_07", 6.0f, -1.0f, -1.0f, 1, 1, 1 },
    { 103, L"male_blade_attack_heavy_07_3", 6.0f, -1.0f, -1.0f, 1, 1, 1 },
    { 103, L"male_blade_attack_heavy_07_2", 6.0f, -1.0f, -1.0f, 1, 1, 1 },
    { 103, L"male_blade_attack_heavy_08", 6.0f, -1.0f, -1.0f, 1, 1, 1 },
    { 103, L"male_blade_attack_heavy_08_2", 6.0f, -1.0f, -1.0f, 1, 1, 1 },
    { 103, L"male_blade_attack_heavy_08_3", 6.0f, -1.0f, -1.0f, 1, 1, 1 },
    { 103, L"male_blade_attack_light_07", 5.0f, -1.0f, -1.0f, 1, 1, 1 },
    { 103, L"female_blade_attack_light_07", 5.0f, -1.0f, -1.0f, 1, 1, 1 },
    { 103, L"male_blade_attack_light_05", 5.0f, -1.0f, -1.0f, 1, 1, 1 },
    { 103, L"female_blade_attack_light_05", 5.0f, -1.0f, -1.0f, 1, 1, 1 },
    { 103, L"male_blade_attack_heavy_05_2", 10.0f, 5.0f, 6.0f, 3, 1, 0 },
    { 103, L"male_blade_attack_heavy_05_3", 10.0f, 5.0f, 5.0f, 3, 1, 0 },
    { 103, L"female_blade_attack_heavy_copy_06", 5.0f, 4.0f, 4.0f, 2, 1, 1 },
    { 103, L"female_blade_attack_hold_light_copy_02", 5.0f, 4.0f, 4.0f, 1, 2, 1 },
    { 103, L"female_blade_attack_hold_light_soul_03_1", 10.0f, 6.0f, 6.0f, 1, 1, 0 },
    { 103, L"female_blade_attack_hold_light_soul_03_2", 10.0f, 6.0f, 6.0f, 1, 1, 0 },
    { 103, L"female_blade_attack_hold_light_soul_03_3", 10.0f, 6.0f, 6.0f, 1, 1, 0 },
    { 103, L"female_blade_attack_hold_light_soul_03_4", 10.0f, 6.0f, 6.0f, 1, 1, 0 },
    { 103, L"male_blade_attack_heavy_soul_03", 6.0f, 4.0f, 4.0f, 1, 2, 1 },
    { 119, L"male_saber_attack_light_07", 6.0f, -1.0f, -1.0f, 1, 1, 1 },
    { 119, L"female_saber_attack_light_07", 6.0f, -1.0f, -1.0f, 1, 1, 1 },
    { 119, L"male_saber_attack_hold_light_soul_03", 6.0f, -1.0f, -1.0f, 1, 1, 1 },
    { 119, L"female_saber_attack_light_05", 5.0f, -1.0f, -1.0f, 1, 1, 1 },
    { 105, L"male_spear_attack_light_soul_05", 8.0f, -1.0f, -1.0f, 1, 1, 1 },
    { 105, L"male_spear_attack_hold_heavy_03_soul", 8.0f, -1.0f, -1.0f, 1, 1, 1 },
    { 120, L"male_rod_attack_heavy_05", 6.0f, -1.0f, -1.0f, 4, 4, 1 },
    { 120, L"male_rod_attack_heavy_soul_05_01", 9.0f, 4.0f, 4.0f, 1, 2, 1 },
    { 120, L"male_rod_attack_heavy_soul_05_copy", 9.0f, 4.0f, 4.0f, 1, 2, 1 },
    { 106, L"male_dagger_attack_hold_light_01", 7.0f, -1.0f, -1.0f, 5, 5, 1 },
    { 116, L"male_nunchucks_attack_hold_heavy_01_soul_01", 10.0f, 4.0f, 4.0f, 1, 2, 1 },
    { 116, L"male_nunchucks_attack_hold_heavy_02_soul_01", 10.0f, 4.0f, 4.0f, 1, 2, 1 },
    { 116, L"male_nunchucks_attack_heavy_soul_01", 10.0f, 4.0f, 4.0f, 1, 2, 1 },
    { 116, L"male_nunchucks_attack_hold_heavy_02", 6.0f, -1.0f, -1.0f, 6, 6, 1 },
    { 116, L"male_nunchucks_attack_heavy_03", 6.0f, -1.0f, -1.0f, 1, 1, 1 },
    { 118, L"male_twinblades_attack_light_03", 6.0f, -1.0f, -1.0f, 1, 1, 1 },
    { 118, L"female_twinblades_attack_hold_light_01", 7.0f, -1.0f, -1.0f, 8, 8, 1 },
    { 121, L"male_dualhalberd_attack_heavy_02", 6.0f, -1.0f, -1.0f, 1, 1, 1 },
    { 121, L"male_dualhalberd_attack_hold_light_02_soul_copy", 6.0f, 4.0f, 4.0f, 1, 2, 1 },
    { 121, L"male_dualhalberd_attack_hold_light_soul_execute_02", 8.0f, 4.0f, 4.0f, 1, 2, 1 },
    { 121, L"male_dualhalberd_attack_light_09_pre", 6.0f, -1.0f, -1.0f, 1, 1, 1 },
    { 122, L"male_fan_attack_light_02", 6.0f, -1.0f, -1.0f, 1, 1, 1 },
    { 122, L"male_fan_sprint_attack_heavy_soul_01_charge", 8.0f, 5.0f, 5.0f, 1, 2, 1 },
    { 122, L"male_fan_flashstep_attack_light_02_pre", 6.0f, -1.0f, -1.0f, 1, 1, 1 },
    { 123, L"male_hengdao_attack_heavy_soul_04", 8.0f, 5.0f, 5.0f, 1, 2, 1 },
    { 123, L"male_hengdao_crouch_attack_heavy_soul_01_1", 8.0f, 5.0f, 5.0f, 1, 2, 1 },
    { 124, L"male_punch_attack_hold_light_soul_03", 6.0f, 5.0f, 5.0f, 1, 2, 1 },
    { 101, L"male_sw_attack_light_soul_04_recover", 8.0f, -1.0f, -1.0f, 6, 6, 1 },
    { 102, L"male_katana_attack_light_05", 6.0f, -1.0f, -1.0f, 1, 1, 1 },
    { 103, L"female_blade_attack_heavy_copy_05_2", 6.0f, -1.0f, -1.0f, 3, 3, 1 },
    { 105, L"male_spear_attack_hold_light_01", 6.0f, -1.0f, -1.0f, 1, 1, 1 },
    { 106, L"male_dagger_jump_down_to_land_01", 6.0f, -1.0f, -1.0f, 1, 1, 1 },
    { 119, L"male_saber_attack_light_05", 6.0f, -1.0f, -1.0f, 1, 1, 1 },
    { 120, L"male_rod_attack_heavy_05_copy", 8.0f, -1.0f, -1.0f, 1, 1, 1 },
    { 120, L"male_rod_attack_hold_light_02", 6.0f, -1.0f, -1.0f, 1, 1, 1 },
    { 122, L"male_fan_attack_light_01", 6.0f, -1.0f, -1.0f, 1, 1, 1 },
    { 122, L"male_fan_sprint_attack_light_01", 7.0f, -1.0f, -1.0f, 4, 4, 1 },
    { 122, L"male_fan_flashstep_attack_light_soul_01", 8.0f, -1.0f, -1.0f, 1, 1, 1 }
}};

constexpr std::array<ChargeRule16B, 16> kTable7ChargeProgress = {{
    { 116, L"male_nunchucks_attack_heavy_01_charge" },
    { 116, L"male_nunchucks_attack_heavy_02_charge" },
    { 116, L"male_nunchucks_attack_heavy_03_charge" },
    { 116, L"male_nunchucks_run_attack_heavy_01_charge" },
    { 116, L"male_nunchucks_sprint_attack_heavy_soul_01_charge" },
    { 116, L"male_nunchucks_attack_heavy_soul_01_charge" },
    { 116, L"male_nunchucks_attack_heavy_soul_02_charge" },
    { 116, L"male_nunchucks_attack_heavy_soul_03_charge" },
    { 116, L"male_nunchucks_run_attack_heavy_soul_01_charge" },
    { 102, L"male_katana_attack_light_charge_soul_01" },
    { 102, L"male_katana_attack_heavy_charge_soul_01" },
    { 102, L"male_katana_sprint_attack_light_charge_soul_01" },
    { 102, L"male_katana_sprint_attack_heavy_charge_soul_01" },
    { 102, L"katana_run_attack_light_charge_soul_01" },
    { 102, L"katana_run_attack_heavy_charge_soul_01" },
    { 116, L"male_nunchucks_sprint_attack_heavy_01_charge" }
}};

constexpr std::array<HeroRule32B, 48> kTable6HeroSkills = {{
    { L"guqinghan_attack_02_90", 8.0f, 0, 1060 },
    { L"guqinghan_attack_02_slide", 8.0f, 0, 1060 },
    { L"guqinghan_attack_02_90_pre", 8.0f, 0, 1060 },
    { L"guqinghan_attack_01_branch_02", 8.0f, 0, 1060 },
    { L"guqinghan_attack_03_90_pre", 8.0f, 0, 1060 },
    { L"guqinghan_uniqueskill_01_branch_02_01_90", 8.0f, 0, 1060 },
    { L"guqinghan_jump_attack_02_90_pre", 8.0f, 0, 1060 },
    { L"guqinghan_uniqueskill_01_extend_01", 8.0f, 0, 1060 },
    { L"hadi_fly_attack_hold_03_90", 6.0f, 0, 400 },
    { L"hadi_fly_attack_hold_03_90_branch_01", 6.0f, 0, 400 },
    { L"blindswordswoman_attack_04_copy_01", 5.0f, 110, 1060 },
    { L"blindswordswoman_attack_04", 5.0f, 110, 1060 },
    { L"shenmiao_attack_01_branch_02_extend_02_90", 8.0f, 0, 1060 },
    { L"spiritsman_attack_01_counter_01_copy_03", 4.0f, 0, 1060 },
    { L"spiritsman_dodge_front_double_01", 4.0f, 0, 1500 },
    { L"spiritsman_dodge_front_double_02", 4.0f, 0, 1600 },
    { L"spiritsman_dodge_front_double_01_copy_02", 4.0f, 100, 1500 },
    { L"spiritsman_dodge_front_double_02_copy_01", 4.0f, 0, 1600 },
    { L"spiritsman_attack_02_counter_03_copy_03", 4.0f, 0, 1060 },
    { L"wuchen_uniqueskill_02_attack_01", 10.0f, 200, 0 },
    { L"takeda_attack_01_branch_01", 6.0f, 0, 1600 },
    { L"takeda_jump_attack_01_branch_01", 6.0f, 0, 1600 },
    { L"takeda_attack_01_branch_02", 5.99f, 0, 1600 },
    { L"takeda_jump_attack_01_branch_02", 5.99f, 0, 1600 },
    { L"takeda_uniqueskill_01_attack", 7.99f, 0, 0 },
    { L"desertassassin_uniqueskill_extend_attack_01_copy_01", 6.99f, 0, 1200 },
    { L"cuisanniang_uniqueskill_03_attack_01", 9.99f, 50, 1200 },
    { L"cuisanniang_uniqueskill_03_attack_01_copy_01", 9.99f, 50, 1200 },
    { L"cuisanniang_uniqueskill_03_jump_attack_01", 9.99f, 50, 1200 },
    { L"cuisanniang_uniqueskill_03_jump_attack_01_copy_01", 9.99f, 50, 1200 },
    { L"huwei_attack_01", 5.99f, 100, 700 },
    { L"huwei_jump_attack_01", 5.99f, 100, 700 },
    { L"huwei_tigerleap_attack_01", 5.99f, 0, 700 },
    { L"huwei_uniqueskill_extend_05_pre", 9.99f, 0, 700 },
    { L"huwei_tigerleap_attack_hold_01", 9.99f, 0, 700 },
    { L"huwei_attack_01_branch_01_pre", 9.99f, 100, 700 },
    { L"huwei_jump_attack_02_branch_01", 9.99f, 100, 700 },
    { L"yulinglong_uniqueskill_01", 5.99f, 300, 1700 },
    { L"yulinglong_uniqueskill_02", 5.99f, 300, 1700 },
    { L"weiqing_jump_attack_03_copy_01", 12.99f, 0, 1060 },
    { L"weiqing_attack_03_90", 12.99f, 0, 1060 },
    { L"yexiu_extend_attack_01_branch_01", 7.99f, 100, 1500 },
    { L"yexiu_san_mao_hold_attack_04_1", 7.99f, 50, 1500 },
    { L"wanjun_realbody_uniqueskill_attack_03", 7.99f, 130, 1500 },
    { L"wanjun_realbody_uniqueskill_jump_attack_03", 7.99f, 130, 1500 },
    { L"wuzhen_attack_01_branch_01", 7.99f, 150, 1800 },
    { L"wuzhen_jump_attack_01_branch_01", 7.99f, 150, 1800 },
    { L"zhangqiling_attack_01_branch_01", 14.99f, 0, 1800 }
}};

} // namespace CombatTables

// ============================================================================
// 5. DRIVER / CR3 PHYSICAL-MEMORY & INPUT BRIDGE
// ============================================================================
// NOTE: Export names and RVAs below are verified from bfdrv_architecture_en.md,
// but their exact parameter lists are pending capstone disassembly of
// embedded_pe_0.bin (RVAs 0x1d70..0xa6f0).
class MemoryBridge {
public:
    enum class BackendMode {
        None,
        BFDrvDynamicDll,
        Cr3PhysicalStub
    };

    DWORD                 pid             = 0;
    std::wstring          proc_name       = L"None";
    std::wstring          mod_name        = L"None";
    uintptr_t             game_mod_base   = 0;
    uint64_t              target_cr3      = 0;
    BackendMode           backend         = BackendMode::None;
    bool                  has_license_env = false;
    std::atomic<uint64_t> read_failures{ 0 };
    std::atomic<uint64_t> read_successes{ 0 };

    // Runtime-resolved BFDrv_Dynamic.dll exports (pending capstone prologue verification)
    using FnB_InitDrv                      = int(__fastcall*)();
    using FnB_GetInitResult                = int(__fastcall*)();
    using FnB_AttachProcess                = bool(__fastcall*)(DWORD pid);
    using FnB_GetProcessRealCr3            = uint64_t(__fastcall*)(DWORD pid);
    using FnB_GetModuleBaseAddressNoAttach = uintptr_t(__fastcall*)(DWORD pid, const wchar_t* mod);
    using FnB_ReadMemory                   = bool(__fastcall*)(DWORD pid, uintptr_t addr, void* buf, size_t size);
    using FnB_ReadPhyMemoryDirect          = bool(__fastcall*)(uint64_t phys_addr, void* buf, size_t size);
    using FnB_KeyCtl                       = void(__fastcall*)(uint32_t vk_code, uint32_t state);
    using FnB_MouseMove                    = void(__fastcall*)(int32_t dx, int32_t dy, uint32_t flags);

    HMODULE                          h_bfdrv          = nullptr;
    FnB_InitDrv                      pB_InitDrv       = nullptr;
    FnB_GetInitResult                pB_GetInitResult = nullptr;
    FnB_AttachProcess                pB_Attach        = nullptr;
    FnB_GetProcessRealCr3            pB_GetRealCr3    = nullptr;
    FnB_GetModuleBaseAddressNoAttach pB_GetModBase    = nullptr;
    FnB_ReadMemory                   pB_ReadMemory    = nullptr;
    FnB_ReadPhyMemoryDirect          pB_ReadPhyDirect = nullptr;
    FnB_KeyCtl                       pB_KeyCtl        = nullptr;
    FnB_MouseMove                    pB_MouseMove     = nullptr;

    bool IsDriverActive() const {
        return backend == BackendMode::BFDrvDynamicDll;
    }

    bool InitializeBackend() {
        wchar_t lic_buf[256]{};
        has_license_env = (GetEnvironmentVariableW(L"BFDRV_LICENSE", lic_buf, 256) > 0);

        std::wstring dll_path = IniConfig::GetExeDirectory() + L"\\BFDrv_Dynamic.dll";
        h_bfdrv = LoadLibraryW(dll_path.c_str());
        if (!h_bfdrv) {
            h_bfdrv = LoadLibraryW(L"BFDrv_Dynamic.dll");
        }

        if (h_bfdrv) {
            pB_InitDrv       = reinterpret_cast<FnB_InitDrv>(GetProcAddress(h_bfdrv, "B_InitDrv"));
            pB_GetInitResult = reinterpret_cast<FnB_GetInitResult>(GetProcAddress(h_bfdrv, "B_GetInitResult"));
            pB_Attach        = reinterpret_cast<FnB_AttachProcess>(GetProcAddress(h_bfdrv, "B_AttachProcess"));
            pB_GetRealCr3    = reinterpret_cast<FnB_GetProcessRealCr3>(GetProcAddress(h_bfdrv, "B_GetProcessRealCr3"));
            pB_GetModBase    = reinterpret_cast<FnB_GetModuleBaseAddressNoAttach>(GetProcAddress(h_bfdrv, "B_GetModuleBaseAddressNoAttach"));
            pB_ReadMemory    = reinterpret_cast<FnB_ReadMemory>(GetProcAddress(h_bfdrv, "B_ReadMemory"));
            pB_ReadPhyDirect = reinterpret_cast<FnB_ReadPhyMemoryDirect>(GetProcAddress(h_bfdrv, "B_ReadPhyMemoryDirect"));
            pB_KeyCtl        = reinterpret_cast<FnB_KeyCtl>(GetProcAddress(h_bfdrv, "B_KeyCtl"));
            pB_MouseMove     = reinterpret_cast<FnB_MouseMove>(GetProcAddress(h_bfdrv, "B_MouseMove"));

            if (pB_InitDrv && pB_ReadMemory) {
                int init_rc = pB_InitDrv();
                int res_rc  = pB_GetInitResult ? pB_GetInitResult() : init_rc;
                if (init_rc != 0 || res_rc != 0) {
                    backend = BackendMode::BFDrvDynamicDll;
                    return true;
                }
            }
        }

        backend = BackendMode::Cr3PhysicalStub;
        return false;
    }

    void DispatchKey(uint16_t vk, bool down) const {
        if (IsDriverActive() && pB_KeyCtl) {
            pB_KeyCtl(static_cast<uint32_t>(vk), down ? 1u : 0u);
            return;
        }
        INPUT in{};
        in.type       = INPUT_KEYBOARD;
        in.ki.wVk     = vk;
        in.ki.wScan   = static_cast<WORD>(MapVirtualKeyW(vk, MAPVK_VK_TO_VSC));
        in.ki.dwFlags = KEYEVENTF_SCANCODE | (down ? 0 : KEYEVENTF_KEYUP);
        SendInput(1, &in, sizeof(INPUT));
    }

    void DispatchMouseButton(uint16_t vk, bool down) const {
        if (IsDriverActive() && pB_MouseMove) {
            uint32_t btn_flag = 0;
            if (vk == VK_LBUTTON)      btn_flag = down ? 1u : 2u;
            else if (vk == VK_RBUTTON) btn_flag = down ? 4u : 8u;
            if (btn_flag != 0) {
                pB_MouseMove(0, 0, btn_flag);
                return;
            }
        }
        INPUT in{};
        in.type = INPUT_MOUSE;
        if (vk == VK_LBUTTON)      in.mi.dwFlags = down ? MOUSEEVENTF_LEFTDOWN  : MOUSEEVENTF_LEFTUP;
        else if (vk == VK_RBUTTON) in.mi.dwFlags = down ? MOUSEEVENTF_RIGHTDOWN : MOUSEEVENTF_RIGHTUP;
        SendInput(1, &in, sizeof(INPUT));
    }

    static bool FindTargetProcess(DWORD& out_pid, std::wstring& out_name) {
        HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        if (snap == INVALID_HANDLE_VALUE) return false;

        PROCESSENTRY32W pe{};
        pe.dwSize = sizeof(pe);
        bool found = false;

        if (Process32FirstW(snap, &pe)) {
            do {
                if (_wcsicmp(pe.szExeFile, L"NarakaBladepoint.exe") == 0 ||
                    _wcsicmp(pe.szExeFile, L"NarakaBladepointSteam.exe") == 0) {
                    out_pid  = pe.th32ProcessID;
                    out_name = pe.szExeFile;
                    found    = true;
                    break;
                }
            } while (Process32NextW(snap, &pe));
        }
        CloseHandle(snap);
        return found;
    }

    static uintptr_t FindModuleToolhelp(DWORD target_pid, const wchar_t* module_name) {
        HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, target_pid);
        if (snap == INVALID_HANDLE_VALUE) return 0;

        MODULEENTRY32W me{};
        me.dwSize = sizeof(me);
        uintptr_t base = 0;

        if (Module32FirstW(snap, &me)) {
            do {
                if (_wcsicmp(me.szModule, module_name) == 0) {
                    base = reinterpret_cast<uintptr_t>(me.modBaseAddr);
                    break;
                }
            } while (Module32NextW(snap, &me));
        }
        CloseHandle(snap);
        return base;
    }

    bool RefreshTarget() {
        DWORD found_pid = 0;
        std::wstring found_name;
        if (!FindTargetProcess(found_pid, found_name)) {
            pid           = 0;
            proc_name     = L"Waiting for Naraka...";
            mod_name      = L"None";
            game_mod_base = 0;
            target_cr3    = 0;
            return false;
        }

        if (found_pid != pid) {
            pid           = found_pid;
            proc_name     = found_name;
            game_mod_base = 0;
            target_cr3    = 0;

            if (backend == BackendMode::BFDrvDynamicDll) {
                if (pB_Attach) pB_Attach(pid);
                if (pB_GetRealCr3) target_cr3 = pB_GetRealCr3(pid);
            }
        }

        if (game_mod_base == 0) {
            constexpr std::array<const wchar_t*, 2> kTargetModules = {
                L"GameAssembly_Super.dll",
                L"GameAssembly_Super_IBT.dll"
            };
            for (const wchar_t* candidate : kTargetModules) {
                uintptr_t base = 0;
                if (backend == BackendMode::BFDrvDynamicDll && pB_GetModBase) {
                    base = pB_GetModBase(pid, candidate);
                }
                if (!base) {
                    base = FindModuleToolhelp(pid, candidate);
                }
                if (base) {
                    game_mod_base = base;
                    mod_name      = candidate;
                    break;
                }
            }
        }

        return (pid != 0 && game_mod_base != 0);
    }

    bool ReadPhysicalRaw(uint64_t phys_addr, void* out_buf, size_t size) const {
        if (!phys_addr || !out_buf || size == 0) return false;
        if (backend == BackendMode::BFDrvDynamicDll && pB_ReadPhyDirect) {
            return pB_ReadPhyDirect(phys_addr, out_buf, size);
        }
        std::memset(out_buf, 0, size);
        return false;
    }

    uint64_t TranslateVirtualToPhysical(uint64_t cr3, uintptr_t vaddr) const {
        if (!cr3 || !vaddr) return 0;

        const uint64_t pml4_base = cr3 & 0x000FFFFFFFFFF000ULL;
        const uint64_t pml4_idx  = (vaddr >> 39) & 0x1FFULL;
        const uint64_t pdpt_idx  = (vaddr >> 30) & 0x1FFULL;
        const uint64_t pd_idx    = (vaddr >> 21) & 0x1FFULL;
        const uint64_t pt_idx    = (vaddr >> 12) & 0x1FFULL;
        const uint64_t offset    = vaddr & 0xFFFULL;

        uint64_t pml4e = 0;
        if (!ReadPhysicalRaw(pml4_base + pml4_idx * 8, &pml4e, sizeof(pml4e)) || !(pml4e & 1ULL))
            return 0;

        uint64_t pdpte = 0;
        if (!ReadPhysicalRaw((pml4e & 0x000FFFFFFFFFF000ULL) + pdpt_idx * 8, &pdpte, sizeof(pdpte)) || !(pdpte & 1ULL))
            return 0;
        if (pdpte & (1ULL << 7))
            return (pdpte & 0x000FFFFFC0000000ULL) + (vaddr & 0x3FFFFFFFULL);

        uint64_t pde = 0;
        if (!ReadPhysicalRaw((pdpte & 0x000FFFFFFFFFF000ULL) + pd_idx * 8, &pde, sizeof(pde)) || !(pde & 1ULL))
            return 0;
        if (pde & (1ULL << 7))
            return (pde & 0x000FFFFFFFE00000ULL) + (vaddr & 0x1FFFFFULL);

        uint64_t pte = 0;
        if (!ReadPhysicalRaw((pde & 0x000FFFFFFFFFF000ULL) + pt_idx * 8, &pte, sizeof(pte)) || !(pte & 1ULL))
            return 0;

        return (pte & 0x000FFFFFFFFFF000ULL) + offset;
    }

    bool ReadVirtualRaw(uintptr_t vaddr, void* out_buf, size_t size) {
        if (!pid || !vaddr || !out_buf || size == 0) {
            read_failures.fetch_add(1, std::memory_order_relaxed);
            return false;
        }

        if (backend == BackendMode::BFDrvDynamicDll && pB_ReadMemory) {
            if (pB_ReadMemory(pid, vaddr, out_buf, size)) {
                read_successes.fetch_add(1, std::memory_order_relaxed);
                return true;
            }
        }

        if (target_cr3 != 0) {
            uint8_t* dst = static_cast<uint8_t*>(out_buf);
            size_t remaining = size;
            uintptr_t curr_va = vaddr;

            while (remaining > 0) {
                uint64_t pa = TranslateVirtualToPhysical(target_cr3, curr_va);
                if (!pa) {
                    read_failures.fetch_add(1, std::memory_order_relaxed);
                    return false;
                }
                size_t page_rem = 0x1000ULL - (curr_va & 0xFFFULL);
                size_t chunk    = (remaining < page_rem) ? remaining : page_rem;
                if (!ReadPhysicalRaw(pa, dst, chunk)) {
                    read_failures.fetch_add(1, std::memory_order_relaxed);
                    return false;
                }
                dst       += chunk;
                curr_va   += chunk;
                remaining -= chunk;
            }
            read_successes.fetch_add(1, std::memory_order_relaxed);
            return true;
        }

        read_failures.fetch_add(1, std::memory_order_relaxed);
        return false;
    }

    template <typename T>
    T Read(uintptr_t addr) {
        T val{};
        ReadVirtualRaw(addr, &val, sizeof(T));
        return val;
    }

    std::wstring ReadIl2CppString(uintptr_t il2cpp_str_ptr) {
        if (!il2cpp_str_ptr) return {};
        int32_t len = Read<int32_t>(il2cpp_str_ptr + 0x10);
        if (len <= 0 || len > 128) return {};
        std::wstring result(static_cast<size_t>(len), L'\0');
        if (!ReadVirtualRaw(il2cpp_str_ptr + 0x14, result.data(), static_cast<size_t>(len) * sizeof(wchar_t))) {
            return {};
        }
        return result;
    }

    const wchar_t* BackendName() const {
        switch (backend) {
            case BackendMode::BFDrvDynamicDll: return L"BFDrv_Dynamic.dll (Driver Input/Mem)";
            case BackendMode::Cr3PhysicalStub: return L"CR3-PhysStub (SendInput Fallback)";
            default:                           return L"Uninitialized";
        }
    }

    void Shutdown() {
        if (h_bfdrv) {
            FreeLibrary(h_bfdrv);
            h_bfdrv = nullptr;
        }
    }
};

// ============================================================================
// 6. EXACT 6-STEP COMBAT & AUTO-PARRY EVALUATION ENGINE (README_LOGIC_EN.md)
// ============================================================================
namespace CombatEngine {

inline float Wrap180(float deg) {
    while (deg > 180.0f)  deg -= 360.0f;
    while (deg < -180.0f) deg += 360.0f;
    return deg;
}

inline float QuatToYawDeg(const Quat& q) {
    float siny_cosp = 2.0f * (q.w * q.y + q.x * q.z);
    float cosy_cosp = 1.0f - 2.0f * (q.y * q.y + q.z * q.z);
    return std::atan2(siny_cosp, cosy_cosp) * Constants::RAD_TO_DEG;
}

inline float ComputeYawDiffDeg(const EntitySnapshot& enemy, const EntitySnapshot& local) {
    float dx = local.pos.x - enemy.pos.x;
    float dy = local.pos.z - enemy.pos.z;
    float target_yaw_deg = std::atan2(dy, dx) * Constants::RAD_TO_DEG;
    float enemy_yaw_deg  = QuatToYawDeg(enemy.rot);
    return std::fabs(Wrap180(target_yaw_deg - enemy_yaw_deg));
}

inline float GetDynamicFallbackAngleDeg(float distance_m) {
    return (distance_m <= Constants::FALLBACK_SPLIT_DIST_M)
        ? Constants::FALLBACK_ANGLE_CLOSE_DEG
        : Constants::FALLBACK_ANGLE_FAR_DEG;
}

bool MatchHardcodedSpecialMove(
    const EntitySnapshot& enemy,
    float distance_m,
    float height_delta_m,
    float fallback_angle_deg,
    CombatDecision& out)
{
    const std::wstring_view anim = enemy.anim;
    const uint8_t wid = enemy.weapon_id;

    if (wid == WEAPON_LONGSWORD &&
        (anim == L"male_sw_attack_hold_light_01" || anim == L"male_sw_attack_hold_light_02")) {
        if (distance_m <= 8.0f) {
            out = { true, false, 1, 10.0f, fallback_angle_deg, 0, 420, L"Special:LongswordLightFocus" };
            return true;
        }
        return false;
    }

    if (wid == WEAPON_LONGSWORD &&
        (anim == L"male_sw_attack_hold_heavy_01" || anim == L"male_sw_attack_hold_heavy_02")) {
        if (distance_m <= 4.0f) {
            out = { true, false, 1, 4.0f, fallback_angle_deg, 0, 420, L"Special:LongswordHeavyFocus" };
            return true;
        }
        return false;
    }

    if (wid == WEAPON_LONGSWORD && anim == L"male_sw_jump_attack_heavy_soul_01_pre") {
        if (height_delta_m <= 3.2f && distance_m <= 5.0f) {
            out = { true, false, 1, 5.0f, fallback_angle_deg, 0, 420, L"Special:LongswordJumpSouljade" };
            return true;
        }
        return false;
    }

    if (wid == WEAPON_SPEAR && anim == L"male_spear_attack_hold_light_02") {
        if (distance_m <= 3.0f) {
            out = { true, false, 1, 7.0f, fallback_angle_deg, 0, 420, L"Special:SpearLightFocus02" };
            return true;
        }
        return false;
    }

    if (wid == WEAPON_SPEAR &&
        (anim == L"male_spear_attack_hold_light_03" || anim == L"male_spear_attack_hold_heavy_03")) {
        if (distance_m <= 5.0f) {
            out = { true, false, 1, 10.0f, fallback_angle_deg, 0, 420, L"Special:SpearFocus03" };
            return true;
        }
        return false;
    }

    if (wid == WEAPON_STAFF && anim == L"male_rod_attack_hold_light_01") {
        if (distance_m <= 6.0f) {
            out = { true, false, 1, 6.0f, fallback_angle_deg, 0, 420, L"Special:StaffLightFocus01" };
            return true;
        }
        return false;
    }

    if (wid == WEAPON_STAFF && anim == L"male_rod_attack_hold_light_03") {
        if (distance_m <= 5.0f) {
            out = { true, false, 1, 10.0f, fallback_angle_deg, 0, 420, L"Special:StaffLightFocus03" };
            return true;
        }
        return false;
    }

    if (wid == WEAPON_DUAL_HALBERDS &&
        (anim == L"male_dualhalberd_attack_hold_heavy_01" || anim == L"male_dualhalberd_attack_hold_heavy_02")) {
        if (distance_m <= 5.0f) {
            out = { true, false, 1, 8.0f, fallback_angle_deg, 0, 420, L"Special:DualHalberdHeavyFocus" };
            return true;
        }
        return false;
    }

    if (anim == L"male_unarmed_sprint_downhill_in_soul_01" ||
        anim == L"male_unarmed_sprint_downhill_soul_01") {
        if (distance_m <= 5.0f) {
            out = { true, false, 1, 5.0f, fallback_angle_deg, 0, 420, L"Special:UnarmedDownhillSouljade" };
            return true;
        }
        return false;
    }

    if (anim == L"male_hero_hadi_fly_attack_hold_03_90" ||
        anim == L"male_hero_hadi_fly_attack_hold_03_90_branch_01") {
        if (distance_m <= 10.0f) {
            out = { true, false, 1, 10.0f, fallback_angle_deg, 0, 400, L"Special:HadiFlyFocus" };
            return true;
        }
        return false;
    }

    if (anim == L"male_hero_monk_attack_01_copy_01") {
        if (distance_m <= 6.0f) {
            out = { true, false, 1, 6.0f, fallback_angle_deg, 0, 420, L"Special:MonkAttackCopy" };
            return true;
        }
        return false;
    }

    return false;
}

template <size_t N>
const Rule40B* SearchTable3Slice(const std::array<Rule40B, N>& slice, uint8_t wid, std::wstring_view anim) {
    for (const auto& r : slice) {
        if (r.weapon_id == wid && r.anim == anim) return &r;
    }
    return nullptr;
}

CombatDecision EvaluateEnemyThreat(const EntitySnapshot& enemy, const EntitySnapshot& local) {
    CombatDecision decision{};
    if (enemy.anim.empty()) return decision;

    const float distance_m     = enemy.pos.HorizontalDist(local.pos);
    const float height_delta_m = std::fabs(enemy.pos.y - local.pos.y);

    // Step 1: Angle & Facing Filter + Dynamic Fallback Cone
    const float yaw_diff_deg       = ComputeYawDiffDeg(enemy, local);
    const float fallback_angle_deg = GetDynamicFallbackAngleDeg(distance_m);

    // Step 2: Table 3 — Primary Weapon Rules
    const Rule40B* t3_match = SearchTable3Slice(CombatTables::kTable3Primary, enemy.weapon_id, enemy.anim);
    if (!t3_match) t3_match = SearchTable3Slice(CombatTables::kTable3Secondary, enemy.weapon_id, enemy.anim);
    if (!t3_match) t3_match = SearchTable3Slice(CombatTables::kTable3Tail, enemy.weapon_id, enemy.anim);
    if (!t3_match) t3_match = SearchTable3Slice(CombatTables::kTable3End, enemy.weapon_id, enemy.anim);

    if (t3_match) {
        if (distance_m <= t3_match->max_range_m && yaw_diff_deg <= t3_match->max_angle_deg) {
            decision.matched       = true;
            decision.action_mode   = t3_match->action_mode;
            decision.max_range_m   = t3_match->max_range_m;
            decision.max_angle_deg = t3_match->max_angle_deg;
            decision.rule_source   = L"T3[m=" + std::to_wstring(t3_match->action_mode) + L"]:" + enemy.anim;
            return decision;
        }
        return decision;
    }

    // Step 3: 17 Hardcoded Special Moves
    if (yaw_diff_deg <= fallback_angle_deg) {
        if (MatchHardcodedSpecialMove(enemy, distance_m, height_delta_m, fallback_angle_deg, decision)) {
            return decision;
        }
    }

    // Step 4: Table 4 — Distance-Tiered Dual-Zone Rules
    for (const auto& r4 : CombatTables::kTable4DualZone) {
        if (r4.weapon_id == enemy.weapon_id && r4.anim == enemy.anim) {
            if (distance_m < r4.max_range_m && yaw_diff_deg <= Constants::FALLBACK_ANGLE_FAR_DEG) {
                uint32_t resolved_mode = r4.close_mode;
                if (r4.close_split_dist_m >= 0.0f) {
                    bool crossed = (r4.split_flag != 0)
                        ? (distance_m > r4.close_split_dist_m)
                        : (distance_m >= r4.close_split_dist_m);
                    if (crossed && distance_m > r4.far_split_dist_m) {
                        resolved_mode = r4.far_mode;
                    }
                }
                decision.matched       = true;
                decision.action_mode   = resolved_mode;
                decision.max_range_m   = r4.max_range_m;
                decision.max_angle_deg = Constants::FALLBACK_ANGLE_FAR_DEG;
                decision.rule_source   = L"T4[m=" + std::to_wstring(resolved_mode) + L"]:" + enemy.anim;
                return decision;
            }
            return decision;
        }
    }

    // Step 5: Table 7 — Charge-Progress Rules (Nunchucks & Katana)
    for (const auto& r7 : CombatTables::kTable7ChargeProgress) {
        if (r7.weapon_id == enemy.weapon_id && r7.anim == enemy.anim) {
            float allowed_range_m = 0.0f;
            if (enemy.anim_time >= Constants::T7_WIN1_MIN && enemy.anim_time <= Constants::T7_WIN1_MAX) {
                allowed_range_m = Constants::T7_WIN1_RANGE_M; // 9.5m
            } else if (enemy.anim_time >= Constants::T7_WIN2_MIN && enemy.anim_time <= Constants::T7_WIN2_MAX) {
                allowed_range_m = Constants::T7_WIN2_RANGE_M; // 7.5m
            }

            if (allowed_range_m > 0.0f && distance_m <= allowed_range_m && yaw_diff_deg <= fallback_angle_deg) {
                decision.matched       = true;
                decision.action_mode   = 1;
                decision.max_range_m   = allowed_range_m;
                decision.max_angle_deg = fallback_angle_deg;
                decision.rule_source   = L"T7:" + enemy.anim;
                return decision;
            }
            return decision;
        }
    }

    // Step 6: Table 6 — Hero Skill Substring Matcher & Cooldowns
    for (const auto& h6 : CombatTables::kTable6HeroSkills) {
        if (enemy.anim.find(h6.anim_substr) != std::wstring::npos) {
            if (distance_m <= h6.max_range_m && yaw_diff_deg <= fallback_angle_deg) {
                decision.matched       = true;
                decision.is_hero_rule  = true;
                decision.action_mode   = 1;
                decision.max_range_m   = h6.max_range_m;
                decision.max_angle_deg = fallback_angle_deg;
                decision.delay_ms      = h6.delay_ms;
                decision.cooldown_ms   = h6.cooldown_ms;
                decision.rule_source   = L"T6:" + std::wstring(h6.anim_substr);
                return decision;
            }
        }
    }

    return decision;
}

} // namespace CombatEngine

// ============================================================================
// 7. INPUT & ACTION_MODE DISPATCHER (DRIVER OR SENDINPUT FALLBACK)
// ============================================================================
namespace Input {

void TapKey(const MemoryBridge& mem, uint16_t vk, int hold_ms = 26) {
    mem.DispatchKey(vk, true);
    std::this_thread::sleep_for(std::chrono::milliseconds(hold_ms));
    mem.DispatchKey(vk, false);
}

void ClickMouse(const MemoryBridge& mem, uint16_t vk, int hold_ms = 24) {
    mem.DispatchMouseButton(vk, true);
    std::this_thread::sleep_for(std::chrono::milliseconds(hold_ms));
    mem.DispatchMouseButton(vk, false);
}

void TapDualMouseParry(const MemoryBridge& mem, int hold_ms = 28) {
    mem.DispatchMouseButton(VK_LBUTTON, true);
    mem.DispatchMouseButton(VK_RBUTTON, true);
    std::this_thread::sleep_for(std::chrono::milliseconds(hold_ms));
    mem.DispatchMouseButton(VK_LBUTTON, false);
    mem.DispatchMouseButton(VK_RBUTTON, false);
}

// Dispatches decoded Table 3 / Table 4 action_mode values (1..11, 99).
// Note: Downstream VMProtect handlers in CDHXTKTG.exe were obfuscated, so each
// mode is mapped to explicit, non-stub parry/evade bindings routed via MemoryBridge.
void DispatchCombatAction(const CombatDecision& decision, const MemoryBridge& mem) {
    switch (decision.action_mode) {
        case 1:  // Standard immediate quick-parry ('G')
            TapKey(mem, 'G', 26);
            break;
        case 2:  // Far-zone / delayed release parry (short buffer + 'G')
            std::this_thread::sleep_for(std::chrono::milliseconds(35));
            TapKey(mem, 'G', 28);
            break;
        case 3:  // Heavy multi-hit / spin parry (dual-mouse LMB+RMB parry)
            TapDualMouseParry(mem, 30);
            break;
        case 4:  // 180-deg wide-arc / projectile focus counter ('G')
            TapKey(mem, 'G', 28);
            break;
        case 5:  // Hold-focus release counter (crouch-tap + 'G')
            TapKey(mem, 'C', 18);
            TapKey(mem, 'G', 26);
            break;
        case 6:  // Long-range souljade / wave focus parry ('G')
            TapKey(mem, 'G', 28);
            break;
        case 7:  // Heng Sword / Polesword hold-focus counter ('G')
            TapKey(mem, 'G', 26);
            break;
        case 8:  // Dual Blades hold-light counter ('G')
            TapKey(mem, 'G', 26);
            break;
        case 11: // Fistblades hold-light counter ('G')
            TapKey(mem, 'G', 26);
            break;
        case 99: // Evade/dodge-cancel mode for unparriable/special souljades (Shift)
            TapKey(mem, VK_SHIFT, 30);
            break;
        default:
            TapKey(mem, 'G', 26);
            break;
    }
}

struct ComboStep {
    uint16_t vk;
    bool     is_mouse;
    int      hold_ms;
    int      after_ms;
};

void ExecuteWeaponComboStep(uint8_t weapon_id, const MemoryBridge& mem, std::atomic<bool>& active_flag) {
    static const std::unordered_map<uint8_t, std::vector<ComboStep>> kCombos = {
        { WEAPON_LONGSWORD, {
            { VK_LBUTTON, true, 0, 250 }, { VK_RBUTTON, true, 0, 300 },
            { 'C', false, 55, 20 }, { VK_RBUTTON, true, 0, 330 },
            { VK_SPACE, false, 0, 140 }, { VK_LBUTTON, true, 0, 230 }, { VK_RBUTTON, true, 0, 360 }
        }},
        { WEAPON_KATANA, {
            { VK_LBUTTON, true, 0, 240 }, { VK_RBUTTON, true, 0, 290 },
            { 'C', false, 55, 20 }, { VK_RBUTTON, true, 0, 320 },
            { VK_SPACE, false, 0, 135 }, { VK_LBUTTON, true, 0, 220 }, { VK_RBUTTON, true, 0, 350 }
        }},
        { WEAPON_SPEAR, {
            { VK_LBUTTON, true, 0, 270 }, { 'C', false, 55, 20 },
            { VK_RBUTTON, true, 0, 340 }, { VK_SPACE, false, 0, 145 },
            { VK_LBUTTON, true, 0, 250 }, { VK_RBUTTON, true, 0, 370 }
        }}
    };

    static const std::vector<ComboStep> kDefaultCombo = {
        { VK_LBUTTON, true, 0, 260 },
        { VK_RBUTTON, true, 0, 310 },
        { VK_LBUTTON, true, 0, 290 }
    };

    auto it = kCombos.find(weapon_id);
    const auto& seq = (it != kCombos.end()) ? it->second : kDefaultCombo;

    for (const auto& step : seq) {
        if (!active_flag.load() || !(GetAsyncKeyState(Constants::VK_HOLD_COMBO) & 0x8000)) break;

        if (step.is_mouse) mem.DispatchMouseButton(step.vk, true);
        else               mem.DispatchKey(step.vk, true);

        std::this_thread::sleep_for(std::chrono::milliseconds(step.hold_ms > 0 ? step.hold_ms : 22));

        if (step.is_mouse) mem.DispatchMouseButton(step.vk, false);
        else               mem.DispatchKey(step.vk, false);

        if (step.after_ms > 0)
            std::this_thread::sleep_for(std::chrono::milliseconds(step.after_ms));
    }
}

} // namespace Input

// ============================================================================
// 8. SHARED STATE, WORLD-TO-SCREEN & SYNTHETIC SELF-TEST GENERATOR (VK_F3)
// ============================================================================
bool WorldToScreen(const Vec3& world, Vec2& out, const Matrix4x4& vp, float width, float height) {
    float w = world.x * vp.m[0][3] + world.y * vp.m[1][3] + world.z * vp.m[2][3] + vp.m[3][3];
    if (w < 0.01f) return false;

    float x = world.x * vp.m[0][0] + world.y * vp.m[1][0] + world.z * vp.m[2][0] + vp.m[3][0];
    float y = world.x * vp.m[0][1] + world.y * vp.m[1][1] + world.z * vp.m[2][1] + vp.m[3][1];

    float inv_w = 1.0f / w;
    out.x = (width  * 0.5f) * (1.0f + x * inv_w);
    out.y = (height * 0.5f) * (1.0f - y * inv_w);
    return true;
}

struct HudSnapshot {
    DWORD        pid            = 0;
    std::wstring proc_name      = L"Searching...";
    std::wstring mod_name       = L"None";
    uintptr_t    mod_base       = 0;
    std::wstring backend_name   = L"Uninitialized";
    bool         has_lic_env    = false;
    bool         ini_loaded     = false;
    bool         ini_created    = false;
    uintptr_t    ent_mgr_rva    = 0;
    uintptr_t    cam_rva        = 0;
    uint64_t     read_failures  = 0;
    uint64_t     read_successes = 0;
    size_t       enemy_count    = 0;
    std::wstring last_trigger   = L"Idle";
};

struct SharedState {
    std::mutex                  mtx;
    std::vector<EntitySnapshot> enemies;
    EntitySnapshot              local{};
    Matrix4x4                   view_proj{};
    HudSnapshot                 hud{};
    std::atomic<bool>           esp_enabled{ true };
    std::atomic<bool>           parry_enabled{ true };
    std::atomic<bool>           self_test_enabled{ false };
    std::atomic<bool>           running{ true };
    HWND                        overlay_hwnd{ nullptr };
};

void BuildSyntheticSelfTestFrame(
    uint64_t now_ms,
    EntitySnapshot& out_local,
    std::vector<EntitySnapshot>& out_enemies,
    Matrix4x4& out_vp)
{
    // Local player at origin facing +Z
    out_local.address   = 0x1000;
    out_local.pos       = { 0.0f, 0.0f, 0.0f };
    out_local.rot       = { 0.0f, 0.0f, 0.0f, 1.0f };
    out_local.hp        = 1000.0f;
    out_local.max_hp    = 1000.0f;
    out_local.armor     = 1000.0f;
    out_local.team_id   = 1;
    out_local.is_local  = true;
    out_local.weapon_id = WEAPON_LONGSWORD;

    // Simple forward-looking view-projection matrix so synthetic enemies project onto center screen
    out_vp = {};
    out_vp.m[0][0] = 1.4f;
    out_vp.m[1][1] = 2.0f;
    out_vp.m[2][2] = 1.0f;
    out_vp.m[2][3] = 1.0f;
    out_vp.m[3][2] = -0.1f;

    // Cycle 5 synthetic scenarios (1.5s each) covering Table 3, Special, Table 4, Table 7, Table 6
    size_t phase = static_cast<size_t>((now_ms / 1500ULL) % 5ULL);

    EntitySnapshot e{};
    e.address = 0x2000 + phase;
    e.team_id = 2;
    e.hp      = 850.0f;
    e.max_hp  = 1000.0f;
    e.armor   = 600.0f;
    // Yaw = 180 deg around Y (facing -Z toward local player at origin)
    e.rot     = { 0.0f, 1.0f, 0.0f, 0.0f };

    switch (phase) {
        case 0: // Table 3 primary rule
            e.pos       = { -1.2f, 0.0f, 5.5f };
            e.weapon_id = WEAPON_LONGSWORD;
            e.anim      = L"male_sw_attack_light_03";
            e.anim_time = 0.45f;
            break;
        case 1: // Hardcoded Special Move (Longsword jump souljade height <= 3.2m)
            e.pos       = { 0.8f, 2.4f, 4.2f };
            e.weapon_id = WEAPON_LONGSWORD;
            e.anim      = L"male_sw_jump_attack_heavy_soul_01_pre";
            e.anim_time = 0.30f;
            break;
        case 2: // Table 4 Dual-Zone Far Branch (dist 7.5m > 4.0m split -> far_mode=2)
            e.pos       = { 1.5f, 0.0f, 7.5f };
            e.weapon_id = WEAPON_KATANA;
            e.anim      = L"male_katana_attack_hold_light_soul_02";
            e.anim_time = 0.60f;
            break;
        case 3: // Table 7 Charge-Progress Window ([0.95..1.5] -> 9.5m)
            e.pos       = { -0.6f, 0.0f, 8.8f };
            e.weapon_id = WEAPON_NUNCHUCKS;
            e.anim      = L"male_nunchucks_attack_heavy_01_charge";
            e.anim_time = 1.15f;
            break;
        case 4: // Table 6 Hero Skill Substring + Delay/Cooldown
        default:
            e.pos       = { 0.0f, 0.0f, 5.0f };
            e.weapon_id = WEAPON_KATANA;
            e.anim      = L"female_yulinglong_uniqueskill_01_cast";
            e.anim_time = 0.40f;
            break;
    }

    out_enemies.clear();
    out_enemies.push_back(std::move(e));
}

// ============================================================================
// 9. COMBAT & MEMORY WORKER THREAD
// ============================================================================
void CombatAndReaderLoop(MemoryBridge& mem, const RuntimeOffsets& offsets, SharedState& state) {
    uint64_t global_cooldown_until_ms = 0;
    std::unordered_map<uintptr_t, uint64_t> entity_cooldown_until_ms;
    std::wstring last_trigger_text = L"Idle";

    bool prev_f1 = false;
    bool prev_f2 = false;
    bool prev_f3 = false;

    auto now_ms = []() -> uint64_t {
        return static_cast<uint64_t>(
            std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now().time_since_epoch()).count());
    };

    while (state.running.load()) {
        if ((GetAsyncKeyState(Constants::VK_EXIT_APP) & 0x8000) != 0) {
            state.running.store(false);
            HWND hwnd = state.overlay_hwnd;
            if (hwnd) PostMessageW(hwnd, WM_CLOSE, 0, 0);
            break;
        }

        bool cur_f1 = (GetAsyncKeyState(Constants::VK_TOGGLE_ESP) & 0x8000) != 0;
        bool cur_f2 = (GetAsyncKeyState(Constants::VK_TOGGLE_PARRY) & 0x8000) != 0;
        bool cur_f3 = (GetAsyncKeyState(Constants::VK_TOGGLE_SELFTEST) & 0x8000) != 0;

        if (cur_f1 && !prev_f1) state.esp_enabled.store(!state.esp_enabled.load());
        if (cur_f2 && !prev_f2) state.parry_enabled.store(!state.parry_enabled.load());
        if (cur_f3 && !prev_f3) {
            bool next = !state.self_test_enabled.load();
            state.self_test_enabled.store(next);
            entity_cooldown_until_ms.clear();
            global_cooldown_until_ms = 0;
            last_trigger_text = next ? L"SelfTest:ACTIVE" : L"Idle";
        }
        prev_f1 = cur_f1;
        prev_f2 = cur_f2;
        prev_f3 = cur_f3;

        EntitySnapshot local_snap{};
        std::vector<EntitySnapshot> enemy_snaps;
        Matrix4x4 vp{};
        bool target_ready = false;
        uint64_t t_now = now_ms();

        if (state.self_test_enabled.load()) {
            BuildSyntheticSelfTestFrame(t_now, local_snap, enemy_snaps, vp);
        } else {
            target_ready = mem.RefreshTarget();
            if (target_ready && offsets.entity_manager_rva != 0) {
                uintptr_t list_root = mem.Read<uintptr_t>(mem.game_mod_base + offsets.entity_manager_rva);
                int32_t count       = mem.Read<int32_t>(list_root + offsets.ent_list_count);
                uintptr_t array_ptr = mem.Read<uintptr_t>(list_root + offsets.ent_list_array);

                if (array_ptr && count > 0 && count < 128) {
                    enemy_snaps.reserve(static_cast<size_t>(count));
                    for (int32_t i = 0; i < count; ++i) {
                        uintptr_t ent = mem.Read<uintptr_t>(array_ptr + 0x20 + (static_cast<uintptr_t>(i) * 0x8));
                        if (!ent) continue;

                        EntitySnapshot snap{};
                        snap.address   = ent;
                        snap.pos       = mem.Read<Vec3>(ent + offsets.ent_position);
                        snap.rot       = mem.Read<Quat>(ent + offsets.ent_rotation_quat);
                        snap.hp        = mem.Read<float>(ent + offsets.ent_health);
                        snap.max_hp    = mem.Read<float>(ent + offsets.ent_max_health);
                        snap.armor     = mem.Read<float>(ent + offsets.ent_armor);
                        snap.team_id   = mem.Read<int32_t>(ent + offsets.ent_team_id);
                        snap.is_local  = mem.Read<bool>(ent + offsets.ent_is_local);
                        snap.weapon_id = mem.Read<uint8_t>(ent + offsets.ent_weapon_id);

                        uintptr_t anim_ctrl = mem.Read<uintptr_t>(ent + offsets.ent_anim_controller);
                        if (anim_ctrl) {
                            snap.anim_time = mem.Read<float>(anim_ctrl + offsets.anim_elapsed_time);
                            uintptr_t il2cpp_str = mem.Read<uintptr_t>(anim_ctrl + offsets.anim_name_il2cpp_str);
                            snap.anim = mem.ReadIl2CppString(il2cpp_str);
                        }

                        if (snap.hp <= 0.0f) continue;
                        if (snap.is_local) local_snap = snap;
                        else               enemy_snaps.push_back(std::move(snap));
                    }
                }

                if (offsets.main_camera_rva != 0) {
                    uintptr_t cam_ptr = mem.Read<uintptr_t>(mem.game_mod_base + offsets.main_camera_rva);
                    vp = mem.Read<Matrix4x4>(cam_ptr + offsets.camera_view_proj);
                }
            }
        }

        // --- 6-STEP AUTO-PARRY EVALUATION ---
        t_now = now_ms();
        if (state.parry_enabled.load() && local_snap.address != 0 && t_now >= global_cooldown_until_ms) {
            for (const auto& enemy : enemy_snaps) {
                if (enemy.team_id == local_snap.team_id) continue;

                auto cd_it = entity_cooldown_until_ms.find(enemy.address);
                if (cd_it != entity_cooldown_until_ms.end() && t_now < cd_it->second) continue;

                CombatDecision decision = CombatEngine::EvaluateEnemyThreat(enemy, local_snap);
                if (decision.matched) {
                    if (!state.self_test_enabled.load()) {
                        if (decision.delay_ms > 0) {
                            std::this_thread::sleep_for(std::chrono::milliseconds(decision.delay_ms));
                        }
                        Input::DispatchCombatAction(decision, mem);
                    }
                    uint64_t after_ms = now_ms();
                    global_cooldown_until_ms              = after_ms + decision.cooldown_ms;
                    entity_cooldown_until_ms[enemy.address] = after_ms + decision.cooldown_ms;
                    last_trigger_text                     = decision.rule_source;
                    break;
                }
            }
        }

        // --- AUTO-COMBO EXECUTION (HOLD MOUSE5, LIVE ONLY) ---
        if (!state.self_test_enabled.load() &&
            (GetAsyncKeyState(Constants::VK_HOLD_COMBO) & 0x8000) &&
            local_snap.address != 0) {
            Input::ExecuteWeaponComboStep(local_snap.weapon_id, mem, state.running);
        }

        // --- PUBLISH SNAPSHOT TO OVERLAY HUD ---
        {
            std::lock_guard<std::mutex> lk(state.mtx);
            state.hud.pid            = mem.pid;
            state.hud.proc_name      = state.self_test_enabled.load() ? L"SelfTest-DryRun" : mem.proc_name;
            state.hud.mod_name       = mem.mod_name;
            state.hud.mod_base       = mem.game_mod_base;
            state.hud.backend_name   = mem.BackendName();
            state.hud.has_lic_env    = mem.has_license_env;
            state.hud.ini_loaded     = offsets.ini_loaded;
            state.hud.ini_created    = offsets.ini_created;
            state.hud.ent_mgr_rva    = offsets.entity_manager_rva;
            state.hud.cam_rva        = offsets.main_camera_rva;
            state.hud.read_failures  = mem.read_failures.load(std::memory_order_relaxed);
            state.hud.read_successes = mem.read_successes.load(std::memory_order_relaxed);
            state.hud.enemy_count    = enemy_snaps.size();
            state.hud.last_trigger   = last_trigger_text;
            state.local              = std::move(local_snap);
            state.enemies            = std::move(enemy_snaps);
            state.view_proj          = vp;
        }

        int sleep_ms = (target_ready || state.self_test_enabled.load()) ? 4 : 120;
        std::this_thread::sleep_for(std::chrono::milliseconds(sleep_ms));
    }
}

// ============================================================================
// 10. TOP-LEFT STATUS HUD & TRANSPARENT OVERLAY RENDERER
// ============================================================================
LRESULT CALLBACK OverlayWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_DESTROY) {
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void RenderOverlayFrame(HDC hdc, int width, int height, SharedState& state) {
    RECT full{ 0, 0, width, height };
    HBRUSH clear_brush = CreateSolidBrush(RGB(0, 0, 0));
    FillRect(hdc, &full, clear_brush);
    DeleteObject(clear_brush);

    HudSnapshot hud{};
    std::vector<EntitySnapshot> enemies;
    EntitySnapshot local{};
    Matrix4x4 vp{};
    {
        std::lock_guard<std::mutex> lk(state.mtx);
        hud     = state.hud;
        enemies = state.enemies;
        local   = state.local;
        vp      = state.view_proj;
    }

    // Persistent top-left status HUD panel
    RECT hud_bg{ 14, 14, 510, 198 };
    HBRUSH panel_brush = CreateSolidBrush(RGB(16, 20, 26));
    HPEN border_pen    = CreatePen(PS_SOLID, 1, RGB(70, 130, 180));
    HGDIOBJ old_brush  = SelectObject(hdc, panel_brush);
    HGDIOBJ old_pen    = SelectObject(hdc, border_pen);
    Rectangle(hdc, hud_bg.left, hud_bg.top, hud_bg.right, hud_bg.bottom);
    SelectObject(hdc, old_brush);
    SelectObject(hdc, old_pen);
    DeleteObject(panel_brush);
    DeleteObject(border_pen);

    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, RGB(230, 238, 245));

    wchar_t line[256]{};
    std::swprintf(line, std::size(line), L"NARAKA EXT [6-TIER] | ESP(F1):%ls  PARRY(F2):%ls  TEST(F3):%ls",
        state.esp_enabled.load() ? L"ON" : L"OFF",
        state.parry_enabled.load() ? L"ON" : L"OFF",
        state.self_test_enabled.load() ? L"ON" : L"OFF");
    TextOutW(hdc, 24, 22, line, static_cast<int>(std::wcslen(line)));

    std::swprintf(line, std::size(line), L"Target Process : %ls (PID: %lu)", hud.proc_name.c_str(), hud.pid);
    TextOutW(hdc, 24, 44, line, static_cast<int>(std::wcslen(line)));

    std::swprintf(line, std::size(line), L"Game Module    : %ls (0x%llX)",
        hud.mod_name.c_str(), static_cast<unsigned long long>(hud.mod_base));
    TextOutW(hdc, 24, 64, line, static_cast<int>(std::wcslen(line)));

    std::swprintf(line, std::size(line), L"Memory/Input   : %ls | BFDRV_LICENSE=%ls",
        hud.backend_name.c_str(), hud.has_lic_env ? L"SET" : L"UNSET");
    TextOutW(hdc, 24, 84, line, static_cast<int>(std::wcslen(line)));

    const wchar_t* ini_state = hud.ini_loaded ? L"LOADED" : (hud.ini_created ? L"TEMPLATE_CREATED" : L"DEFAULT");
    std::swprintf(line, std::size(line), L"offsets.ini    : %ls | ENT_RVA=0x%llX | CAM_RVA=0x%llX",
        ini_state,
        static_cast<unsigned long long>(hud.ent_mgr_rva),
        static_cast<unsigned long long>(hud.cam_rva));
    TextOutW(hdc, 24, 104, line, static_cast<int>(std::wcslen(line)));

    std::swprintf(line, std::size(line), L"Read Stats     : OK=%llu | FAIL=%llu | Actors=%zu",
        static_cast<unsigned long long>(hud.read_successes),
        static_cast<unsigned long long>(hud.read_failures),
        hud.enemy_count);
    TextOutW(hdc, 24, 124, line, static_cast<int>(std::wcslen(line)));

    std::swprintf(line, std::size(line), L"Last Trigger   : %ls", hud.last_trigger.c_str());
    TextOutW(hdc, 24, 144, line, static_cast<int>(std::wcslen(line)));

    std::swprintf(line, std::size(line), L"Controls       : Hold Mouse5=Combo | F3=SelfTest | END=Clean Exit");
    TextOutW(hdc, 24, 166, line, static_cast<int>(std::wcslen(line)));

    if (!state.esp_enabled.load()) return;

    HPEN enemy_pen  = CreatePen(PS_SOLID, 2, RGB(255, 65, 65));
    HPEN threat_pen = CreatePen(PS_SOLID, 3, RGB(65, 180, 255));
    SelectObject(hdc, GetStockObject(NULL_BRUSH));

    for (const auto& e : enemies) {
        if (e.team_id == local.team_id) continue;

        Vec3 head_world{ e.pos.x, e.pos.y + 1.85f, e.pos.z };
        Vec2 feet_scr{}, head_scr{};
        if (!WorldToScreen(e.pos, feet_scr, vp, static_cast<float>(width), static_cast<float>(height))) continue;
        if (!WorldToScreen(head_world, head_scr, vp, static_cast<float>(width), static_cast<float>(height))) continue;

        float box_h = feet_scr.y - head_scr.y;
        if (box_h < 4.0f) continue;
        float box_w = box_h * 0.48f;

        CombatDecision preview = CombatEngine::EvaluateEnemyThreat(e, local);
        SelectObject(hdc, preview.matched ? threat_pen : enemy_pen);

        int left   = static_cast<int>(feet_scr.x - box_w * 0.5f);
        int top    = static_cast<int>(head_scr.y);
        int right  = static_cast<int>(feet_scr.x + box_w * 0.5f);
        int bottom = static_cast<int>(feet_scr.y);
        Rectangle(hdc, left, top, right, bottom);

        float dist = e.pos.HorizontalDist(local.pos);
        wchar_t label[160]{};
        std::swprintf(label, std::size(label), L"[%.1fm] W:%u HP:%.0f ARM:%.0f %ls",
            dist, e.weapon_id, e.hp, e.armor,
            preview.matched ? preview.rule_source.c_str() : L"");
        TextOutW(hdc, left, top - 16, label, static_cast<int>(std::wcslen(label)));
    }

    DeleteObject(enemy_pen);
    DeleteObject(threat_pen);
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE hPrevInst, PWSTR pCmdLine, int nCmdShow) {
    (void)hPrevInst;
    (void)pCmdLine;
    (void)nCmdShow;

    RuntimeOffsets offsets{};
    IniConfig::LoadOrCreateOffsetsIni(offsets);

    MemoryBridge mem;
    mem.InitializeBackend();

    SharedState state;
    int screen_w = GetSystemMetrics(SM_CXSCREEN);
    int screen_h = GetSystemMetrics(SM_CYSCREEN);

    WNDCLASSEXW wc{ sizeof(WNDCLASSEXW), CS_HREDRAW | CS_VREDRAW, OverlayWndProc,
                    0, 0, hInst, nullptr, nullptr, nullptr, nullptr, L"Naraka6TierHud", nullptr };
    RegisterClassExW(&wc);

    HWND overlay = CreateWindowExW(
        WS_EX_TOPMOST | WS_EX_TRANSPARENT | WS_EX_LAYERED | WS_EX_TOOLWINDOW,
        wc.lpszClassName, L"NarakaExtHud", WS_POPUP,
        0, 0, screen_w, screen_h, nullptr, nullptr, hInst, nullptr);

    state.overlay_hwnd = overlay;
    SetLayeredWindowAttributes(overlay, RGB(0, 0, 0), 0, LWA_COLORKEY);
    ShowWindow(overlay, SW_SHOW);

    std::thread worker(CombatAndReaderLoop, std::ref(mem), std::cref(offsets), std::ref(state));

    HDC hdc_win = GetDC(overlay);
    HDC hdc_mem = CreateCompatibleDC(hdc_win);
    HBITMAP hbm = CreateCompatibleBitmap(hdc_win, screen_w, screen_h);
    SelectObject(hdc_mem, hbm);

    MSG msg{};
    while (state.running.load()) {
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) state.running.store(false);
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        RenderOverlayFrame(hdc_mem, screen_w, screen_h, state);
        BitBlt(hdc_win, 0, 0, screen_w, screen_h, hdc_mem, 0, 0, SRCCOPY);
        std::this_thread::sleep_for(std::chrono::milliseconds(12));
    }

    state.running.store(false);
    worker.join();
    DeleteObject(hbm);
    DeleteDC(hdc_mem);
    ReleaseDC(overlay, hdc_win);
    mem.Shutdown();
    return 0;
}
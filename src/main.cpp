// Radiance - Player Light Source: the player gives off light. Client only, no items: one of the game's own light-only
// effects, started at the local player and moved with them each frame. Greeneye Loader mod (API 2).
//
// Everything is found at start by byte signature or by name; nothing is a fixed address (re/atlas/lights.md):
//   - the effect system's create / destroy / move / set-parameters functions (signatures), and where the renderer keeps
//     its effect manager and the loaded-effect table (read out of the game's own code),
//   - the frame's staging call (redirected; it hands us the renderer once a frame, as the map mod's G G copies use),
//   - the local player's RenderTransform: the ECS system "player_camera_transform" by name, its row iterator calls
//     and its "is this the local player" call (redirected), the component's place in the row from the system's
//     own name lists,
//   - the effect's parameters by their names' hashes (light_intensity, light_radius, light_color...).
// All of it is in the layout table (layout_table.cpp), which the patch simulator replays offline against every game
// build (tools/patchsim). A value it cannot find is missing, never a stale number: the features that need it switch
// off and the loader's log says which.
#include "layout_table.h"
#include "default_ini.h"
#include "greeneye.h"
#include "input_binds.h"
#include "hidden_chat.h"
#include "strings.h"
#include "flight.h"
#include "kiln_controls.h"
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <iterator>
#include <string>
#include <vector>

namespace {

constexpr char kVersion[] = "1.3.1";

// ---- the game's types (reflected: keen::RenderLight 28 bytes, keen::WorldTransform 56 bytes) ----
#pragma pack(push, 4)
struct WorldTransform {
    int64_t position[3]; // 32.32 fixed point metres
    float orientation[4];
    float scale[3];
    uint32_t pad;
};
#pragma pack(pop)
static_assert(sizeof(WorldTransform) == 56);
struct Span {
    const void* data;
    uint64_t count;
};
struct Field {
    const char* text;
    uint64_t length;
};

using StageFn = void (*)(void* renderer);
using NextFn = bool (*)(void* system, void** row, size_t size);
using IsLocalFn = bool (*)(uint32_t entity, void* localPlayerData);


// ---- settings -------------------------------------------------------------------------------------------------
// The defaults are a held Wax Torch: its effect runs with light_intensity 15 and light_radius 45; its colour is built
// into the effect, and 255,137,88 gave the same colour on lit walls in screenshots (green/red 0.40, blue/red 0.12).
struct Settings {
    bool enabled = true;
    float red = 255, green = 137, blue = 88; // 0-255
    float intensity = 1.0f;                  // 1 = a Wax Torch
    float radius = 45.0f;                    // metres
    float flicker = 1.0f;                    // 0 = steady
    float height = 1.3f;                     // metres above the feet
    bool shadows = false;
    bool dusk = false;      // turn on by itself at dusk and off once it is light again (shortly after dawn)
    bool area = true;       // also light the ground all round (a grid of lights fixed to the world, as the map's live view)
    bool areaInFlight = false; // keep it while gliding or flying (it rests otherwise, and comes back on landing)
    bool share = true;      // tell the other players' Radiance what this light is
    bool showOthers = true; // draw theirs
};
constexpr float kTorchIntensity = 15.0f; // light_intensity of a held Wax Torch's effect (read in game 2026-11-19)

SRWLOCK g_settingsLock = SRWLOCK_INIT;
Settings g_settings;
std::wstring g_ini;
#ifdef RADIANCE_DEV
std::wstring g_vfxRequest, g_vfxOut;
std::atomic<bool> g_vfxDump{false};
#endif

void Log(const char* format, ...) {
    char line[512];
    int n = snprintf(line, sizeof(line), "Radiance: ");
    va_list args;
    va_start(args, format);
    vsnprintf(line + n, sizeof(line) - n, format, args);
    va_end(args);
    if (auto* host = greeneye::Host()) host->log(line);
}

using rad_layout::R;

bool ParseSwitch(const wchar_t* text, bool fallback) {
    while (*text == L' ' || *text == L'\t') ++text;
    if (!_wcsnicmp(text, L"true", 4) || !_wcsnicmp(text, L"on", 2) || !_wcsnicmp(text, L"yes", 3) || *text == L'1') return true;
    if (!_wcsnicmp(text, L"false", 5) || !_wcsnicmp(text, L"off", 3) || !_wcsnicmp(text, L"no", 2) || *text == L'0') return false;
    return fallback;
}

float ReadFloat(const wchar_t* key, float fallback, float low, float high) {
    wchar_t text[64]{};
    GetPrivateProfileStringW(L"Light", key, L"", text, 64, g_ini.c_str());
    wchar_t* end = nullptr;
    const double value = wcstod(text, &end);
    if (end == text || !std::isfinite(value)) return fallback;
    return static_cast<float>(value < low ? low : value > high ? high : value);
}

// "255, 150, 70" or "#FF9646" / "FF9646".
void ReadColour(Settings& s) {
    wchar_t text[64]{};
    GetPrivateProfileStringW(L"Light", L"Color", L"", text, 64, g_ini.c_str());
    const wchar_t* p = text;
    while (*p == L' ' || *p == L'\t') ++p;
    int r, g, b;
    if (swscanf_s(p, L"%d , %d , %d", &r, &g, &b) == 3 && wcschr(p, L',')) {
        auto clamp = [](int v) { return static_cast<float>(v < 0 ? 0 : v > 255 ? 255 : v); };
        s.red = clamp(r), s.green = clamp(g), s.blue = clamp(b);
        return;
    }
    if (*p == L'#') ++p;
    unsigned hex = 0;
    size_t digits = 0;
    while (iswxdigit(p[digits])) ++digits;
    if (digits == 6 && swscanf_s(p, L"%6x", &hex) == 1) {
        s.red = static_cast<float>(hex >> 16 & 255), s.green = static_cast<float>(hex >> 8 & 255), s.blue = static_cast<float>(hex & 255);
    }
}

void ReadSettings() {
    Settings s;
    wchar_t text[32]{};
    GetPrivateProfileStringW(L"Light", L"Enabled", L"true", text, 32, g_ini.c_str());
    s.enabled = ParseSwitch(text, true);
    ReadColour(s);
    s.intensity = ReadFloat(L"Intensity", s.intensity, 0.0f, 2000.0f);
    s.radius = ReadFloat(L"Radius", s.radius, 0.5f, 300.0f);
    s.height = ReadFloat(L"Height", s.height, -5.0f, 10.0f);
    s.flicker = ReadFloat(L"Flicker", s.flicker, 0.0f, 20.0f);
    GetPrivateProfileStringW(L"Light", L"Shadows", L"false", text, 32, g_ini.c_str());
    s.shadows = ParseSwitch(text, false);
    GetPrivateProfileStringW(L"Light", L"DuskToDawn", L"false", text, 32, g_ini.c_str());
    s.dusk = ParseSwitch(text, false);
    GetPrivateProfileStringW(L"Light", L"Area", L"true", text, 32, g_ini.c_str());
    s.area = ParseSwitch(text, true);
    GetPrivateProfileStringW(L"Light", L"AreaInFlight", L"false", text, 32, g_ini.c_str());
    s.areaInFlight = ParseSwitch(text, false);
    GetPrivateProfileStringW(L"Multiplayer", L"ShareMyLight", L"true", text, 32, g_ini.c_str());
    s.share = ParseSwitch(text, true);
    GetPrivateProfileStringW(L"Multiplayer", L"ShowOtherLights", L"true", text, 32, g_ini.c_str());
    s.showOthers = ParseSwitch(text, true);
    AcquireSRWLockExclusive(&g_settingsLock);
    g_settings = s;
    ReleaseSRWLockExclusive(&g_settingsLock);
}

// A change made in game (the menu, the on/off key): used at once, written to the ini by the watcher thread.
std::atomic<bool> g_unsaved{false}, g_keysChanged{false};
std::atomic<ULONGLONG> g_unsavedAt{0};
void SaveSettings(const Settings& s) {
    AcquireSRWLockExclusive(&g_settingsLock);
    g_settings = s;
    ReleaseSRWLockExclusive(&g_settingsLock);
    g_unsavedAt = GetTickCount64();
    g_unsaved = true;
}
void WriteSettings() {
    AcquireSRWLockShared(&g_settingsLock);
    const Settings s = g_settings;
    ReleaseSRWLockShared(&g_settingsLock);
    wchar_t text[64];
    auto put = [&](const wchar_t* key) { WritePrivateProfileStringW(L"Light", key, text, g_ini.c_str()); };
    wcscpy_s(text, s.enabled ? L"true" : L"false"), put(L"Enabled");
    swprintf_s(text, L"%d, %d, %d", int(s.red), int(s.green), int(s.blue)), put(L"Color");
    swprintf_s(text, L"%.2f", s.intensity), put(L"Intensity");
    swprintf_s(text, L"%.0f", s.radius), put(L"Radius");
    swprintf_s(text, L"%.1f", s.height), put(L"Height");
    swprintf_s(text, L"%.2f", s.flicker), put(L"Flicker");
    wcscpy_s(text, s.shadows ? L"true" : L"false"), put(L"Shadows");
    wcscpy_s(text, s.dusk ? L"true" : L"false"), put(L"DuskToDawn");
    wcscpy_s(text, s.area ? L"true" : L"false"), put(L"Area");
    wcscpy_s(text, s.areaInFlight ? L"true" : L"false"), put(L"AreaInFlight");
    WritePrivateProfileStringW(L"Multiplayer", L"ShareMyLight", s.share ? L"true" : L"false", g_ini.c_str());
    WritePrivateProfileStringW(L"Multiplayer", L"ShowOtherLights", s.showOthers ? L"true" : L"false", g_ini.c_str());
}

// The ini is watched on a thread of its own (a slow disk must not stall a frame): a saved change shows within a second.
HANDLE g_watchStop = nullptr, g_watchThread = nullptr;
SRWLOCK g_watchLock = SRWLOCK_INIT;
std::atomic<bool> g_off{false}; // a hot reload is coming: lights out, no new thread
DWORD WINAPI Watch(void*) {
    FILETIME last{};
    WIN32_FILE_ATTRIBUTE_DATA data{};
    if (GetFileAttributesExW(g_ini.c_str(), GetFileExInfoStandard, &data)) last = data.ftLastWriteTime;
    while (WaitForSingleObject(g_watchStop, 250) == WAIT_TIMEOUT) {
        if (g_unsaved.load()) {
            // once the player has left the value alone for a moment; our own write is not a change to read back
            if (GetTickCount64() - g_unsavedAt.load() < 600) continue;
            g_unsaved = false;
            WriteSettings();
            if (GetFileAttributesExW(g_ini.c_str(), GetFileExInfoStandard, &data)) last = data.ftLastWriteTime;
            continue;
        }
        if (GetFileAttributesExW(g_ini.c_str(), GetFileExInfoStandard, &data) && CompareFileTime(&data.ftLastWriteTime, &last)) {
            last = data.ftLastWriteTime;
            ReadSettings();
            g_keysChanged = true;
        }
#ifdef RADIANCE_DEV
        if (DeleteFileW(g_vfxRequest.c_str())) g_vfxDump.store(true);
#endif
    }
    return 0;
}
void StartWatch() {
    if (g_watchThread || g_ini.empty()) return;
    AcquireSRWLockExclusive(&g_watchLock);
    if (!g_watchThread && !g_off.load()) {
        g_watchStop = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (g_watchStop) g_watchThread = CreateThread(nullptr, 0, Watch, nullptr, 0, nullptr);
    }
    ReleaseSRWLockExclusive(&g_watchLock);
}
void StopWatch() {
    AcquireSRWLockExclusive(&g_watchLock);
    if (g_watchThread) {
        SetEvent(g_watchStop);
        WaitForSingleObject(g_watchThread, 3000);
        CloseHandle(g_watchThread);
        CloseHandle(g_watchStop);
        g_watchThread = g_watchStop = nullptr;
    }
    ReleaseSRWLockExclusive(&g_watchLock);
}

// ---- the local player's position ------------------------------------------------------------------------------
NextFn g_next = nullptr;
IsLocalFn g_isLocal = nullptr;
unsigned g_transformSlot = 0; // RenderTransform's place in the system's row
thread_local void** t_row = nullptr;

SRWLOCK g_playerLock = SRWLOCK_INIT;
WorldTransform g_player{};
ULONGLONG g_playerAt = 0;

bool SafeCopy(const void* from, void* to, size_t size) {
    __try {
        std::memcpy(to, from, size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Every row the camera system walks this frame (the players in view): the local one is where our light goes, the
// others are where other players' lights go (sync.h).
constexpr int kMaxSeen = 48;
struct Seen {
    uint32_t entity;
    bool local;
    WorldTransform transform;
    ULONGLONG at;
};
Seen g_seen[kMaxSeen]{}; // under g_playerLock
std::atomic<uint32_t> g_localEntity{0};

// The player is gliding or flying (flight.h): from the movement state in the same row. False when a build has none.
std::atomic<bool> g_inFlight{false};
void CaptureFlight(void** row, ULONGLONG now) {
    static flight::Gate gate; // (the camera system's thread only)
    const flight::States names{unsigned(R.stateFalling), unsigned(R.stateFlying), unsigned(R.stateGliding)};
    void* component = nullptr;
    uint8_t state = 0;
    if (!R.flight || !SafeCopy(row + R.locomotionSlot, &component, sizeof(component)) || !component ||
        !SafeCopy(static_cast<uint8_t*>(component) + R.locomotionState, &state, 1)) {
        g_inFlight.store(false, std::memory_order_relaxed);
        return;
    }
    const bool was = g_inFlight.load(std::memory_order_relaxed), is = gate.Update(state, names, now);
    if (was != is) g_inFlight.store(is, std::memory_order_relaxed);
#ifdef RADIANCE_DEV
    static int last = -1;
    if (last != state || was != is) Log("flight: movement state %d -> %d, in flight %d", last, int(state), int(is));
    last = state;
#endif
}

void CaptureRow(void** row, uint32_t entity, bool local) {
    WorldTransform now;
    void* component = nullptr; // keen::ecs::RenderTransform: the transform the model is drawn with comes first
    if (!SafeCopy(row + g_transformSlot, &component, sizeof(component)) || !component) return;
    if (!SafeCopy(component, &now, sizeof(now))) return;
    // the world is 10240 m across; anything else is not a position
    for (int i = 0; i < 3; ++i) {
        const double metres = static_cast<double>(now.position[i]) / 4294967296.0;
        if (!(metres > -4096.0 && metres < 16384.0)) return;
    }
    const ULONGLONG tick = GetTickCount64();
    AcquireSRWLockExclusive(&g_playerLock);
    if (local) {
        g_player = now;
        g_playerAt = tick;
    }
    Seen* slot = nullptr;
    Seen* oldest = &g_seen[0];
    for (Seen& s : g_seen) {
        if (s.entity == entity) slot = &s;
        if (s.at < oldest->at) oldest = &s;
    }
    if (!slot) slot = oldest;
    slot->entity = entity, slot->local = local, slot->transform = now, slot->at = tick;
    ReleaseSRWLockExclusive(&g_playerLock);
    if (local) g_localEntity.store(entity, std::memory_order_relaxed), CaptureFlight(row, tick);
}

bool NextHook(void* system, void** row, size_t size) {
    greeneye::Lease lease;
    const bool more = g_next(system, row, size);
    if (lease) t_row = more ? row : nullptr;
    return more;
}

bool IsLocalHook(uint32_t entity, void* localPlayerData) {
    greeneye::Lease lease;
    const bool local = g_isLocal(entity, localPlayerData);
    if (lease && t_row && entity) CaptureRow(t_row, entity, local);
    return local;
}

// ---- the light --------------------------------------------------------------------------------------------------
// The game's lights are all made by its effect system (a torch's flame effect appends its own point light on the
// GPU). So ours is an effect too: one of the game's small light-only effects (one emitter, no flame), started in the
// renderer's effect system with the game's own call, moved each frame, its light_* parameters set from the ini.
using FxCreateFn = uint32_t* (*)(uint32_t* handle, void* manager, const void* guid, const WorldTransform* transform, const void* settings);
using FxDestroyFn = void (*)(void* manager, uint32_t handle);
using FxMoveFn = void (*)(void* manager, uint32_t handle, const WorldTransform* transform);
using FxParametersFn = void (*)(void* manager, uint32_t handle, const void* parameters);
FxCreateFn g_fxCreate = nullptr;
FxDestroyFn g_fxDestroy = nullptr;
FxMoveFn g_fxMove = nullptr;
FxParametersFn g_fxParameters = nullptr;
StageFn g_stage = nullptr;

// Where things are, read out of the game's own code at start (GREENEYE_MOD_START).
struct Layout {
    uint32_t manager = 0;                                    // renderer -> effect manager
    uint32_t capacity = 0, bitmap = 0, keys = 0, values = 0; // effect system: the loaded-effect table
    uint32_t records = 0;                                    // effect system: 0xC0 records, the resource at +0x10
} g_layout;
// From the layout table at start (the effect functions' own code; see layout_table.cpp).
size_t kManagerSystem = 0, kManagerFree = 0, kManagerEntries = 0, kManagerEntryCount = 0;
size_t kEntrySize = 0, kEntryHandle = 0, kRecordSize = 0, kRecordResource = 0;
// keen::VfxResource fields, by name from the game's reflection at start (these were their places on 2026-11-04);
// a parameter description (keen::VfxUserEffectParameterDescription) is {nameHash, typeId, dataRange}.
size_t kResourceParticles = 0, kResourceParameters = 0, kResourceDefaults = 0;
size_t kDescriptionSize = 0, kDescriptionType = 0, kDescriptionRange = 0;
constexpr size_t kParameterBytes = 64; // keen::VfxUserEffectParameterDataBlock, checked by the layout table
void ReadLayout() {
    g_layout = {uint32_t(R.manager), uint32_t(R.capacity), uint32_t(R.bitmap), uint32_t(R.keys), uint32_t(R.values), uint32_t(R.records)};
    kManagerSystem = R.managerSystem, kManagerFree = R.managerFree, kManagerEntries = R.managerEntries;
    kManagerEntryCount = R.managerEntryCount, kEntrySize = R.entrySize, kEntryHandle = R.entryHandle;
    kRecordSize = R.recordSize, kRecordResource = R.recordResource;
    kResourceParticles = R.resourceParticles, kResourceParameters = R.resourceParameters, kResourceDefaults = R.resourceDefaults;
    kDescriptionSize = R.descriptionSize, kDescriptionType = R.descriptionType, kDescriptionRange = R.descriptionRange;
    g_transformSlot = R.transformSlot;
}

constexpr uint32_t Fnv(const char* text) {
    uint32_t hash = 0x811c9dc5u;
    for (; *text; ++text) hash = (hash ^ static_cast<uint8_t>(*text)) * 0x01000193u;
    return hash;
}
constexpr uint32_t kFloat = 0x90b5085du, kBool = 0xa2746cb5u, kColour = 0x53039620u; // parameter type ids
constexpr uint32_t kLightIntensity = Fnv("light_intensity"), kLightRadius = Fnv("light_radius"), kLightColour = Fnv("light_color"),
                   kLightEnabled = Fnv("light_enabled"), kLightShadows = Fnv("light_shadows_enabled"),
                   kLightFlicker = Fnv("light_flicker_speed"), kLifetime = Fnv("lifetime"), kDuration = Fnv("duration");
static_assert(kLightIntensity == 0x0fd9ca11u && kLightShadows == 0x2e2a1debu);
// A float of the light-only effect whose name is not known (its hash only), 50 as shipped: the distance from the camera
// at which the light starts to fade out; 25 m farther it is gone (the float 0x3e69575b, 25 as shipped). Found
// 2026-11-29: the map's live view, 110 m over a room, had no light from its fill lights until this was raised.
constexpr uint32_t kLightFadeStart = 0x698087fcu;
// The light-only effect the defaults were chosen on (warm, flickering, 13 m). If a patch drops it, any loaded effect
// of the same shape is used instead.
constexpr uint8_t kPreferred[16] = {0xd6, 0xa0, 0x6e, 0x82, 0x81, 0x21, 0xea, 0x4f, 0x8a, 0xba, 0x34, 0x91, 0xcd, 0x40, 0xc3, 0x9d};

struct Effect {
    bool found = false;
    uint8_t guid[16]{};
    uint8_t defaults[kParameterBytes]{};
    int intensity = -1, radius = -1, colour = -1, enabled = -1, shadows = -1, flicker = -1; // byte offsets, -1: none
    int fadeStart = -1; // how far from the camera the light starts to fade (kLightFadeStart)
};
std::atomic<bool> g_broken{false};

template <class T> T At(const void* base, size_t offset) {
    T value;
    std::memcpy(&value, static_cast<const uint8_t*>(base) + offset, sizeof(T));
    return value;
}
template <class T> bool Peek(const void* base, size_t offset, T& out) {
    return SafeCopy(static_cast<const uint8_t*>(base) + offset, &out, sizeof(T));
}

// A light-only effect: one emitter, colour + intensity + radius parameters, nothing that ends it.
bool Describe(const uint8_t* resource, Effect& out) {
    int32_t rel = 0;
    uint32_t count = 0, particles = 0;
    if (!Peek(resource, kResourceParticles + 4, particles) || particles != 1) return false;
    if (!Peek(resource, kResourceParameters, rel) || !Peek(resource, kResourceParameters + 4, count) || !rel || count > 32) return false;
    const uint8_t* fields = resource + kResourceParameters + rel;
    out = {};
    for (uint32_t i = 0; i < count; ++i) {
        uint32_t name = 0, type = 0;
        uint8_t range[2]{};
        const size_t at = i * kDescriptionSize;
        if (!Peek(fields, at, name) || !Peek(fields, at + kDescriptionType, type) || !Peek(fields, at + kDescriptionRange, range)) return false;
        if (name == kLifetime || name == kDuration) return false;
        if (range[1] != 4 || range[0] > kParameterBytes - 4) continue;
        if (name == kLightIntensity && type == kFloat) out.intensity = range[0];
        if (name == kLightRadius && type == kFloat) out.radius = range[0];
        if (name == kLightColour && type == kColour) out.colour = range[0];
        if (name == kLightEnabled && type == kBool) out.enabled = range[0];
        if (name == kLightShadows && type == kBool) out.shadows = range[0];
        if (name == kLightFlicker && type == kFloat) out.flicker = range[0];
        if (name == kLightFadeStart && type == kFloat) out.fadeStart = range[0];
    }
    if (out.intensity < 0 || out.radius < 0 || out.colour < 0) return false;
    return Peek(resource, kResourceDefaults, out.defaults);
}

// Looks through the effects the game has loaded (its own table; starting one that is not there stops the game).
bool FindEffect(const uint8_t* system, Effect& out, const uint8_t* exact=nullptr) {
    uint64_t capacity = 0;
    const uint64_t* bitmap = nullptr;
    const uint8_t *keys = nullptr, *records = nullptr;
    const uint32_t* values = nullptr;
    if (!Peek(system, g_layout.capacity, capacity) || !Peek(system, g_layout.bitmap, bitmap) || !Peek(system, g_layout.keys, keys) ||
        !Peek(system, g_layout.values, values) || !Peek(system, g_layout.records, records))
        return false;
    if (!capacity || capacity > 65536 || !bitmap || !keys || !values || !records) return false;
    Effect other;
    bool haveOther = false;
    for (uint64_t slot = 0; slot < capacity; ++slot) {
        uint64_t word = 0;
        uint32_t index = 0;
        uint8_t guid[16];
        const uint8_t* resource = nullptr;
        if (!Peek(bitmap, slot / 64 * 8, word)) return false;
        if (!(word >> (slot % 64) & 1)) continue;
        if (!Peek(values, slot * 4, index) || index >= 65536 || !Peek(keys, slot * 16, guid)) return false;
        if (!Peek(records, index * kRecordSize + kRecordResource, resource) || !resource) continue;
        if (exact) {
            if (std::memcmp(guid,exact,16)!=0) continue;
            std::memcpy(out.guid,guid,16);
            return true;
        }
        const bool preferred = std::memcmp(guid, kPreferred, 16) == 0;
        if (!preferred && haveOther) continue;
        Effect e;
        if (!Describe(resource, e)) continue;
        std::memcpy(e.guid, guid, 16);
        e.found = true;
        if (preferred) {
            out = e;
            return true;
        }
        // a stand-in must be able to do everything the ini offers
        if (e.enabled >= 0 && e.shadows >= 0 && e.flicker >= 0) other = e, haveOther = true;
    }
    if (haveOther) out = other;
    return haveOther;
}

void SyncTick();
#include "menu.h"
#include "sync.h"
namespace dusk {
void Tick(void* uiClient);
}
void SyncTick() {
    void* uiClient = menu::UiClient();
    sync::Tick(uiClient);
    dusk::Tick(uiClient);
}

// Dusk to dawn: the light goes on as dusk starts and off as dawn ends, by the world's own clock and its own sunrise and
// sunset (the Dawn and Dusk the map mod's minimap clock shows: 45 game minutes either side). Only at those two moments
// (and once on entering a world), so F8 and the menu still turn it on or off in between.
//
// The clock: the game client's pointer to its Daytime (game client + 0x4671e0 up to 11-04, + 0x46a7f0 since 12-01; read
// from the game's code by the layout table): +0x28 sunrise, +0x30 sunset, +0x48 now, all in nanoseconds into the day.
// Every value is checked, and anything odd leaves the light alone.
namespace dusk {
size_t clockAt = 0;
bool Init() {
    clockAt = R.dusk ? size_t(R.daytime) : 0;
    return clockAt != 0;
}
constexpr int64_t kDay = 86400000000000LL, kTwilight = 45LL * 60 * 1000000000LL;
// 1 night (dusk to the end of dawn), 0 day, -1 unreadable
char why[200] = "";
int Night(void* uiClient) {
    if (!uiClient || !clockAt) return sprintf_s(why, "no UI client (%p) or place (0x%zx)", uiClient, clockAt), -1;
    uint8_t* const bases[1] = {hiddenchat::GameClient(static_cast<uint8_t*>(uiClient))};
    int64_t now = 0, sunrise = 0, sunset = 0;
    bool ok = false;
    for (uint8_t* base : bases) {
        uint8_t* daytime = nullptr;
        if (!base || !Peek(base, clockAt, daytime) || !daytime || !Peek(daytime, R.dayNow, now) || !Peek(daytime, R.daySunrise, sunrise) ||
            !Peek(daytime, R.daySunset, sunset)) {
            sprintf_s(why, "base %p, clock %p (+0x%zx) unreadable", base, daytime, clockAt);
            continue;
        }
        if (now < 0 || now > 2 * kDay || sunrise <= 0 || sunrise >= kDay || sunset <= sunrise || sunset >= kDay) {
            sprintf_s(why, "odd values: now %lld, sunrise %lld, sunset %lld", now, sunrise, sunset);
            continue;
        }
        ok = true;
        break;
    }
    if (!ok) return -1;
    static bool shown = false;
    if (!shown) {
        shown = true;
        const auto hm = [](int64_t ns) { return int((ns % kDay) / 60000000000LL); };
        Log("dusk to dawn: the world's clock reads %02d:%02d (sunrise %02d:%02d, sunset %02d:%02d)", hm(now) / 60, hm(now) % 60,
            hm(sunrise) / 60, hm(sunrise) % 60, hm(sunset) / 60, hm(sunset) % 60);
    }
    now %= kDay;
    return now >= sunset - kTwilight || now < sunrise + kTwilight ? 1 : 0;
}
int last = -1;           // what the clock said last time (-1: not read yet in this world)
void* lastClient = nullptr;
ULONGLONG nextLook = 0;
bool logged = false;
void Tick(void* uiClient) {
    const ULONGLONG now = GetTickCount64();
    if (now < nextLook) return;
    nextLook = now + 1000;
    if (uiClient != lastClient) lastClient = uiClient, last = -1; // another world: set it once by the clock
    AcquireSRWLockShared(&g_settingsLock);
    Settings s = g_settings;
    ReleaseSRWLockShared(&g_settingsLock);
    if (!s.dusk) {
        last = -1;
        return;
    }
    const int night = Night(uiClient);
    if (night < 0) {
        if (!logged && uiClient) logged = true, Log("dusk to dawn: the world's clock could not be read in this game build (%s); the light is left as it is", why);
        return;
    }
    if (night != last) {
        last = night;
        if (s.enabled != (night == 1)) {
            s.enabled = night == 1;
            SaveSettings(s);
            Log("dusk to dawn: %s", night ? "dusk, the light goes on" : "it is light again, the light goes off");
        }
    }
}
} // namespace dusk

// The lights of one renderer that stages frames (the world's; a second view of the world gets its own set): this
// player's and one for each other player heard of. Kept across hot reloads, so a new generation finds what the old one
// left.
struct Light {
    uint32_t handle;
    uint32_t owner; // a remote light: its sender's handle (0: free, or this player's own)
    uint8_t parameters[kParameterBytes];
    WorldTransform transform;
};
struct Slot {
    void* renderer;
    void* manager;
    ULONGLONG seen;
    Light own;
    Light others[sync::kMaxRemotes];
};
struct Kept {
    Slot slots[4];
};
Kept* g_kept = nullptr;
// Process-local, zero-initialized by the loader. Shared with the other
// half of the map / Radiance integration across hot reloads.
struct MapSpark {
    SRWLOCK lock;
    uint64_t requested, rendered;
    float x,y,z;
};
MapSpark* g_mapSpark=nullptr;
Light* g_sparks=nullptr;

// Fill lights: lights another mod of the same author asks for, anywhere in the world (the map mod's live view lights
// the rooms it looks into from above: a light on the player only reaches the room the player stands in). Asked for
// through a small named block of shared memory, so neither mod needs the other's code: the asker writes the places and
// the look and stamps the time; while the stamp is fresh (a second) the lights stand, then they go. Kept apart from
// Kept (whose layout the released version's lights live in).
constexpr int kMaxFill = 128; // (32 until 2026-11-29: the map lights what it sees from 100 m and more; block and kept set renamed with it)
struct FillShare {
    uint32_t magic; // 'GFL1'
    uint32_t count;
    uint64_t tick;  // GetTickCount64 as it was written
    float red, green, blue, intensity, radius, pad;
    double position[kMaxFill][3];
};
struct KeptFill {
    Light lights[4][kMaxFill];
};
KeptFill* g_keptFill = nullptr;
const FillShare* g_fillShare = nullptr;
const FillShare* FillAsked() {
    if (!g_fillShare) {
        static ULONGLONG s_tried = 0;
        const ULONGLONG now = GetTickCount64();
        if (now - s_tried < 1000) return nullptr;
        s_tried = now;
        if (HANDLE h = OpenFileMappingW(FILE_MAP_READ, FALSE, L"Local\\GreeneyeFillLights.v2"))
            g_fillShare = static_cast<const FillShare*>(MapViewOfFile(h, FILE_MAP_READ, 0, 0, sizeof(FillShare)));
    }
    const FillShare* f = g_fillShare;
    if (!f || f->magic != 0x314c4647u || f->count > kMaxFill || GetTickCount64() - f->tick > 1000) return nullptr;
    return f;
}
Effect g_effect; // chosen once per effect system
void* g_effectOf = nullptr;

// Our running effect's entry while the handle is still ours (the entry carries the handle, generation included).
bool Alive(const Slot& s, const Light& light) {
    if (!light.handle || !s.manager) return false;
    void* manager = nullptr;
    if (!Peek(s.renderer, g_layout.manager, manager) || manager != s.manager) return false;
    uint64_t count = 0;
    const uint8_t* entries = nullptr;
    uint32_t handle = 0;
    const uint64_t index = light.handle & 0xffff;
    if (!Peek(manager, kManagerEntryCount, count) || !Peek(manager, kManagerEntries, entries) || !entries || index >= count) return false;
    return Peek(entries, index * kEntrySize + kEntryHandle, handle) && handle == light.handle;
}

void Remove(Slot& s, Light& light) {
    if (Alive(s, light)) g_fxDestroy(s.manager, light.handle);
    light.handle = 0;
}
void RemoveFill(Slot& s) {
    if (!g_keptFill || !g_kept) return;
    for (Light& light : g_keptFill->lights[&s - g_kept->slots]) Remove(s, light);
}
void RemoveAll(Slot& s) {
    if (g_sparks) Remove(s,g_sparks[&s-g_kept->slots]);
    Remove(s, s.own);
    for (Light& light : s.others) Remove(s, light), light.owner = 0;
    RemoveFill(s);
}

struct Look {
    float red, green, blue, intensity, radius, flicker;
    bool shadows;
    float reach = 0.0f; // over 0: seen from this far from the camera (a fill light the map asks for); else as the effect ships
};

// Starts the light, or moves and restyles the one running.
void Place(Slot& slot, Light& light, uint8_t* manager, const Look& look, const WorldTransform& at, float height) {
    alignas(16) uint8_t parameters[kParameterBytes + 8]{}; // + "use these, not the defaults" and a flag byte
    std::memcpy(parameters, g_effect.defaults, kParameterBytes);
    auto put = [&](int offset, const void* value) {
        if (offset >= 0) std::memcpy(parameters + offset, value, 4);
    };
    const float intensity = look.intensity * kTorchIntensity;
    const uint32_t yes = 1, shadows = look.shadows ? 1u : 0u;
    const uint8_t colour[4] = {static_cast<uint8_t>(look.red), static_cast<uint8_t>(look.green), static_cast<uint8_t>(look.blue), 255};
    put(g_effect.intensity, &intensity), put(g_effect.radius, &look.radius), put(g_effect.colour, colour), put(g_effect.enabled, &yes);
    put(g_effect.shadows, &shadows), put(g_effect.flicker, &look.flicker);
    if (look.reach > 0.0f) put(g_effect.fadeStart, &look.reach);
    parameters[kParameterBytes] = 1;

    WorldTransform transform{};
    for (int i = 0; i < 3; ++i) transform.position[i] = at.position[i];
    transform.position[1] += static_cast<int64_t>(static_cast<double>(height) * 4294967296.0);
    transform.orientation[3] = 1.0f;
    transform.scale[0] = transform.scale[1] = transform.scale[2] = 1.0f;

    if (!Alive(slot, light)) {
        light.handle = 0;
        uint64_t free = 0;
        if (!Peek(manager, kManagerFree, free) || !free) return; // the effect system is full: try again next frame
        g_fxCreate(&light.handle, manager, g_effect.guid, &transform, parameters);
    } else {
        if (std::memcmp(&light.transform, &transform, sizeof(transform)) != 0) g_fxMove(slot.manager, light.handle, &transform);
        if (std::memcmp(light.parameters, parameters, kParameterBytes) != 0) g_fxParameters(slot.manager, light.handle, parameters);
    }
    light.transform = transform;
    std::memcpy(light.parameters, parameters, kParameterBytes);
}

#ifdef RADIANCE_DEV
#include "vfxdump.h"
#endif

// Visual component of 2_Player_Building_Spark. The camera and player
// remain independent of the building controller.
void MapSparkUpdate(Slot& slot,uint8_t* manager,const uint8_t* system,ULONGLONG now) {
    if (!g_mapSpark || !g_sparks) return;
    auto& spark=g_sparks[&slot-g_kept->slots];
    AcquireSRWLockShared(&g_mapSpark->lock);
    const uint64_t tick=g_mapSpark->requested;
    const float xyz[]={g_mapSpark->x,g_mapSpark->y,g_mapSpark->z};
    ReleaseSRWLockShared(&g_mapSpark->lock);
    if (!tick || (now>tick && now-tick>350)) {
        if (spark.handle) Remove(slot,spark);
        return;
    }
    WorldTransform transform{};
    for (int i=0;i<3;++i) transform.position[i]=static_cast<int64_t>(double(xyz[i])*4294967296.0);
    transform.orientation[3]=1;
    transform.scale[0]=transform.scale[1]=transform.scale[2]=1.f;
    if (!Alive(slot,spark)) {
        static constexpr uint8_t id[]={0xfd,0xe4,0x5d,0x3f,0x7d,0xdc,0xfd,0x49,0x8f,0x32,0x15,0x63,0x4c,0x04,0xf2,0x20};
        static uint64_t retry=0;
        if (now<retry) return;
        retry=now+1000;
        Effect effect{};
        uint64_t free=0;
        if (!FindEffect(system,effect,id) || !Peek(manager,kManagerFree,free) || !free) return;
        // Use the active resource defaults. The building template starts
        // with emission disabled until its controller takes over.
        alignas(16) uint8_t parameters[kParameterBytes+8]{};
        spark.handle=0;
        g_fxCreate(&spark.handle,manager,effect.guid,&transform,parameters);
        if (!Alive(slot,spark)) return;
        retry=0;
        Log("map building spark active");
    } else if (std::memcmp(&spark.transform,&transform,sizeof(transform))!=0)
        g_fxMove(manager,spark.handle,&transform);
    spark.transform=transform;
    AcquireSRWLockExclusive(&g_mapSpark->lock);
    g_mapSpark->rendered=now;
    ReleaseSRWLockExclusive(&g_mapSpark->lock);
}

void Update(void* renderer) {
    if (!renderer || !g_kept) return;
    const ULONGLONG now = GetTickCount64();
    Slot* slot = nullptr;
    Slot* oldest = &g_kept->slots[0];
    for (Slot& s : g_kept->slots) {
        if (s.renderer == renderer) slot = &s;
        if (s.seen < oldest->seen) oldest = &s;
    }
    if (!slot) {
        slot = oldest; // its renderer is long gone (or never was): nothing to stop there
        *slot = {};
        slot->renderer = renderer;
    }
    slot->seen = now;

    AcquireSRWLockShared(&g_settingsLock);
    const Settings settings = g_settings;
    ReleaseSRWLockShared(&g_settingsLock);
    static Seen seen[kMaxSeen]; // (only this function's thread uses it)
    AcquireSRWLockShared(&g_playerLock);
    const WorldTransform at = g_player;
    const ULONGLONG playerAt = g_playerAt;
    std::memcpy(seen, g_seen, sizeof(seen));
    ReleaseSRWLockShared(&g_playerLock);
    const bool inWorld = playerAt && now - playerAt < 500; // no fresh position: menu or loading, so no light
#ifdef RADIANCE_DEV
    if (inWorld && g_vfxDump.exchange(false)) vfxdump::Run(renderer, at, g_vfxOut.c_str());
#endif
    uint8_t *manager = nullptr, *system = nullptr;
    const bool running = !g_off.load(std::memory_order_relaxed) && inWorld && Peek(renderer, g_layout.manager, manager) && manager &&
                         Peek(manager, kManagerSystem, system) && system;
    if (!running) return RemoveAll(*slot);
    if (slot->manager != manager) { // a new effect manager: the handles kept were the old one's
        *slot = {};
        slot->renderer = renderer, slot->manager = manager, slot->seen = now;
        if (g_sparks) g_sparks[slot-g_kept->slots]={};
        if (g_keptFill) std::memset(g_keptFill->lights[slot - g_kept->slots], 0, sizeof(g_keptFill->lights[0]));
    }

    if (g_effectOf != system) { // a new world's effect system: look the effect up again
        g_effectOf = system;
        g_effect = {};
        if (FindEffect(system, g_effect)) {
            Log("light effect %02x%02x%02x%02x... (intensity @%d, radius @%d, colour @%d, flicker @%d, shadows @%d)", g_effect.guid[0],
                g_effect.guid[1], g_effect.guid[2], g_effect.guid[3], g_effect.intensity, g_effect.radius, g_effect.colour,
                g_effect.flicker, g_effect.shadows);
        } else {
            Log("no light effect of the kind this mod uses is loaded in this game build; no light");
        }
    }
    if (!g_effect.found) return RemoveAll(*slot);
    MapSparkUpdate(*slot,manager,system,now);

    // this player's own
    if (settings.enabled && settings.intensity > 0.0f)
        Place(*slot, slot->own, manager, Look{settings.red, settings.green, settings.blue, settings.intensity, settings.radius, settings.flicker, settings.shadows}, at,
              settings.height);
    else
        Remove(*slot, slot->own);

    // the fill lights another mod asks for (steady, no shadows), whatever this player's own light is set to; else this
    // player's area light: the same kind of grid round the player (5 x 5, 12 m apart, fixed to the world so it does not
    // swim as the player walks, 2.4 m over the player's feet), in the player's colour and brightness
    if (g_keptFill) {
        Light* fill = g_keptFill->lights[slot - g_kept->slots];
        const FillShare* asked = FillAsked();
        uint32_t n = asked ? asked->count : 0;
        for (uint32_t i = 0; i < n; ++i) {
            WorldTransform spot{};
            for (int k = 0; k < 3; ++k) spot.position[k] = static_cast<int64_t>(asked->position[i][k] * 4294967296.0);
            // (the asker's "pad" float: from how far its lights are to be seen, 0 for the effect's own 50 m)
            Place(*slot, fill[i], manager, Look{asked->red, asked->green, asked->blue, asked->intensity, asked->radius, 0.0f, false, asked->pad > 0.0f && asked->pad < 100000.0f ? asked->pad : 0.0f}, spot, 0.0f);
        }
        const bool resting = !settings.areaInFlight && g_inFlight.load(std::memory_order_relaxed);
        if (n == 0 && settings.area && !resting && settings.enabled && settings.intensity > 0.0f) { // (the map stamps an empty ask while its view is shut)
            constexpr int kSide = 5;
            constexpr double kStep = 12.0, kFixed = 4294967296.0;
            constexpr float kAreaHeight = 2.4f;
            const float kAreaRadius = settings.radius < 12.0f ? 12.0f : settings.radius > 60.0f ? 60.0f : settings.radius; // the Range, up to 60 m (floors below)
            // Brightness on a curve: the game's exposure evens out bright light, so at 93 torches a light per 100% the
            // room looked the same from 50% to 300% (2026-11-29, measured: 45 torches a light already looks full). 5 x
            // Brightness^2 torches a light spreads the slider over the whole range: 300% full, 100% half, 10% a glow.
            const float perLight = 5.0f * settings.intensity * settings.intensity;
            const double cx = std::round(double(at.position[0]) / kFixed / kStep) * kStep;
            const double cz = std::round(double(at.position[2]) / kFixed / kStep) * kStep;
            for (int i = 0; i < kSide; ++i)
                for (int j = 0; j < kSide && n < uint32_t(kMaxFill); ++j, ++n) {
                    WorldTransform spot{};
                    spot.position[0] = static_cast<int64_t>((cx + (i - kSide / 2) * kStep) * kFixed);
                    spot.position[1] = at.position[1];
                    spot.position[2] = static_cast<int64_t>((cz + (j - kSide / 2) * kStep) * kFixed);
                    Place(*slot, fill[n], manager,
                          Look{settings.red, settings.green, settings.blue, perLight, kAreaRadius, 0.0f, false}, spot,
                          kAreaHeight);
                }
        }
        for (uint32_t i = n; i < kMaxFill; ++i) Remove(*slot, fill[i]);
#ifdef RADIANCE_DEV
        static uint32_t lastFill = ~0u;
        if (lastFill != n) Log("area: %u fill lights placed (in flight %d)", n, int(g_inFlight.load(std::memory_order_relaxed)));
        lastFill = n;
#endif
    }

    // the other players': each on its player's row while that row is in view
    static sync::Remote remotes[sync::kMaxRemotes];
    AcquireSRWLockShared(&sync::lock);
    std::memcpy(remotes, sync::remotes, sizeof(remotes));
    ReleaseSRWLockShared(&sync::lock);
    for (Light& light : slot->others) { // lights whose player stopped, left view or turned it off
        bool keep = false;
        if (light.owner && settings.showOthers)
            for (const sync::Remote& remote : remotes) keep |= remote.sender == light.owner && remote.on && remote.bound;
        if (!keep) Remove(*slot, light), light.owner = 0;
    }
    if (!settings.showOthers) return;
    for (const sync::Remote& remote : remotes) {
        if (!remote.sender || !remote.on || !remote.bound) continue;
        const Seen* row = nullptr;
        for (const Seen& s : seen)
            if (s.entity == remote.bound && now - s.at < 500) row = &s;
        Light* light = nullptr;
        Light* spare = nullptr;
        for (Light& l : slot->others) {
            if (l.owner == remote.sender) light = &l;
            if (!l.owner && !spare) spare = &l;
        }
        if (!row) { // out of view for now
            if (light) Remove(*slot, *light), light->owner = 0;
            continue;
        }
        if (!light) light = spare;
        if (!light) continue;
        light->owner = remote.sender;
        Place(*slot, *light, manager, Look{float(remote.r), float(remote.g), float(remote.b), remote.intensity, remote.radius, remote.flicker, false},
              row->transform, settings.height);
    }
}

bool SafeUpdate(void* renderer) {
    __try {
        Update(renderer);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void StageHook(void* renderer) {
    {
        greeneye::Lease lease;
        if (lease && !g_broken.load(std::memory_order_relaxed)) {
            StartWatch();
            if (!SafeUpdate(renderer)) {
                g_broken.store(true);
                Log("stopped after a fault while placing the light");
            }
        }
    }
    g_stage(renderer);
}

bool Prepare() {
    g_off.store(true); // the next frame stops the light; the new generation starts its own
    menu::Shutdown();
    if (g_unsaved.exchange(false)) WriteSettings();
    StopWatch();
    if (!g_kept) return true;
    for (const Slot& s : g_kept->slots) {
        bool running = s.own.handle != 0;
        for (const Light& light : s.others) running |= light.handle != 0;
        if (running && GetTickCount64() - s.seen < 1000) return false; // not stopped yet: ask again next frame
    }
    return true;
}
bool Ready() { return true; }
void Resume() { g_off.store(false); }

} // namespace

GREENEYE_MOD_START {
    if (!greeneye::HostHasHooks(host) || !host->find || !host->read || !host->keep) return false;
    greeneye::UseHost(host);
    if (host->side != kGreeneyeClient) return false; // the server has nothing to light
    if (!greeneye::ClaimProcess(L"Radiance", host)) return false;

    {
        layout::Table table(layout::GameSource(host, [](const char* line) { Log("%s", line); }), "Radiance");
        rad_layout::Resolve(table);
        table.Report();
    }
    if (!R.light) {
        Log("the light's parts were not all found in this game version (the lines above say which); Radiance is off until it is updated");
        return false;
    }
    ReadLayout();
    hiddenchat::g_uiClientAt = size_t(R.uiClient);
    g_kept = static_cast<Kept*>(host->keep("radiance.effects.2", sizeof(Kept)));
    if (!g_kept) return false;
    g_mapSpark=static_cast<MapSpark*>(host->keep("greeneye.map-spark.1",sizeof(MapSpark)));
    g_sparks=static_cast<Light*>(host->keep("radiance.map-sparks.1",sizeof(Light)*4));
    g_keptFill = static_cast<KeptFill*>(host->keep("radiance.fill.2", sizeof(KeptFill)));
    g_fxCreate = reinterpret_cast<FxCreateFn>(R.fxCreate);
    g_fxDestroy = reinterpret_cast<FxDestroyFn>(R.fxDestroy);
    g_fxMove = reinterpret_cast<FxMoveFn>(R.fxMove);
    g_fxParameters = reinterpret_cast<FxParametersFn>(R.fxParameters);

    if (host->modDir) {
        kiln_controls::Storage(host->modDir,"radiance");
        kiln_controls::Import(L"radiance.ini");
        g_ini = kiln_controls::saves + L"radiance.ini";
        if (default_ini::WriteIfMissing(g_ini)) Log("radiance.ini was missing; wrote the defaults");
#ifdef RADIANCE_DEV
        g_vfxRequest = std::wstring(host->modDir) + L"vfxdump";
        g_vfxOut = std::wstring(host->modDir) + L"vfxdump.txt";
#endif
        ReadSettings();
    }

    for (int i = 0; i < R.nextCallCount; ++i) {
        uint8_t* call = R.nextCalls[i];
        auto previous = reinterpret_cast<NextFn>(host->redirectCall(call, reinterpret_cast<void*>(&NextHook)));
        if (!previous) {
            Log("could not hook the camera system; no light");
            return false;
        }
        g_next = previous;
    }
    g_isLocal = reinterpret_cast<IsLocalFn>(host->redirectCall(R.localCall, reinterpret_cast<void*>(&IsLocalHook)));
    g_stage = reinterpret_cast<StageFn>(host->redirectCall(R.stage + 3, reinterpret_cast<void*>(&StageHook)));
    if (!g_isLocal || !g_stage) {
        Log("could not hook the frame; no light");
        return false;
    }
    // optional: without the menu the ini alone sets the light; other players' lights need its frame hook
    if (menu::Init(host)) {
        if (R.share) sync::Init(host);
        dusk::Init();
    }
    Log("%s started (effect manager at renderer +0x%x, effect table at +0x%x, player row slot %u)", kVersion, g_layout.manager,
        g_layout.keys, g_transformSlot);
    return true;
}
GREENEYE_MOD_HOT {
    static const GreeneyeHot api{sizeof(GreeneyeHot), Prepare, Ready, Resume};
    return &api;
}

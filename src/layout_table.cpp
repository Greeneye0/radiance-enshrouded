// Radiance's game layout (see layout_table.h). No game state is touched here: only the exe's code and data are read,
// so this file also builds into the offline replay (tools/patchsim/replay).
#include "layout_table.h"

namespace rad_layout {

Layout R{};

namespace {

// ---- the effect system (Auto Loot's flames and Town Portals' far view use the same calls) ----
// create: (out handle, manager, effect GUID, transform, settings: 64 parameter bytes, +0x40 "use these").
constexpr char kFxCreate[] = "48 89 6C 24 10 48 89 74 24 18 48 89 7C 24 20 41 56 48 83 EC 20 48 8B 6A 08 48 8B FA 48 8B 52 28 49 8B "
                             "F1 4D 8B D8 4C 8B F1";
constexpr char kFxDestroy[] = "85 D2 0F 84 ?? ?? ?? ?? 48 8B C4 56 57 48 81 EC E8 00 00 00 48 8B 71 08 48 8B F9 0F B7 CA 48 3B 4F 58 "
                              "0F 83 ?? ?? ?? ?? 48 89 58 08";
constexpr char kFxMove[] = "48 83 EC 28 4D 8B C8 4C 8B D1 85 D2 0F 84 ?? ?? ?? ?? 44 0F B7 C2 4C 3B 41 58 0F 83 ?? ?? ?? ?? 4B 8D 0C "
                           "40 4D 8B 42 50 48 C1 E1 06";
constexpr char kFxParameters[] = "85 D2 0F 84 ?? ?? ?? ?? 48 89 74 24 20 57 48 83 EC 20 48 8B F9 49 8B F0 0F B7 CA 48 3B 4F 58 0F 83 "
                                 "?? ?? ?? ?? 48 89 5C 24 30 48 8D 1C 49 48 C1 E3 06 48 03 5F 50";
// The effect lookup by GUID, called by create; its code names the loaded-effect table's fields.
constexpr char kFxLookup[] = "40 57 48 83 EC 20 4C 8B 5A 08 48 8B FA 4C 8B 12 49 8B C3 49 0B C2 4C 8B C9 0F 84 ?? ?? ?? ?? 83 B9 ?? ?? "
                             "00 00 00 48 89 5C 24 30 48 8B 99 ?? ?? 00 00";
// The frame's staging call (mov rcx, r12; call stage; cmp qword [r12+0xa38], 0): also the map mod's and Find's.
constexpr char kStage[] = "49 8B CC E8 ?? ?? ?? ?? 49 83 BC 24 38 0A 00 00 00 74";
// The ECS row iterator and the one-compare "entity is the local player" function.
constexpr char kNext[] = "40 57 48 83 EC 20 4C 8B 01 48 8B FA 8B 41 08 4C 8B C9 49 3B 80 ?? 08 00 00";
constexpr char kIsLocal[] = "39 4A 04 0F 94 C0 C3";
constexpr char kSystemName[] = "player_camera_transform";

// ---- the UI ----
constexpr char kPlay[] = "4C 8B DC 55 49 8D AB E8 FD FF FF 48 81 EC 10 03 00 00"; // doPlayStateUi
constexpr char kSlider[] = "40 55 53 56 57 41 55 41 56 48 8D AC 24 ?? FA FF FF 48 81 EC ?? 06 00 00";
// doSettingOptionWidget<bool>: its prologue is shared by every copy, so it is found through a Settings screen's call
// of it (the flag stores after the call tell that one from the others), as Auto Loot finds it.
constexpr char kOptionCall[] = "48 8D 8D ?? ?? 00 00 E8 ?? ?? ?? ?? 0F B6 8D ?? ?? 00 00 44 0A ?? 8B C1 80 E1 01 D1 E8 24 01 41 88 4E 15";
constexpr char kImage[] =
    "48 89 5C 24 08 48 89 74 24 10 57 48 83 EC 60 41 0F 10 10 33 C0 C7 44 24 30 97 69 E8 F9 48 89 44 24 34 48 8B D9 49 8B 48 08 "
    "48 8B FA 89 44 24 3C 66 48 0F 7E D0 48 0B C8 0F 10 44 24 30 0F 11 54 24 40 0F 11 44 24 50 75 ?? 48 83 C3 10 EB ?? 48 8B 43 "
    "10 48 8D 54 24 40 48 83 C3 10 45 33 C0";
constexpr char kButtonOld[] = "48 8B C4 48 89 58 18 55 56 57 48 8D A8 08 FD FF FF 48 81 EC E0 03 00 00";
constexpr char kButtonNew[] = "48 8B C4 55 53 48 8D A8 ?? ?? FF FF 48 81 EC ?? ?? 00 00 48 89 70 18 48 8B D9 48 89 78 20 48 8B F2";

// ---- hidden chat ----
constexpr char kAppend[] = "40 55 56 41 54 41 55 41 57 48 83 EC 30 49 8B 41 08 33 ED";
constexpr char kSend[] = "4C 8B DC 55 56 57 49 8D AB ?? ?? FF FF 48 81 EC ?? ?? 00 00 0F B6 02 48 8B F2 FF";
// cmp byte [rdi+allowed], 0 / jne / cmp byte [rdx+1], 4 in the chat command: the game client's "text chat allowed" byte.
constexpr char kChatAllowed[] = "80 BF ?? ?? ?? ?? 00 75 ?? 80 7A 01 04";
// The one place the chat command appends to the client's own store (mov rdx, [rdi + store] / ... / call), rdi the game
// client, just after the permission check (0x42 bytes on every build 10-20 to 12-03).
constexpr char kStoreSite[] = "48 8B 97 ?? ?? ?? ?? 89 4C 24 20 48 8D 8D ?? ?? ?? ?? E8 ?? ?? ?? ??";
// The game's own push of a chat command: mov byte [rsi], id (0x74 up to 11-04, 0x78 since 12-01), then its type at +1,
// the text at +2 (copied with its u16 length in front of the two u32 fields at the end).
constexpr char kChatPush[] = "C6 06 ?? 8D 87 ?? ?? ?? ?? 89 45 40 48 8B 55 10 48 FF C2 48 89 54 24 50";
constexpr char kChatTail[] = "48 8D 4E 02 44 88 7E 01 49 8B D4 E8 ?? ?? ?? ?? 8B 44 24 70 89 86 ?? ?? ?? ?? B0 01 89 9E ?? ?? ?? ??";

// ---- finders over the exe (through the source, so they also run offline) ----
struct Field {
    const char* text;
    uint64_t length;
};
struct Span {
    const void* data;
    uint64_t count;
};
template <class T> T Rd(const void* p, size_t off) { T v; memcpy(&v, static_cast<const uint8_t*>(p) + off, sizeof(v)); return v; }

// The camera system's descriptor in .rdata ({name, length}, function at +0x10, its read list {Field*, count} at +0x38):
// its function, and a component's place among those it reads (the row holds the system first).
bool FindSystem(const layout::Table& t, const char* component, uint8_t*& function, unsigned& slot, char* why, size_t whySize)
{
    uint8_t *rdata, *text;
    size_t rdataSize, textSize;
    const auto& s = t.Src();
    if (!t.Section(".rdata", rdata, rdataSize) || !t.Section(".text", text, textSize)) return snprintf(why, whySize, "no sections"), false;
    auto inImage = [&](const void* p, size_t n) {
        const auto at = reinterpret_cast<uintptr_t>(p), from = reinterpret_cast<uintptr_t>(s.base);
        return at >= from && at - from <= s.size - n;
    };
    auto named = [&](const Field& f, const char* name) {
        return f.length == strlen(name) && inImage(f.text, f.length) && memcmp(f.text, name, f.length) == 0;
    };
    int found = 0;
    for (size_t off = 0; off + 0x48 <= rdataSize; off += 8) {
        const uint8_t* p = rdata + off;
        if (!named(Rd<Field>(p, 0), kSystemName)) continue;
        auto* fn = Rd<uint8_t*>(p, 0x10);
        if (fn < text || fn >= text + textSize) continue;
        const Span reads = Rd<Span>(p, 0x38);
        if (reads.count == 0 || reads.count > 32 || !inImage(reads.data, reads.count * sizeof(Field))) continue;
        for (unsigned i = 0; i < reads.count; ++i) {
            if (!named(Rd<Field>(reads.data, i * sizeof(Field)), component)) continue;
            if (found++ && (function != fn || slot != 1 + i)) return snprintf(why, whySize, "two different definitions"), false;
            function = fn;
            slot = 1 + i;
        }
    }
    if (!found) snprintf(why, whySize, "the system's descriptor was not found");
    return found > 0;
}

// Every "call rel32" to target from inside the function at owner.
int CallsFrom(const layout::Table& t, const std::vector<uint8_t>& code, uint8_t* text, uint8_t* owner, const uint8_t* target, uint8_t** out,
              int max)
{
    int n = 0;
    for (size_t i = 0; i + 5 <= code.size(); ++i) {
        if (code[i] != 0xE8) continue;
        int32_t d;
        memcpy(&d, &code[i + 1], 4);
        if (text + i + 5 + d != target || t.FunctionOf(text + i) != owner) continue;
        if (n < max) out[n] = text + i;
        ++n;
    }
    return n;
}

// The renderer's own "stop this effect": mov rcx, [reg + disp32]; mov edx, reg; call destroy. Every caller agrees.
int64_t ManagerOffset(const std::vector<uint8_t>& code, uint8_t* text, const uint8_t* destroy)
{
    int64_t found = -1;
    for (size_t i = 9; i + 5 <= code.size(); ++i) {
        if (code[i] != 0xE8) continue;
        int32_t d;
        memcpy(&d, &code[i + 1], 4);
        if (text + i + 5 + d != destroy) continue;
        const uint8_t* p = &code[i - 9];
        if ((p[0] & 0xFB) != 0x48 || p[1] != 0x8B || (p[2] & 0xF8) != 0x88 || p[7] != 0x8B) continue;
        uint32_t disp;
        memcpy(&disp, p + 3, 4);
        if (found >= 0 && found != int64_t(disp)) return -1;
        found = disp;
    }
    return found > 0 && found < 0x10000 ? found : -1;
}

// The UI root: every "mov rax, [rip+disp]; mov rcx, [rax+0xd0]" in the game loads the same pointer (two at least).
void** FindRoot(const std::vector<uint8_t>& code, uint8_t* text)
{
    static const uint8_t kTail[] = {0x48, 0x8B, 0x88, 0xD0, 0x00, 0x00, 0x00};
    uint8_t* found = nullptr;
    int matches = 0;
    for (size_t i = 0; i + 14 <= code.size(); ++i) {
        if (code[i] != 0x48 || code[i + 1] != 0x8B || code[i + 2] != 0x05 || memcmp(&code[i + 7], kTail, sizeof(kTail)) != 0) continue;
        int32_t disp;
        memcpy(&disp, &code[i + 3], 4);
        uint8_t* target = text + i + 7 + disp;
        if (found && target != found) return nullptr;
        found = target;
        ++matches;
    }
    return matches >= 2 ? reinterpret_cast<void**>(found) : nullptr;
}

// The slider's "print the text at +0x58" value format (2 up to 11-04, 1 since 12-01): from doSettingSlider's switch
// on +0x4c, the case that loads the text (movups xmm0, [r14+0x58]) right after the switch's jmp rcx; its number is its
// table index plus the bias the switch takes off first (add eax, -2 / dec eax). 0 when not found.
uint32_t ReadTextFormat(const layout::Table& t, uint8_t* fn)
{
    const auto& s = t.Src();
    if (!fn) return 0;
    std::vector<uint8_t> code(0x2400);
    s.read(fn, code.data(), code.size());
    static const uint8_t site[] = {0xFF, 0xE1, 0x41, 0x0F, 0x10, 0x46, 0x58}; // jmp rcx; movups xmm0, [r14+0x58]
    size_t siteAt = 0;
    int found = 0;
    for (size_t i = 48; i + sizeof(site) <= code.size(); ++i)
        if (!memcmp(&code[i], site, sizeof(site))) siteAt = i, ++found;
    if (found != 1) return 0;
    int bias = -1;
    int32_t table = 0;
    for (size_t i = siteAt - 48; i < siteAt; ++i) {
        if (code[i] == 0x83 && code[i + 1] == 0xC0) bias = -static_cast<int8_t>(code[i + 2]); // add eax, -n
        if (code[i] == 0xFF && code[i + 1] == 0xC8) bias = 1;                                  // dec eax
        if (code[i] == 0x8B && code[i + 1] == 0x8C && code[i + 2] == 0x82) memcpy(&table, &code[i + 3], 4);
    }
    if (bias < 0 || bias > 4 || table <= 0 || uint64_t(table) + 32 > s.size) return 0;
    const uint8_t* target = fn + siteAt + 2; // the movups
    for (int k = 0; k < 8; ++k) {
        int32_t entry = 0;
        s.read(s.base + table + 4 * k, &entry, 4);
        if (s.base + entry == target) return static_cast<uint32_t>(k + bias);
    }
    return 0;
}

// fn still holds every pattern in its first span bytes (a widget's settings struct is not reflected: a build that
// changes one changes these instructions too, and the panel is then drawn without that widget).
bool Uses(const layout::Table& t, uint8_t* fn, std::initializer_list<const char*> patterns, const char*& missing, size_t span = 0x2000)
{
    for (const char* p : patterns)
        if (!fn || t.CountIn(fn, span, p) < 1) return missing = p, false;
    return true;
}

} // namespace

void Resolve(layout::Table& t)
{
    t.Declare("light", "the light");
    t.Declare("flight", "the area light rests in flight");
    t.Declare("dusk", "dusk to dawn");
    t.Declare("share", "other players' lights");
    t.Declare("shareAll", "sharing on servers with text chat off");
    t.Declare("keys", "the hotkeys");
    t.Declare("typing", "hotkeys pause while typing");
    t.Declare("menu", "the menu");
    t.Declare("words", "the game's own words in the menu");
    t.Declare("native", "the game's Settings widgets in the menu");
    t.Declare("frame", "the dialog frame in the menu");
    t.Declare("button", "the stone Close button");
    const auto& s = t.Src();
    char why[96] = "";

    // ---- the light ----
    R.fxCreate = t.Function("fx.create", "light", kFxCreate);
    R.fxDestroy = t.Function("fx.destroy", "light", kFxDestroy);
    R.fxMove = t.Function("fx.move", "light", kFxMove);
    R.fxParameters = t.Function("fx.parameters", "light", kFxParameters);
    R.fxLookup = t.Function("fx.lookup", "light", kFxLookup);
    R.stage = t.Function("frame.stage", "light", kStage);
    R.next = t.Function("ecs.next", "light", kNext);
    R.isLocal = t.Function("ecs.isLocal", "light", kIsLocal);
    // the effect manager's fields: in the signatures' own bytes (a change makes the signature miss)
    R.managerSystem = t.Imm("fx.manager.system", "light", kFxCreate, 24, 1, 1, 0xff);
    R.managerFree = t.Imm("fx.manager.free", "light", kFxCreate, 31, 1, 1, 0xff);
    R.managerEntryCount = t.Imm("fx.manager.entryCount", "light", kFxMove, 25, 1, 1, 0xff);
    R.managerEntries = t.Imm("fx.manager.entries", "light", kFxMove, 39, 1, 1, 0xff);
    const uint64_t shift = t.Imm("fx.entry.shift", "light", kFxMove, 43, 1, 4, 8); // index * 3 << shift
    R.entrySize = t.Derived("fx.entry.size", "light", shift ? int64_t(3) << shift : -1, "no entry stride");
    // the instance's handle (its liveness check): cmp [entry + n], edx in move and in destroy, which must agree
    R.entryHandle = t.At("fx.entry.handle", "light", R.fxMove, 0x2C, "42 39 54 01", 4, 1, 1, 0xff);
    const uint64_t handleInDestroy = t.At("fx.entry.handle.destroy", "light", R.fxDestroy, 0x3C, "39 53", 2, 1, 1, 0xff);
    t.Check("fx.entry.handle", R.entryHandle == handleInDestroy, "move and destroy check the handle at different places");
    // the loaded-effect record's stride: lea rcx, [rbx + rbx*2]; shl rcx, n in the lookup
    const uint64_t recordShift = t.At("fx.record.shift", "light", R.fxLookup, 0xEC, "48 8D 0C 5B 48 C1 E1", 7, 1, 4, 8);
    R.recordSize = t.Derived("fx.record.size", "light", recordShift ? int64_t(3) << recordShift : -1, "no record stride");
    // the loaded-effect table: displacements at checked places inside the lookup
    R.capacity = t.At("fx.table.capacity", "light", R.fxLookup, 0x2B, "48 8B 99", 3, 4, 1, 0xffff);
    R.bitmap = t.At("fx.table.bitmap", "light", R.fxLookup, 0x42, "4C 8B B1", 3, 4, 1, 0xffff);
    R.keys = t.At("fx.table.keys", "light", R.fxLookup, 0x6E, "49 8B B1", 3, 4, 1, 0xffff);
    R.values = t.At("fx.table.values", "light", R.fxLookup, 0xCF, "49 8B 81", 3, 4, 1, 0xffff);
    R.records = t.At("fx.table.records", "light", R.fxLookup, 0xE5, "49 8B B9", 3, 4, 1, 0xffff);
    // create: its call of the lookup, the records it reads (must be the lookup's), and the fields of its arguments
    uint8_t* toLookup = R.fxCreate ? t.CallTarget(R.fxCreate + 0x10A) : nullptr;
    t.Derived("fx.create.callsLookup", "light", toLookup && toLookup == R.fxLookup ? 1 : -1, "create no longer calls the lookup there");
    const uint64_t createRecords = t.At("fx.create.records", "light", R.fxCreate, 0x118, "48 8B 85", 3, 4, 1, 0xffff);
    t.Check("fx.create.records", createRecords == R.records, "create reads another table than the lookup");
    t.At("fx.create.transform", "light", R.fxCreate, 0xCF, "0F 11 43", 3, 1, 1, 0xff);
    R.useParameters = t.At("fx.settings.useParameters", "light", R.fxCreate, 0x123, "80 7E ?? 00", 2, 1, 1, 0xff);
    t.Check("fx.settings.useParameters", R.useParameters == 64, "the \"use these\" byte is not right after the 64 parameter bytes");
    R.recordResource = t.At("fx.record.resource", "light", R.fxCreate, 0x127, "48 8B 54 01", 4, 1, 1, 0xff);
    t.At("fx.create.parameters", "light", R.fxCreate, 0x131, "0F 11 43", 3, 1, 1, 0xff);
    const uint64_t createDefaults = t.At("fx.create.defaults", "light", R.fxCreate, 0x15A, "0F 10 42", 3, 1, 1, 0xff);
    // keen::VfxResource and its parameter descriptions, by name
    const char* VR = "keen::VfxResource";
    const char* VD = "keen::VfxUserEffectParameterDescription";
    R.resourceParticles = t.Field("vfx.resource.particles", "light", VR, "particles");
    R.resourceParameters = t.Field("vfx.resource.parameters", "light", VR, "parameters");
    R.resourceDefaults = t.Field("vfx.resource.defaults", "light", VR, "defaultParameterData");
    t.Check("fx.create.defaults", createDefaults == R.resourceDefaults, "create copies the defaults from another place");
    R.descriptionSize = t.Size("vfx.description.size", "light", VD);
    R.descriptionType = t.Field("vfx.description.typeId", "light", VD, "typeId");
    R.descriptionRange = t.Field("vfx.description.dataRange", "light", VD, "dataRange");
    const uint64_t block = t.Size("vfx.parameterBlock.size", "light", "keen::VfxUserEffectParameterDataBlock");
    t.Check("vfx.parameterBlock.size", block == 64, "the parameter block is not 64 bytes");
    const uint64_t transform = t.Size("game.WorldTransform.size", "light", "keen::WorldTransform");
    t.Check("game.WorldTransform.size", transform == 56, "keen::WorldTransform is not 56 bytes");

    uint8_t* text = nullptr;
    size_t textSize = 0;
    std::vector<uint8_t> code;
    if (t.Section(".text", text, textSize)) {
        code.resize(textSize);
        s.read(text, code.data(), textSize);
    }
    R.manager = t.Derived("fx.renderer.manager", "light", R.fxDestroy && !code.empty() ? ManagerOffset(code, text, R.fxDestroy) : -1,
                          "the renderer's calls of destroy disagree or were not found");
    unsigned slot = 0;
    uint8_t* system = nullptr;
    const bool haveSystem = FindSystem(t, "RenderTransform", system, slot, why, sizeof(why));
    R.system = haveSystem ? system : nullptr;
    t.Derived("ecs.system", "light", haveSystem ? int64_t(system - s.base) : -1, why);
    R.transformSlot = slot;
    t.Derived("ecs.transformSlot", "light", haveSystem && slot >= 1 && slot <= 8 ? int64_t(slot) : -1, "RenderTransform is not read by the system");
    R.nextCallCount = R.system && R.next ? CallsFrom(t, code, text, R.system, R.next, R.nextCalls, 8) : 0;
    t.Derived("ecs.system.nextCalls", "light", R.nextCallCount >= 1 && R.nextCallCount <= 8 ? R.nextCallCount : -1,
              "the camera system's row calls are not 1 to 8");
    uint8_t* local[2]{};
    const int locals = R.system && R.isLocal ? CallsFrom(t, code, text, R.system, R.isLocal, local, 2) : 0;
    R.localCall = locals == 1 ? local[0] : nullptr;
    t.Derived("ecs.system.localCall", "light", locals == 1 ? 1 : -1, "the camera system's player check is not one call");
    const uint64_t at = t.Field("ecs.renderTransform.transform", "light", "keen::ecs::RenderTransform", "transform");
    t.Check("ecs.renderTransform.transform", at == 0, "the WorldTransform is no longer at the start of RenderTransform");

    // ---- the area light rests in flight: the movement state the same system reads ----
    t.Requires("flight", "light");
    unsigned moveSlot = 0;
    uint8_t* moveSystem = nullptr;
    const bool haveMove = FindSystem(t, "DynamicNetworkLocomotion", moveSystem, moveSlot, why, sizeof(why)) && moveSystem == system;
    R.locomotionSlot = haveMove ? moveSlot : 0;
    t.Derived("ecs.locomotionSlot", "flight", haveMove && moveSlot >= 1 && moveSlot <= 8 ? int64_t(moveSlot) : -1,
              "DynamicNetworkLocomotion is not read by the camera system");
    const char* MOVE = "keen::ecs::DynamicNetworkLocomotion";
    const char* STATE = "keen::ecs::LocomotionState";
    R.locomotionState = t.Field("ecs.locomotion.state", "flight", MOVE, "state");
    const uint64_t stateSize = t.Size("ecs.locomotionState.size", "flight", STATE);
    t.Check("ecs.locomotionState.size", stateSize == 1, "the movement state is no longer one byte");
    R.stateFalling = t.Enum("ecs.locomotionState.Falling", "flight", STATE, "Falling");
    R.stateFlying = t.Enum("ecs.locomotionState.Flying", "flight", STATE, "Flying");
    R.stateGliding = t.Enum("ecs.locomotionState.HangGliding", "flight", STATE, "HangGliding");

    // ---- the in-game UI pass, the root, the HUD screen ----
    R.play = t.Function("ui.play", "keys,menu,dusk,share", kPlay);
    R.root = code.empty() ? nullptr : FindRoot(code, text);
    t.Derived("ui.root", "keys,menu,dusk,share", R.root ? int64_t(reinterpret_cast<uint8_t*>(R.root) - s.base) : -1,
              "the UI root's loads disagree or were not found");
    R.rootOwner = R.root ? 0xd0 : 0; // part of the root scan's pattern (another number: the root is not found)
    t.Derived("ui.root.owner", "keys,menu,dusk,share", R.root ? 0xd0 : -1, "pinned by the root scan");
    R.ownerClient = t.Fixed("ui.owner.client", "keys,menu,dusk,share", 0x38, "*(UI owner) + 0x38 = the UI client; no code site found yet");
    R.uiScreen = t.Code("ui.client.screen", "keys", "80 BB ?? ?? ?? ?? 30 74 ?? 45 32 F6", 2, "80 BF ?? ?? ?? ?? 01 75 ?? 4D 85 C0", 2);
    const uint64_t playing = t.Enum("ui.hudScreen.InGame", "keys", "keen::HudScreenType", "InGame");
    R.screenPlaying = int(playing);
    t.Check("ui.hudScreen.InGame", playing > 0 && playing <= 64, "InGame out of range");
    // the game's text editor sets this byte of the UI owner while a field has the keyboard (0x2fe70 up to 11-04)
    R.textInput = t.Code("ui.owner.textInput", "typing", "8D 83 ?? ?? ?? ?? 0F 10 81 ?? ?? ?? ??", 2, "8D 81 ?? ?? ?? ?? 48 0F 45 D0 40 38 32", 2);
    R.rootBundle = t.Fixed("ui.root.bundle", "menu", 0xc8, "G + 0xc8 = keen::FbUiBundle; no code site found yet");

    // ---- the panel: own drawing ----
    R.uiBegin = t.Function("ui.begin", "menu", "40 53 48 83 EC 20 48 8B 05 ?? ?? ?? ?? 48 8B D9 45 33 C0");
    R.uiEnd = t.Function("ui.end", "menu", "48 89 5C 24 18 48 89 74 24 20 57 48 83 EC 60 80 79 20 00");
    R.uiSetSize = t.Function("ui.setSize", "menu", "48 89 54 24 08 0F 57 C0 F3 0F 10 54 24 08");
    R.uiBeginLayer = t.Function("ui.beginLayer", "menu",
                                "48 89 5C 24 08 48 89 74 24 10 57 48 83 EC 50 48 8B 05 ?? ?? ?? ?? 45 8B D9 44 8B 8C 24 80 00 00 00 41 0F B6 D8");
    R.uiEndLayer = t.Function("ui.endLayer", "menu",
                              "40 53 48 83 EC 20 48 89 74 24 38 48 8B D9 48 8B 35 ?? ?? ?? ?? 48 89 7C 24 40 48 8B 79 10 48 8B 09 E8");
    R.uiNamed = t.Function("ui.named", "menu",
                           "48 89 5C 24 08 57 48 83 EC 20 48 8B 05 ?? ?? ?? ?? 48 8B F9 48 8B DA 45 33 C0 48 8B 52 10 48 8B 48 18 48 89 0F 48 C7 47");
    R.uiOpaque = t.Function("ui.opaque", "menu",
                            "40 53 48 83 EC 20 F3 0F 10 0D ?? ?? ?? ?? 48 8B D9 48 8B 49 08 0F 28 C1 0F 14 C1 66 48 0F 7E C2 E8");
    R.uiBeginLabel = t.Function("ui.beginLabel", "menu", "48 89 5C 24 08 48 89 74 24 10 48 89 7C 24 18 41 56 48 83 EC 50 48 8B DA 41 0F B6 F9");
    R.uiEndLabel = t.Function("ui.endLabel", "menu", "40 55 56 57 48 8D 6C 24 B9 48 81 EC F0 00 00 00 0F 29 BC 24 B0 00 00 00");
    R.uiDraw = t.Function("ui.drawImage", "menu", "4D 8B 09 45 8B 00 E9 ?? ?? ?? ?? CC");
    const char* B = "keen::FbUiBundle";
    R.styleDefault = t.FieldIn("bundle.defaultStyle", "menu", B, "keen::FbUiCharacterStyles", "defaultStyle");
    t.Fixed("ui.widget.position", "menu", 0x70, "widget handle + 0x70: packed x, y (written); not in the game's types");
    t.Fixed("ui.widget.rect", "menu", 0x114, "widget handle + 0x114: screen rect; not in the game's types");
    t.Fixed("ui.label.frame", "menu", 0x3d, "label frame +0x3d, +0xb0 colour, +0xb4 alpha (our stack buffer); not in the game's types");
    t.Fixed("ui.label.align", "menu", 0x6c, "label handle +0x6c alignment, +0x90 anchor (written); not in the game's types");
    R.styleColour = t.Field("ui.style.color", "menu", "keen::UiCharacterStyle", "color");
    // the game's own words (optional)
    R.uiLoca = t.Function("ui.loca", "words", "48 89 5C 24 10 48 89 74 24 18 55 57 41 55 41 56 41 57 48 8D AC 24 F0 F8 FF FF");
    R.wordLegendary = t.FieldIn("bundle.rarityLegendary", "words", B, "keen::FbUiLocaRpgTerms", "rarityLegendary");
    R.wordOn = t.FieldIn("bundle.settingOn", "words", B, "keen::FbUiLocaMenuSettings", "settingOn");
    R.wordOff = t.FieldIn("bundle.settingOff", "words", B, "keen::FbUiLocaMenuSettings", "settingOff");
    R.wordBrightness = t.FieldIn("bundle.brightness", "words", B, "keen::FbUiLocaMenuSettings", "brightness");
    R.wordClose = t.FieldIn("bundle.close", "words", B, "keen::FbUiLocaUiActionLabels", "close");

    // ---- the panel: the game's Settings widgets ----
    R.slider = t.Function("ui.slider", "native", kSlider);
    uint8_t* optionCall = s.find ? s.find(kOptionCall) : nullptr;
    R.option = optionCall ? t.CallTarget(optionCall + 7) : nullptr;
    t.Derived("ui.option", "native", R.option ? int64_t(R.option - s.base) : -1, "the Settings screen's call was not found");
    R.nineSlice = t.Function("ui.nineSlice", "native", "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 20 57 48 83 EC 30 48 8B F2");
    R.uiCtx = t.Function("ui.ctx", "native", "48 8B 05 ?? ?? ?? ?? C3 CC CC CC CC CC CC CC CC 4C 8B 41 28");
    R.image = t.Function("ui.image", "native", kImage);
    R.boxBackground = t.FieldIn("bundle.box.background", "native", B, "keen::FbUiFancyBox", "backgroundShape");
    R.boxFrame = t.FieldIn("bundle.box.frame", "native", B, "keen::FbUiFancyBox", "frame");
    R.boxFrameColour = t.FieldIn("bundle.box.frameColor", "native", B, "keen::FbUiFancyBox", "frameColor");
    R.boxBackgroundColour = t.FieldIn("bundle.box.backgroundColor", "native", B, "keen::FbUiFancyBox", "backgroundColor");
    R.heading = t.FieldIn("bundle.header1", "native", B, "keen::FbUiMenuCharacterStyles", "header1");
    const uint64_t button = t.FieldIn("bundle.button", "native", B, "keen::FbUiMenuButton", "standaloneSmall");
    const char* BT = "keen::FbUiMenuButtonTextures";
    const uint64_t bg = t.FieldIn("bundle.button.background", "native", BT, BT, "background");
    const uint64_t glow = t.FieldIn("bundle.button.backGlow", "native", BT, BT, "backGlow");
    const uint64_t ornament = t.FieldIn("bundle.button.ornament", "native", BT, BT, "ornament");
    R.buttonBackground = button + bg, R.buttonGlow = button + glow, R.buttonOrnament = button + ornament;
    R.buttonOrnamentTint = t.FieldIn("bundle.button.ornamentTint", "native", B, "keen::FbUiMenuButton", "ornamentTint");
    R.buttonLabel = t.FieldIn("bundle.button.labelStyle", "native", B, "keen::FbUiMenuButton", "labelStyle");
    R.highlightColour = t.FieldIn("bundle.highlight", "native", B, "keen::FbUiMenu", "basicWidgetColorHighlighted");
    R.gradient = t.FieldIn("bundle.gradient", "native", B, "keen::FbUiGradients", "alphaToLeftRight");
    R.separator = t.FieldIn("bundle.separator", "native", B, "keen::FbUiPrimitives", "separatorLineHorizontal");
    R.nineSliceBorder = t.FieldIn("ui.nineSlice.border", "native", "keen::UiNineSliceTexture", "keen::UiNineSliceTexture", "border");
    R.rowBackground = t.FieldIn("bundle.row.background", "native", B, "keen::FbUiMenu", "basicWidgetBackground");
    R.rowColour = t.FieldIn("bundle.row.color", "native", B, "keen::FbUiMenu", "basicWidgetColor");
    R.outline = t.FieldIn("bundle.row.outline", "native", B, "keen::FbUiMenu", "basicWidgetHighlightOutline");
    const char* miss = "";
    t.Derived("ui.slider.fields", "native",
              Uses(t, R.slider, {"F3 41 0F 10 4E 34", "41 0F B6 4E 38", "41 38 7E 3D", "41 8B 46 40", "F3 41 0F 59 4E 44", "41 38 4E 48",
                                 "41 8B 46 4C", "41 0F 10 46 58"}, miss) ? 1 : -1, "doSettingSlider no longer reads a field we fill");
    t.Derived("ui.option.fields", "native", Uses(t, R.option, {"44 0F B6 ?? 00 0C 00 00", "80 BF 3C 0C 00 00 00"}, miss) ? 1 : -1,
              "doSettingOptionWidget no longer reads a field we fill");
    t.Fixed("ui.slider.min", "native", 0x30, "slider settings: label +0x00, min +0x30 (our stack buffer); not read by a checked instruction");
    t.Fixed("ui.option.choices", "native", 0x30, "option settings: choice stride 0x30, label +0x08, row label +0xc08, arrows +0xc3a; unchecked");
    R.textFormat = ReadTextFormat(t, R.slider);
    t.Derived("ui.slider.textFormat", "native", R.textFormat ? int64_t(R.textFormat) : -1, "the slider's switch was not decoded");
    // the settings rows' key-hint list in the UI owner (16 entries; its count byte after them)
    const uint64_t entry = t.Code1("ui.hint.entry", "native", "48 FF C6 49 83 C6 ?? 49 3B 74 24 08", 6, 1, 0x40, 0x80);
    R.hintList = t.Code1("ui.hint.list", "native", "8D ?? ?? ?? ?? ?? 48 05 ?? ?? 01 00 4C 89", 2);
    const uint64_t count = t.Code("ui.hint.count", "native", "8D 86 ?? ?? ?? ?? 4D 85 FF 48 0F 45 C8", 2, "8D 81 ?? ?? ?? ?? 48 0F 45 D0 44 88 2A", 2);
    t.Check("ui.hint.count", count == R.hintList + 16 * entry, "the count byte is not after 16 entries");
    R.hintCount = count - R.hintList;
    // optional: the dialog frame and the stone button
    R.fancyBox = t.Function("ui.fancyBox", "frame", "48 8B C4 55 41 56 48 8D A8 B8 FE FF FF 48 81 EC 38 02 00 00 48 89 58 20");
    t.Derived("ui.fancyBox.fields", "frame", Uses(t, R.fancyBox, {"F3 0F 10 46 04", "80 7E 60 00", "40 38 BE 98 00 00 00", "40 38 BE B4 00 00 00"},
                                                 miss) ? 1 : -1, "the dialog frame no longer reads its parameters");
    t.Fixed("ui.fancyBox.style", "frame", 8, "fancy box parameters +0 = 8 (full frame); no code site found yet");
    R.oldButton = s.find && s.find(kButtonOld);
    R.doButton = t.FunctionAny("ui.doButton", "button", {kButtonOld, kButtonNew});
    t.Derived("ui.doButton.fields", "button",
              (R.oldButton ? Uses(t, R.doButton, {"80 7B 09 00", "80 7B 0A 00", "80 7B 0B 00", "8B 4B 0C", "48 8D 53 1C"}, miss)
                           : Uses(t, R.doButton, {"40 38 7B 09", "40 38 7B 0A", "40 38 7B 0B", "40 38 7B 0C", "48 8D 53 1C", "8B 4B 10"}, miss))
                  ? 1 : -1, "the button no longer reads its settings");
    t.Fixed("ui.doButton.layout", "button", 0x78, "button settings +0x04..+0x58, label +0x78 (our stack buffer); partly checked");

    // ---- shared lights: hidden chat (type 255 lines) ----
    R.chatAppend = t.Function("chat.append", "share", kAppend);
    R.chatSend = t.Function("chat.send", "share", kSend);
    R.sendChat = t.Imm("chat.command.id", "share", kChatPush, 2, 1, 1, 0xff);
    const uint64_t tail = t.Imm("chat.command.tail", "share", kChatTail, 30, 4, 0x100, 0x1000);
    R.chatTextLength = t.Derived("chat.command.textLength", "share", tail ? int64_t(tail) - 2 : -1, "no command tail");
    R.chatAllowed = t.Code1("chat.allowed", "shareAll", kChatAllowed, 2, 4, 1, 0x800000);
    R.clientStore = t.Code1("chat.clientStore", "share", kStoreSite, 3, 4, 1, 0xffff);
    {
        uint8_t* site = s.find ? s.find(kStoreSite) : nullptr;
        uint8_t* check = s.find ? s.find(kChatAllowed) : nullptr;
        t.Check("chat.clientStore", site && check && site > check && site - check < 0x100, "the store read is not next to the chat check");
    }
    R.uiClient = t.Fixed("client.uiClient", "share,dusk", 0x1f0, "game client + 0x1f0 = the UI client; no code site found yet");

    // ---- dusk to dawn: the game client's Daytime (0x4671e0 up to 11-04) ----
    R.daytime = t.Code("client.daytime", "dusk", "89 9E ?? ?? ?? ?? 48 85 D2 74 ?? 49 8B 0E", 2, "89 87 ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8B 57 50", 2);
    R.daySunrise = t.Fixed("daytime.sunrise", "dusk", 0x28, "not reflected; every reading is checked (sunrise < sunset < a day)");
    R.daySunset = t.Fixed("daytime.sunset", "dusk", 0x30, "not reflected; every reading is checked");
    R.dayNow = t.Fixed("daytime.now", "dusk", 0x48, "not reflected; every reading is checked");

    R.light = t.On("light");
    R.flight = t.On("flight");
    R.dusk = t.On("dusk");
    R.share = t.On("share");
    R.shareAll = t.On("shareAll");
    R.hotkeys = t.On("keys");
    R.typing = t.On("typing");
    t.Requires("menu", "keys");
    R.menu = t.On("menu");
    R.words = t.On("words");
    t.Requires("native", "menu");
    R.native = t.On("native");
    R.frame = t.On("frame");
    R.button = t.On("button");
}

} // namespace rad_layout

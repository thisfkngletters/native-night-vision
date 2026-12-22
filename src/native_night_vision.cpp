// Native Night Vision: a Kerosene addon for GTA VI (made for the 1.0.2.1 Xbox build under Vodka).
// Goes in Vodka's mods folder (C:\VODKA\mods), next to Kerosene.asi and ViceHook.dll. Shows under Kerosene > Addons.
//
// How it works:
//  - Night vision is the game's "EquipmentNightVision" time-cycle modifier (ViceHook's timecycleSet). The native
//    SET_NIGHTVISION does nothing in this game.
//  - Styles recolour it by holding the filter's post-processing colour variables (postfx_correct_col, postfx_shift_col
//    and the three postfx_grad_*_col), which this game has (checked in ViceHook.log).
//  - Strength is the filter's own blend (100% as designed, less fades it out, more exaggerates it). Exposure adds to its
//    postfx_exposure; Bloom, Noise and Noise Size scale its postfx_intensity_bloom, postfx_noise and postfx_noise_size.
//  - Hold Ctrl+N or d-pad left for the chosen time (0 = on press). The d-pad does nothing in vehicles (radio), with
//    Kerosene's menu open or with another button held.
//  - Goggles Only: it only turns on with night vision goggles on, and turns off when they come off.
//  - Sounds: NativeNightVision\on.wav and off.wav next to the .asi (MP3 too) play when it turns on and off.
//
// ViceHook's functions are looked up at start (GetProcAddress): if one is missing, the addon says so instead of failing.
#include "kerosene_addon.h"

#include <stdio.h>
#include <wchar.h>
#include <windows.h>

namespace {

// ---- ViceHook ----
struct VhEntity { uint64_t a, b; };
struct VhWornPiece { uint32_t item, category; };
typedef void(__cdecl* NativeInitFn)(uint64_t);
typedef void(__cdecl* NativePushFn)(uint64_t);
typedef uint64_t*(__cdecl* NativeCallFn)();
typedef BOOL(__cdecl* TimecycleSetFn)(uint32_t, float);
typedef void(__cdecl* TimecycleClearFn)();
typedef BOOL(__cdecl* TcVarGetFn)(uint32_t, float*);
typedef BOOL(__cdecl* TcVarSetFn)(uint32_t, float);
typedef void(__cdecl* TcVarClearFn)(uint32_t);
typedef int(__cdecl* PedWornFn)(VhEntity, VhWornPiece*, int);
typedef int(__cdecl* AudioPlayFn)(const wchar_t*, float, BOOL);

NativeInitFn g_nInit = nullptr;
NativePushFn g_nPush = nullptr;
NativeCallFn g_nCall = nullptr;
TimecycleSetFn g_tcSet = nullptr;
TimecycleClearFn g_tcClear = nullptr;
TcVarGetFn g_varGet = nullptr;
TcVarSetFn g_varSet = nullptr;
TcVarClearFn g_varClear = nullptr;
PedWornFn g_pedWorn = nullptr;
AudioPlayFn g_audioPlay = nullptr;

template <typename T>
T proc(HMODULE m, const char* name) { return reinterpret_cast<T>(reinterpret_cast<void*>(GetProcAddress(m, name))); }

bool loadViceHook() {
    HMODULE vh = GetModuleHandleA("ViceHook.dll");
    if (!vh) return false;
    g_nInit = proc<NativeInitFn>(vh, "nativeInit");
    g_nPush = proc<NativePushFn>(vh, "nativePush64");
    g_nCall = proc<NativeCallFn>(vh, "nativeCall");
    g_tcSet = proc<TimecycleSetFn>(vh, "timecycleSet");
    g_tcClear = proc<TimecycleClearFn>(vh, "timecycleClear");
    g_varGet = proc<TcVarGetFn>(vh, "timecycleVarGet");
    g_varSet = proc<TcVarSetFn>(vh, "timecycleVarSet");
    g_varClear = proc<TcVarClearFn>(vh, "timecycleVarClear");
    g_pedWorn = proc<PedWornFn>(vh, "pedWorn");
    g_audioPlay = proc<AudioPlayFn>(vh, "audioPlay");
    return g_nInit && g_nPush && g_nCall && g_tcSet && g_tcClear;
}

uint32_t joaat(const char* s) {
    uint32_t h = 0;
    for (; *s; ++s) {
        char c = *s;
        if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
        h += uint8_t(c);
        h += h << 10;
        h ^= h >> 6;
    }
    h += h << 3;
    h ^= h >> 11;
    h += h << 15;
    return h;
}

VhEntity playerPed() {
    g_nInit(0x6471F11FF69D8A77ull);  // PLAYER_PED_ID
    const uint64_t* r = g_nCall();
    VhEntity e{0, 0};
    if (r) { e.a = r[0]; e.b = r[1]; }
    return e;
}

bool inVehicle() {  // IS_PED_IN_ANY_VEHICLE(ped, FALSE, FALSE, FALSE), as Kerosene calls it
    const VhEntity me = playerPed();
    g_nInit(0xE2DA35F466854298ull);
    g_nPush(me.a);
    g_nPush(me.b);
    g_nPush(0);
    g_nPush(0);
    g_nPush(0);
    const uint64_t* r = g_nCall();
    return r && (r[0] & 0xFFFFFFFFu) != 0;
}

// ---- Sounds ----
wchar_t g_soundDir[MAX_PATH] = L"";  // the NativeNightVision folder next to this .asi

void findSoundDir() {
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&findSoundDir), &self);
    wchar_t path[MAX_PATH];
    const DWORD n = GetModuleFileNameW(self, path, MAX_PATH);
    if (!n || n >= MAX_PATH) return;
    wchar_t* slash = wcsrchr(path, L'\\');
    if (!slash) return;
    slash[1] = 0;
    _snwprintf(g_soundDir, MAX_PATH, L"%lsNativeNightVision\\", path);
    g_soundDir[MAX_PATH - 1] = 0;
}

int g_soundVol = 70;

void playSound(const wchar_t* name) {  // NAME without extension: tries .wav, then .mp3
    if (!g_audioPlay || !g_soundDir[0] || g_soundVol <= 0) return;
    static const wchar_t* const exts[] = {L".wav", L".mp3"};
    for (const wchar_t* ext : exts) {
        wchar_t file[MAX_PATH];
        _snwprintf(file, MAX_PATH, L"%ls%ls%ls", g_soundDir, name, ext);
        file[MAX_PATH - 1] = 0;
        if (GetFileAttributesW(file) != INVALID_FILE_ATTRIBUTES) {
            g_audioPlay(file, g_soundVol / 100.f, FALSE);
            return;
        }
    }
}

// ---- Styles (colour) ----
const char* const kColorGroups[][3] = {
    {"postfx_correct_col_r", "postfx_correct_col_g", "postfx_correct_col_b"},
    {"postfx_shift_col_r", "postfx_shift_col_g", "postfx_shift_col_b"},
    {"postfx_grad_top_col_r", "postfx_grad_top_col_g", "postfx_grad_top_col_b"},
    {"postfx_grad_middle_col_r", "postfx_grad_middle_col_g", "postfx_grad_middle_col_b"},
    {"postfx_grad_bottom_col_r", "postfx_grad_bottom_col_g", "postfx_grad_bottom_col_b"}};
constexpr int kGroupCount = int(sizeof(kColorGroups) / sizeof(kColorGroups[0]));
struct Preset { const char* name; float r, g, b; };
// The values written to the variables. The game's shader turns them into the colour you see.
const Preset kPresets[] = {
    {"Original", -1.f, -1.f, -1.f}, {"Style 1", 0.25f, 1.f, 0.25f}, {"Style 2", 0.25f, 0.55f, 1.f},
    {"Style 3", 0.2f, 1.f, 1.f},    {"Style 4", 1.f, 0.18f, 0.12f}, {"Style 5", 1.f, 0.65f, 0.1f},
    {"Style 6", 0.7f, 0.3f, 1.f},   {"Style 7", 1.f, 0.35f, 0.75f}, {"Style 8", 1.f, 1.f, 1.f}};
constexpr int kPresetCount = int(sizeof(kPresets) / sizeof(kPresets[0]));
const char* kPresetNames[kPresetCount];
float g_orig[kGroupCount][3];
bool g_groupOk[kGroupCount];
bool g_origHave = false, g_colorHeld = false, g_colorWarned = false;

// ---- Filter tweaks: one variable each, from the filter's own value ----
struct Fx {
    const char* var;
    bool additive;   // true: value is added; false: value is a percentage of the filter's value
    float fallback;  // the 100% base when the filter's own value is 0
    float value;     // the control: an offset, or a percentage
    float orig;
    bool read, ok, held;
};
Fx g_fx[] = {
    {"postfx_exposure", true, 0.f, 0.f, 0.f, false, false, false},
    {"postfx_intensity_bloom", false, 1.f, 100.f, 0.f, false, false, false},
    {"postfx_noise", false, 0.25f, 100.f, 0.f, false, false, false},
    {"postfx_noise_size", false, 1.f, 75.f, 0.f, false, false, false},
};
enum { FX_EXPOSURE, FX_BLOOM, FX_NOISE, FX_NOISE_SIZE, FX_COUNT };
const char* const kFxLabel[FX_COUNT] = {"exposure", "bloom", "noise", "noise size"};

// ---- Goggles: the items of night vision goggles (what pedWorn gives) ----
// Kerosene's Tactical Goggles 2 (men: DF0D77D1 styles 1, 3 and 4, 7F8BAD61 style 2; women: 32BA9FF0) and the "Bird in
// the Hand" story look's (94CB20E2 Jason, A6E45AC6 Lucia).
const uint32_t kGoggles[] = {0xDF0D77D1u, 0x7F8BAD61u, 0x32BA9FF0u, 0x94CB20E2u, 0xA6E45AC6u};

// ---- State ----
const KeroseneApiV1* g_api = nullptr;
KeroItem g_nightItem = 0;
KeroHotkey g_key = 0;
uint32_t g_filterHash = 0;
bool g_night = false, g_filter = false;
volatile long g_gen = 0;
int g_preset = 0, g_strength = 100, g_holdMs = 500;
bool g_requireGoggles = false, g_padLeft = true;
int g_goggles = -1;  // 1 on, 0 off, -1 unknown
bool g_wornPending = false, g_resetItem = false, g_refreshPending = false;
double g_wornTimer = 0;
double g_padHeld = 0, g_keyHeld = 0;  // seconds held; -1 once it fired, until let go

void notify(const char* t) { if (g_api) g_api->notify(g_api->context, t); }

void clearColor() {
    if (!g_colorHeld || !g_varClear) return;
    for (int i = 0; i < kGroupCount; ++i)
        if (g_groupOk[i]) for (const char* v : kColorGroups[i]) g_varClear(joaat(v));
    g_colorHeld = false;
}

void applyColor() {
    if (!g_night || !g_filter) return;
    if (g_preset == 0) { clearColor(); return; }
    if (!g_varGet || !g_varSet || !g_varClear) {
        if (!g_colorWarned) notify("Style: your ViceHook is too old (no timecycleVar). Update Kerosene.");
        g_colorWarned = true;
        return;
    }
    if (!g_origHave) {
        int ok = 0;
        for (int i = 0; i < kGroupCount; ++i) {
            g_groupOk[i] = true;
            for (int c = 0; c < 3; ++c) if (!g_varGet(joaat(kColorGroups[i][c]), &g_orig[i][c])) g_groupOk[i] = false;
            ok += g_groupOk[i];
        }
        if (!ok) {
            if (!g_colorWarned) notify("Style: the game has none of the colour variables.");
            g_colorWarned = true;
            return;
        }
        g_origHave = true;
    }
    const Preset& p = kPresets[g_preset];
    for (int i = 0; i < kGroupCount; ++i) {
        if (!g_groupOk[i]) continue;
        const float* o = g_orig[i];
        float peak = o[0] > o[1] ? o[0] : o[1];
        if (o[2] > peak) peak = o[2];
        if (peak <= 0.f) peak = 1.f;
        g_varSet(joaat(kColorGroups[i][0]), p.r * peak);
        g_varSet(joaat(kColorGroups[i][1]), p.g * peak);
        g_varSet(joaat(kColorGroups[i][2]), p.b * peak);
    }
    g_colorHeld = true;
}

void clearFx() {
    if (!g_varClear) return;
    for (Fx& f : g_fx) {
        if (f.held) g_varClear(joaat(f.var));
        f.held = false;
    }
}

void applyFx() {
    if (!g_night || !g_filter || !g_varGet || !g_varSet || !g_varClear) return;
    for (int i = 0; i < FX_COUNT; ++i) {
        Fx& f = g_fx[i];
        const bool want = f.additive ? (f.value > 0.001f || f.value < -0.001f) : (f.value < 99.5f || f.value > 100.5f);
        if (!want) {
            if (f.held) { g_varClear(joaat(f.var)); f.held = false; }
            continue;
        }
        if (!f.read) {  // the filter's own value, read once before holding anything on it
            f.ok = g_varGet(joaat(f.var), &f.orig) != 0;
            f.read = true;
            if (!f.ok) {
                char t[96];
                snprintf(t, sizeof t, "The game has no %s variable.", kFxLabel[i]);
                notify(t);
            }
        }
        if (!f.ok) continue;
        const float base = f.orig > 0.001f || f.orig < -0.001f ? f.orig : f.fallback;
        g_varSet(joaat(f.var), f.additive ? f.orig + f.value : base * f.value / 100.f);
        f.held = true;
    }
}

// On the worker fiber: timecycleSet waits there until the game takes the filter (on the menu's fiber it would stall).
void KEROSENE_CALL nightOnJob(void* user) {
    const long gen = long(reinterpret_cast<intptr_t>(user));
    if (!g_api || gen != g_gen || !g_night) return;
    if (!g_tcSet(g_filterHash, g_strength / 100.f)) {
        notify("Night vision: the game has no EquipmentNightVision filter.");
        if (gen == g_gen && g_night) { g_night = false; ++g_gen; g_resetItem = true; }  // the toggle goes back off
        return;
    }
    if (gen != g_gen || !g_night) { g_tcClear(); return; }
    g_filter = true;
    applyColor();
    applyFx();
}

void KEROSENE_CALL refreshJob(void* user) {  // a control changed while it's on
    const long gen = long(reinterpret_cast<intptr_t>(user));
    g_refreshPending = false;  // later changes post a new job; this one applies everything as it is now
    if (!g_api || gen != g_gen || !g_night || !g_filter) return;
    g_tcSet(g_filterHash, g_strength / 100.f);
    applyColor();
    applyFx();
}

void setNight(bool on, bool fromItem) {
    if (on == g_night) return;
    g_night = on;
    ++g_gen;
    if (on) {
        g_api->post_job(g_api->context, "Night vision", nightOnJob, reinterpret_cast<void*>(intptr_t(g_gen)));
        playSound(L"on");
    } else {
        clearColor();
        clearFx();
        if (g_filter) g_tcClear();
        g_filter = false;
        playSound(L"off");
    }
    if (!fromItem && g_nightItem) g_api->item_set_toggle(g_api->context, g_nightItem, on ? 1 : 0);
}

void refresh() {  // one job at a time: scrolling a slider doesn't queue a job per step
    if (!g_night || !g_filter || g_refreshPending) return;
    g_refreshPending = true;
    if (g_api->post_job(g_api->context, "Night vision", refreshJob, reinterpret_cast<void*>(intptr_t(g_gen))) != KEROSENE_OK)
        g_refreshPending = false;
}

bool nightAllowed() {
    if (!g_requireGoggles || g_goggles == 1) return true;
    if (g_goggles == 0) notify("You need night vision goggles on.");
    else if (g_pedWorn) notify("Checking your goggles: try again in a second.");
    else notify("Your ViceHook can't see clothes: turn off Goggles Only or update Kerosene.");
    return false;
}

void userNight(bool on, bool fromItem) {
    if (on && !nightAllowed()) {
        if (fromItem) g_resetItem = true;
        return;
    }
    setNight(on, fromItem);
}

void KEROSENE_CALL wornJob(void*) {
    if (!g_api || !g_pedWorn) { g_wornPending = false; return; }
    VhWornPiece pieces[96];
    const int n = g_pedWorn(playerPed(), pieces, 96);
    if (n < 0) {
        g_goggles = -1;
    } else {
        int found = 0;
        for (int i = 0; i < n && i < 96; ++i)
            for (uint32_t g : kGoggles) if (pieces[i].item == g) found = 1;
        g_goggles = found;
    }
    g_wornPending = false;
}

// Hold: HELD counts up while DOWN and fires once when it reaches the hold time; it rearms when let go.
bool holdFires(double& held, bool down, double dt) {
    if (!down) { held = 0; return false; }
    if (held < 0) return false;
    held += dt;
    if (held * 1000.0 >= g_holdMs) { held = -1; return true; }
    return false;
}

void KEROSENE_CALL onTick(void*, double dt) {
    if (g_resetItem) { g_resetItem = false; if (g_nightItem && !g_night) g_api->item_set_toggle(g_api->context, g_nightItem, 0); }

    g_wornTimer += dt;
    if (g_requireGoggles && g_pedWorn && g_wornTimer >= 1.0 && !g_wornPending) {
        g_wornTimer = 0;
        g_wornPending = true;
        if (g_api->post_job(g_api->context, "Goggles", wornJob, nullptr) != KEROSENE_OK) g_wornPending = false;
    }
    if (!g_pedWorn) g_goggles = -1;
    if (g_requireGoggles && g_night && g_goggles == 0) {
        setNight(false, false);
        notify("Goggles off: night vision off.");
    }

    const bool menuOpen = (g_api->get_state(g_api->context) & KEROSENE_STATE_MENU_OPEN) != 0;

    if (g_key && KEROSENE_API_HAS(g_api, hotkey_state)) {  // keyboard (Ctrl+N by default), held
        const bool down = (g_api->hotkey_state(g_api->context, g_key) & KEROSENE_INPUT_DOWN) != 0;
        if (holdFires(g_keyHeld, down, dt)) userNight(!g_night, false);
    }

    if (g_padLeft && KEROSENE_API_HAS(g_api, pad_state)) {  // d-pad left alone, on foot, menu closed, held
        KeroPadStateV1 pad = {};
        pad.size = sizeof pad;
        bool down = false;
        if (g_api->pad_state(g_api->context, &pad) == KEROSENE_OK && pad.connected)
            down = (pad.buttons & KEROSENE_PAD_LEFT) && (pad.buttons & ~uint32_t(KEROSENE_PAD_LEFT)) == 0 && !menuOpen;
        if (down && inVehicle()) down = false;  // in a vehicle, left is the radio
        if (holdFires(g_padHeld, down, dt)) userNight(!g_night, false);
    }
}

void KEROSENE_CALL onNightItem(void*, int32_t v) { userNight(v != 0, true); }
void KEROSENE_CALL onPreset(void*, int32_t i) { g_preset = i; refresh(); }
void KEROSENE_CALL onStrength(void*, int32_t v) { g_strength = v; refresh(); }
void KEROSENE_CALL onExposure(void*, float v) { g_fx[FX_EXPOSURE].value = v; refresh(); }
void KEROSENE_CALL onBloom(void*, int32_t v) { g_fx[FX_BLOOM].value = float(v); refresh(); }
void KEROSENE_CALL onNoise(void*, int32_t v) { g_fx[FX_NOISE].value = float(v); refresh(); }
void KEROSENE_CALL onNoiseSize(void*, int32_t v) { g_fx[FX_NOISE_SIZE].value = float(v); refresh(); }
void KEROSENE_CALL onHold(void*, int32_t v) { g_holdMs = v; }
void KEROSENE_CALL onPadLeft(void*, int32_t v) { g_padLeft = v != 0; }
void KEROSENE_CALL onSoundVol(void*, int32_t v) { g_soundVol = v; }
void KEROSENE_CALL onTestSound(void*) {
    if (!g_audioPlay) { notify("Your ViceHook can't play sounds. Update Kerosene."); return; }
    wchar_t a[MAX_PATH], b[MAX_PATH];
    _snwprintf(a, MAX_PATH, L"%lson.wav", g_soundDir);
    _snwprintf(b, MAX_PATH, L"%lson.mp3", g_soundDir);
    a[MAX_PATH - 1] = b[MAX_PATH - 1] = 0;
    if (GetFileAttributesW(a) == INVALID_FILE_ATTRIBUTES && GetFileAttributesW(b) == INVALID_FILE_ATTRIBUTES) {
        notify("No sound found: put on.wav and off.wav in mods\\NativeNightVision.");
        return;
    }
    playSound(L"on");
}
void KEROSENE_CALL onRequire(void*, int32_t v) {
    const bool was = g_requireGoggles;
    g_requireGoggles = v != 0;
    if (g_requireGoggles && !was) { g_goggles = -1; g_wornTimer = 1.0; }  // an old reading may be stale: check now
}
void KEROSENE_CALL gogglesText(void*, char* out, uint32_t cap) {
    snprintf(out, cap, "%s", !g_requireGoggles ? "(turn on Goggles Only)" : g_goggles == 1 ? "Yes" : g_goggles == 0 ? "No" : "Unknown");
}
void KEROSENE_CALL onEffectsOff(void*, const KeroEventV1*) { if (g_night) setNight(false, false); }
void KEROSENE_CALL missingText(void*, char* out, uint32_t cap) { snprintf(out, cap, "Not found"); }

}  // namespace

#define NV_ID "io.github.thisfkngletters.native-night-vision"  // names the settings folder: changing it resets saved settings
#define NV_NAME "Native Night Vision"
#define NV_VERSION "1.0.0"
KEROSENE_ADDON_MANIFEST(NV_ID, NV_NAME, NV_VERSION, 1);

extern "C" {
KEROSENE_EXPORT int32_t KEROSENE_CALL kerosene_addon_info(KeroseneAddonInfoV1* out) {
    out->abi_major = KEROSENE_ADDON_ABI_MAJOR;
    out->abi_minor = 1;
    snprintf(out->id, sizeof out->id, "%s", NV_ID);
    snprintf(out->name, sizeof out->name, "%s", NV_NAME);
    snprintf(out->version, sizeof out->version, "%s", NV_VERSION);
    return KEROSENE_OK;
}

KEROSENE_EXPORT int32_t KEROSENE_CALL kerosene_addon_init(const KeroseneApiV1* api) {
    if (api->abi_major != KEROSENE_ADDON_ABI_MAJOR || !KEROSENE_API_HAS(api, item_set_saved)) return KEROSENE_UNSUPPORTED_ABI;
    g_api = api;
    void* c = api->context;
    g_nightItem = 0;
    g_key = 0;
    g_night = g_filter = false;
    g_preset = 0; g_strength = 100; g_holdMs = 500; g_soundVol = 70;
    g_requireGoggles = false; g_padLeft = true; g_goggles = -1;
    g_wornPending = g_resetItem = g_refreshPending = false; g_wornTimer = 0;
    g_padHeld = g_keyHeld = 0;
    g_origHave = g_colorHeld = g_colorWarned = false;
    for (Fx& f : g_fx) { f.value = f.additive ? 0.f : 100.f; f.read = f.ok = f.held = false; }
    g_fx[FX_NOISE_SIZE].value = 75.f;
    g_filterHash = joaat("EquipmentNightVision");
    for (int i = 0; i < kPresetCount; ++i) kPresetNames[i] = kPresets[i].name;
    findSoundDir();

    const KeroMenu page = api->menu_create(c, "Native Night Vision");
    if (!loadViceHook()) {
        api->add_info(c, page, "ViceHook", "This addon needs a recent ViceHook.dll (it comes with Kerosene).", missingText, nullptr);
        api->log(c, KEROSENE_LOG_ERROR, "night vision: ViceHook.dll is missing functions");
        return KEROSENE_OK;
    }
    api->register_tick(c, onTick, nullptr);
    api->subscribe(c, KEROSENE_EVENT_EFFECTS_OFF, onEffectsOff, nullptr);

    auto saved = [&](KeroItem it) { api->item_set_saved(c, it, 1); };

    api->add_header(c, page, "Vision");
    g_nightItem = api->add_toggle(c, page, "Night Vision", "Turns night vision on or off.", 0, onNightItem, nullptr);
    saved(api->add_list(c, page, "Style", "The filter's colour. Original is the game's.", kPresetNames, kPresetCount, 0,
                        onPreset, nullptr));
    saved(api->add_int(c, page, "Strength", "The filter's strength: 100% is the game's, less fades it, more exaggerates it.",
                       100, 20, 150, 10, "%d%%", onStrength, nullptr));
    saved(api->add_float(c, page, "Exposure", "Higher: brighter picture. Lower: darker, and lights glare less.",
                         0.f, -2.f, 2.f, 0.1f, "%+.1f", onExposure, nullptr));
    saved(api->add_int(c, page, "Bloom", "The glow around lights: less for clean lights, more for a bigger glow.",
                       100, 0, 300, 10, "%d%%", onBloom, nullptr));
    saved(api->add_int(c, page, "Noise", "The filter's grain.", 100, 0, 300, 10, "%d%%", onNoise, nullptr));
    saved(api->add_int(c, page, "Noise Size", "How big the grain is: 100% is the game's.", 75, 25, 300, 25, "%d%%", onNoiseSize, nullptr));

    api->add_header(c, page, "Goggles");
    saved(api->add_toggle(c, page, "Goggles Only",
                          "Only turns on with night vision goggles on, and turns off when they come off.", 0, onRequire, nullptr));
    api->add_info(c, page, "Goggles On", "Whether you're wearing night vision goggles now.", gogglesText, nullptr);

    api->add_header(c, page, "Sound");
    saved(api->add_int(c, page, "Sound Volume", "Volume of on.wav and off.wav in mods\\NativeNightVision (0: no sound).",
                       70, 0, 100, 10, "%d%%", onSoundVol, nullptr));
    api->add_action(c, page, "Test Sound", "Plays the turn-on sound.", onTestSound, nullptr);

    api->add_header(c, page, "Controls");
    saved(api->add_int(c, page, "Hold Time", "How long to hold the key or d-pad to turn it on or off (0: on press).",
                       500, 0, 1500, 100, "%d ms", onHold, nullptr));
    saved(api->add_toggle(c, page, "D-pad Left (Controller)",
                          "Left on the d-pad. Doesn't work in vehicles (radio), with the menu open or with another button held.",
                          1, onPadLeft, nullptr));
    if (KEROSENE_API_HAS(api, register_hotkey)) {
        KeroHotkeyDescV1 d = {};
        d.size = sizeof d;
        d.id = "night";
        d.name = "Night Vision";
        d.description = "Hold to turn night vision on or off.";
        d.key = 'N';
        d.mods = KEROSENE_MOD_CTRL;
        d.callback = nullptr;  // read in the tick, so it can be held
        g_key = api->register_hotkey(c, &d);
        if (g_key) api->add_hotkey_row(c, page, g_key);
    }
    return KEROSENE_OK;
}

KEROSENE_EXPORT void KEROSENE_CALL kerosene_addon_shutdown(void) {
    if (g_api && g_night) {
        clearColor();
        clearFx();
        if (g_filter && g_tcClear) g_tcClear();
    }
    g_night = g_filter = false;
    g_api = nullptr;
}
}

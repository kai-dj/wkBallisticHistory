// wkBallisticHistory – WormKit module for Worms Armageddon 3.8.1: W:A dressed up as its ancestors (aik, 2026-12-11).
// One DLL, several "looks" (a look = a folder with look.ini + sheet/map/font): worms1 (Worms 1, DOS 1995), gorilla
// (GORILLA.BAS, QBasic 1991), osc (oscilloscope / vector display, à la Tennis for Two 1958) – more to come.
// Merged from wkWormsOne → wkGORILLAdotBAS → wkBallisticHistory (same author; all three were one code base with ini
// switches already). Look-specific code is gated by g_look; everything else by the look's ini values.
// Just for fun: bugs may stay.
//
// FAIRNESS NOTE (please keep this note in forks and copies): this is a fun / learning module. It replaces and
// hides some of W:A's graphics, so it announces itself in every online game lobby and in the game chat (see
// "lobby announcement" below) and refuses to run if it can't. The MIT licence allows you to remove that – the
// author asks you not to. A copy without the announcement, used in online games, is a cheat, and that is not
// what this code was published for.
//
// Settings: wkBallisticHistory.ini next to the DLL ([General] Look=), the look's own settings in
// wkBallisticHistory\<look>\look.ini. Log: wkBallisticHistory.log (LogDir in the ini).
// Hooking via MinHook; everything found by byte pattern, nothing written blindly.
#include <windows.h>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include "MinHook.h"
#include <map>
#include <algorithm>
#include <climits>
#include <vector>
#include <ctype.h>
#include <math.h>
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
// ---------------------------------------------------------------- looks
enum Look { LOOK_WORMS1, LOOK_GORILLA, LOOK_OSC, LOOK_GUNNER, LOOK_DUEL, LOOK_SCORCH, LOOK_OFF, LOOK_COUNT };
static const struct LookInfo { const char *key, *title, *like; } LOOKS[LOOK_COUNT] = {
    {"worms1",  "Worms 1",       "Worms 1 (DOS, 1995)"},
    {"gorilla", "Gorillas",      "GORILLA.BAS (QBasic, 1991)"},
    {"osc",     "Oscilloscope",  "an oscilloscope (green lines on black)"},
    {"gunner",  "GUNNER",        "a 1970s BASIC listing (a teletype: text instead of pictures)"},
    {"duel",    "Artillery Duel", "a 1983 console artillery duel (cannons on stepped hills)"},
    {"scorch",  "Scorched",       "a 1991 DOS tank artillery game (tanks, starry sky, shot trails)"},
    {"off",     "standard W:A",   "W:A itself (1999) – every hook passes through"},
};
static bool g_off = false;               // look "off": standard W:A (all hooks pass straight through; see loadLook)
static void gunnerTick();                // GUNNER look (see "GUNNER: teletype" below)
static void gunnerDraw(void *disp);
static int g_windLen = 0;
static void scorchStars(void *q);         // scorch look (see "SCORCH" below)
static void scorchTrailsDraw();               // W:A's wind bar: chevron length in px (− = left), from hudBlit
static int g_look = LOOK_GORILLA;
static bool g_osc = false;               // g_look == LOOK_OSC (checked in hot paths)
#include <string>

// ---------------------------------------------------------------- settings & log
static FILE *g_log = nullptr;
static void logf(const char *fmt, ...) {
    if (!g_log) return;
    va_list ap;
    va_start(ap, fmt);
    vfprintf(g_log, fmt, ap);
    va_end(ap);
    fflush(g_log);
}

extern "C" {
DWORD g_waveSprite = 0x26C;      // sprite id (low 16 bits) of the water waves
DWORD g_minLayer = 0;            // (stub compare value, unused by wkBallisticHistory)
DWORD g_active = 1;              // 0 = draw everything (module idle)
DWORD g_hideAll = 0;             // set while a worm renders → its sprites are collected, not drawn
DWORD g_w1WaveRows = 0;          // wkBallisticHistory Water=worms1: wave rows go through waveFrame() (frame → Worms 1 layer)
DWORD g_waveFront = 4, g_waveY = 0, g_waveLayer = 0;   // index of the front layer; outputs of waveFrame
DWORD g_waveFrontLayer = 0x1FFF0;      // the Worms 1 water stack lies just in front of the worms (ours: 0x20000; smaller = in front)
DWORD g_waveExtra = 9;                 // extra draws before W:A's own (front) call: per layer a body box + the layer, then the front's body box
DWORD __cdecl waveFrame(DWORD k, DWORD y, DWORD frame);
DWORD g_hidden[32];               // sprite arguments (id | flags) skipped during that render
DWORD g_hiddenFrame[32];          // their frame argument (animation progress 0..0xFFFF; DrawSpriteLocal only)
DWORD g_hiddenX[32], g_hiddenY[32], g_hiddenLayer[32], g_hiddenScene[32];
extern "C" void __cdecl callDrawLocal(DWORD scene, DWORD y, DWORD layer, DWORD x, DWORD sprite, DWORD frame);   // their position (16.16 world) and layer (DrawSpriteLocal only)
DWORD g_replaceOn = 0, g_replaced = 0;   // wkBallisticHistory: replace [object] sprites everywhere
int __cdecl replaceSprite(int y, DWORD layer, int x, DWORD sprite, DWORD frame);
DWORD g_nHidden = 0;
void *g_origDrawLocal = nullptr;
extern "C" void stubDrawLocal();
void *g_redrawLand = nullptr;     // RedrawLandRegion 0x57CC10 (3.8.1; pattern from wkJellyWorm, WTFPL)
extern "C" void callRedrawLand(void *landscape, int x1, int y1, int x2, int y2);
void *g_origDraw = nullptr;      // trampoline to the original function
void *g_origProcessSprite = nullptr;
}
static bool g_waterW1 = false;    // Water=worms1: layer.spr gets Worms 1's pointed waves (DATA\WATER)
static std::vector<BYTE> g_w1Water;   // Worms 1 DATA\WATER unpacked: 5 layers × 8 frames, strips of 264 × 9
static bool g_waterLoading = false;
static int g_waterFrame = 0, g_waterX0 = -1;
static int g_waterTop = 0, g_waterFlip = 0;
static BYTE g_w1Rgb[768];               // Worms 1 palette (COLTAB1 / sheet)
static DWORD g_w1WaterRgb[16]; static bool g_w1WaterRgbOk = false;   // Worms 1 water blues (JUNK COLTAB1 80..95, 0xBBGGRR)
static DWORD g_w1DeepSlot = 0;
static int g_waveHump = 2, g_waterDebug = 0, g_w1DeepDrop = 32;
static int g_waveOff[5] = {27, 24, 19, 10, 0};   // Worms 1 px above the front layer (Worms 1 screenshot: 0/10/19/24/27)
static int g_waveSquash = 50, g_waveSpeed = 3;              // [Water] W1Hump= half height of the Worms 1 humps (Worms 1 px)          // worms1 water: the slot (recoloured to Worms 1's deep blue) for W:A's deep-water rect
static std::vector<std::pair<int, BYTE>> g_waterIdx;   // (brightness, file colour index), dark → bright
static int g_w1ScaleEarly = 3;        // the worm scale (known before the sprites load)
static bool g_noBubbles = false;  // Bubbles=0: bubble*.spr fully transparent
static const char *g_loadingFile = nullptr;
static DWORD g_display = 0;       // DD_Display (from the sprite loaders) – palette objects at +0x311C
static BYTE *g_ddgame = nullptr;        // found from a worm's task (see findDDGame)
static BYTE *g_runtime = nullptr;        // GameRuntime (from the input hooks; reset per match)
static std::string g_toast; static DWORD g_toastUntil = 0;   // local note on screen (see toastDraw)
static DWORD g_matchGen = 0;            // counts matches (see newMatch): per-match caches compare against it
static int g_research = 0;          // [Research] Objects=1
static const char *g_spriteName[1024];   // sprite id → file name (from the loader)
static int g_wormMode = 0;          // [Worms] Mode=worms1 → 2, else 0
static int g_wormTeamColour = 1;    // [Worms] Colour=team|white

// ---------------------------------------------------------------- hook stubs
// Same logic, different stack layout: skip the call (pop the arguments) when the sprite is a
// wave and the layer is in range, otherwise continue in the original function. EAX is free on
// entry in both versions (the function loads it first).
extern "C" void stubRet14();
extern "C" void stubRet18();
asm(R"(
.intel_syntax noprefix
.globl _stubRet14
_stubRet14:                            # 3.7.2.1: layer, x, y, sprite, frame
    cmp  dword ptr [_g_hideAll], 0
    je   5f
    mov  eax, [esp+0x10]
    jmp  _hideSprite14
5:  cmp  dword ptr [_g_active], 0
    je   1f
    mov  eax, [esp+0x10]
    and  eax, 0xFFFF
    cmp  eax, [_g_waveSprite]
    jne  1f
    mov  eax, [esp+4]
    cmp  eax, [_g_minLayer]
    jb   1f
    ret  0x14
1:  jmp  dword ptr [_g_origDraw]
.globl _stubRet18
_stubRet18:                            # 3.8.1: layer, x, y, ?, sprite, frame
    cmp  dword ptr [_g_hideAll], 0
    je   6f
    mov  eax, [esp+0x14]
    push ecx
    mov  ecx, [_g_nHidden]
    cmp  ecx, 32
    jae  7f
    mov  [_g_hidden+ecx*4], eax
    inc  dword ptr [_g_nHidden]
7:  pop  ecx
    ret  0x18
6:  cmp  dword ptr [_g_w1WaveRows], 0
    je   12f
    mov  eax, [esp+0x14]
    and  eax, 0xFFFF
    cmp  eax, 0x26C                    # layer.spr
    jne  12f
    cmp  dword ptr [esp+4], 0x20000    # only wave row 0 (behind the worms) gets the Worms 1 stack; the other rows
    je   15f                           # (other rows at higher detail: 0x20000+n, 0x1A0000+n further back) are hidden
    ret  0x18
15: push ebx                           # Worms 1 water: back layers drawn first, front layer = W:A's own call
    push ecx
    push edx
    xor  ebx, ebx
13: push dword ptr [esp+0x18+0x0C]     # frame (orig +0x18, 3 saves)
    push dword ptr [esp+0x0C+0x10]     # y     (orig +0x0C, 3 saves + 1 push)
    push ebx
    call _waveFrame                    # → eax frame, g_waveY, g_waveLayer
    add  esp, 12
    cmp  ebx, [_g_waveExtra]
    jae  14f
    push eax                           # frame
    push dword ptr [esp+0x14+0x10]     # sprite (orig +0x14, 3 saves + 1 push)
    push dword ptr [esp+0x10+0x14]     # ?      (orig +0x10)
    push dword ptr [_g_waveY]          # y
    push dword ptr [esp+0x08+0x1C]     # x      (orig +0x08, 3 saves + 4 pushes)
    push dword ptr [_g_waveLayer]      # layer
    mov  ecx, [esp+0x1C]               # saved ecx (6 args, edx)
    mov  edx, [esp+0x18]               # saved edx
    call dword ptr [_g_origDraw]       # ret 0x18
    inc  ebx
    jmp  13b
14: mov  [esp+0x18+0x0C], eax          # front layer: frame + y + render layer in place
    mov  eax, [_g_waveY]
    mov  [esp+0x0C+0x0C], eax
    mov  eax, [_g_waveFrontLayer]
    mov  [esp+0x04+0x0C], eax
    pop  edx
    pop  ecx
    pop  ebx
12: cmp  dword ptr [_g_active], 0
    je   2f
    mov  eax, [esp+0x14]
    and  eax, 0xFFFF
    cmp  eax, [_g_waveSprite]
    jne  2f
    mov  eax, [esp+4]
    cmp  eax, [_g_minLayer]
    jb   2f
    ret  0x18
2:  jmp  dword ptr [_g_origDraw]
.globl _callRedrawLand
_callRedrawLand:                       # cdecl (landscape, x1, y1, x2, y2) → RedrawLandRegion: EAX landscape, stdcall rect
    mov  eax, [esp+4]
    push dword ptr [esp+20]
    push dword ptr [esp+20]
    push dword ptr [esp+20]
    push dword ptr [esp+20]
    call dword ptr [_g_redrawLand]
    ret
.globl _stubDrawLocal
_stubDrawLocal:                        # DrawSpriteLocal: ECX scene, EAX y, stack layer, x, sprite, frame, ret 16
    cmp  dword ptr [_g_hideAll], 0
    jne  9f
    cmp  dword ptr [_g_replaceOn], 0   # wkBallisticHistory: any sprite in the [object] table is drawn by us
    je   11f
    push ecx
    push eax
    push edx
    push dword ptr [esp+28]            # frame   (ret, layer, x, sprite, frame + 3 pushes)
    push dword ptr [esp+28]            # sprite
    push dword ptr [esp+28]            # x
    push dword ptr [esp+28]            # layer
    push eax                           # y
    call _replaceSprite                # cdecl (y, layer, x, sprite, frame) → 1 = drawn
    add  esp, 20
    mov  [_g_replaced], eax
    pop  edx
    pop  eax
    pop  ecx
    cmp  dword ptr [_g_replaced], 0
    je   11f
    ret  16
11: jmp  dword ptr [_g_origDrawLocal]
9:  push ecx
    mov  ecx, [_g_nHidden]
    cmp  ecx, 32
    jae  10f
    push eax
    mov  [_g_hiddenY+ecx*4], eax       # y (wkBallisticHistory)
    mov  eax, [esp+4]                  # scene (pushed ecx)
    mov  [_g_hiddenScene+ecx*4], eax
    mov  eax, [esp+20]                 # sprite (ret, layer, x, sprite + 2 pushes)
    mov  [_g_hidden+ecx*4], eax
    mov  eax, [esp+24]                 # frame = animation progress (wkBallisticHistory)
    mov  [_g_hiddenFrame+ecx*4], eax
    mov  eax, [esp+16]                 # x
    mov  [_g_hiddenX+ecx*4], eax
    mov  eax, [esp+12]                 # layer
    mov  [_g_hiddenLayer+ecx*4], eax
    pop  eax
    inc  dword ptr [_g_nHidden]
10: pop  ecx
    ret  16
_hideSprite14:
    push ecx
    mov  ecx, [_g_nHidden]
    cmp  ecx, 32
    jae  8f
    mov  [_g_hidden+ecx*4], eax
    mov  dword ptr [_g_hiddenScene+ecx*4], 0   # not a DrawSpriteLocal → never passed through
    inc  dword ptr [_g_nHidden]
8:  pop  ecx
    ret  0x14
_callDrawLocal:                         # cdecl (scene, y, layer, x, sprite, frame) → W:A's own DrawSpriteLocal
    mov  ecx, [esp+4]
    mov  eax, [esp+8]
    push dword ptr [esp+24]            # frame
    push dword ptr [esp+24]            # sprite
    push dword ptr [esp+24]            # x
    push dword ptr [esp+24]            # layer
    call dword ptr [_g_origDrawLocal]  # ret 16
    ret
.att_syntax
)");

// ---------------------------------------------------------------- pattern search
static BYTE *g_base = nullptr;
static DWORD g_size = 0;

static BYTE *find(const char *name, const BYTE *pat, const char *mask, BYTE *from = nullptr) {
    size_t n = strlen(mask);
    BYTE *p = from ? from : g_base;
    for (; p + n < g_base + g_size; p++) {
        size_t k = 0;
        while (k < n && (mask[k] == '?' || p[k] == pat[k])) k++;
        if (k == n) {
            logf("pattern %-16s at 0x%08lX\n", name, (DWORD)p);
            return p;
        }
    }
    logf("pattern %-16s NOT FOUND\n", name);
    return nullptr;
}

// ---------------------------------------------------------------- install
static void install() {
    // 1. draw function: "push 0x1026D" … "call rel32" within the next 0x30 bytes
    static const BYTE pushFront[] = {0x68, 0x6D, 0x02, 0x01, 0x00};
    BYTE *push = find("push 0x1026D", pushFront, "xxxxx");
    BYTE *fn = nullptr;
    for (BYTE *q = push; q && q < push + 0x30; q++)
        if (*q == 0xE8) { fn = q + 5 + *(int32_t *)(q + 1); break; }
    if (!fn) { logf("draw function not found – waves stay\n"); }
    else {
        // 2. stack size from the first "ret imm16" of the function
        int ret = -1;
        for (BYTE *q = fn; q < fn + 0x200; q++)
            if (*q == 0xC2 && q[2] == 0x00 && (q[1] == 0x14 || q[1] == 0x18)) { ret = q[1]; break; }
        void *stub = ret == 0x14 ? (void *)&stubRet14 : ret == 0x18 ? (void *)&stubRet18 : nullptr;
        logf("draw function at 0x%08lX, ret 0x%X\n", (DWORD)fn, ret);
        if (!stub) logf("unknown calling convention – waves stay\n");
        else if (MH_CreateHook(fn, stub, &g_origDraw) == MH_OK && MH_EnableHook(fn) == MH_OK)
            logf("hook active (sprite 0x%lX, layers >= 0x%lX hidden)\n", g_waveSprite, g_minLayer);
        else logf("hook FAILED\n");
    }
}

// ---------------------------------------------------------------- sprite load hooks (inherited)
typedef DWORD(__fastcall *LoadSprite_t)(DWORD, DWORD, int, int, int, int, const char *);
static LoadSprite_t origLoadSprite = nullptr;
static DWORD __fastcall hookLoadSprite(DWORD display, DWORD edx, int palette, int id, int a4, int vfs,
                                       const char *fileName) {
    const char *prev = g_loadingFile;
    g_loadingFile = fileName;
    if (id > 0 && id < 1024 && fileName && !g_spriteName[id]) g_spriteName[id] = _strdup(fileName);
    g_display = display;
    DWORD ok = origLoadSprite(display, edx, palette, id, a4, vfs, fileName);
    g_loadingFile = prev;
    if (fileName && (strstr(fileName, "layer") || (id & 0xFFFF) == 620 || (id & 0xFFFF) == 621))
        logf("sprite %s → id %d (0x%X)\n", fileName, id, id);
    return ok;
}

// Water/terrain sprites come through a second loader (wkTerrainSync: LoadSpriteFromTerrain,
// __thiscall(display, palette, id, vfs, fileName), ret 0x10).
static bool endsWith(const char *s, const char *suffix);
static size_t readable(const BYTE *p, size_t n);
typedef DWORD(__fastcall *LoadTerrainSprite_t)(DWORD, DWORD, int, int, int, const char *);
static LoadTerrainSprite_t origLoadTerrainSprite = nullptr;
static DWORD __fastcall hookLoadTerrainSprite(DWORD display, DWORD edx, int palette, int id, int vfs, const char *fileName) {
    const char *prev = g_loadingFile;
    g_loadingFile = fileName;
    g_display = display;
    bool water = g_waterW1 && fileName && endsWith(fileName, "layer.spr");
    if (water) { g_waterLoading = true; g_waterFrame = 0; g_waterIdx.clear(); }
    DWORD ok = origLoadTerrainSprite(display, edx, palette, id, vfs, fileName);
    if (water) { g_waterLoading = false; logf("worms1: water – %d layer.spr frames got Worms 1 waves\n", g_waterFrame); }
    g_loadingFile = prev;
    logf("terrain sprite %s → id %d (0x%X)\n", fileName ? fileName : "(null)", id, id);
    return ok;
}

static size_t readable(const BYTE *p, size_t n) {
    MEMORY_BASIC_INFORMATION m;
    if (!VirtualQuery(p, &m, sizeof m) || m.State != MEM_COMMIT || (m.Protect & (PAGE_NOACCESS | PAGE_GUARD))) return 0;
    size_t left = (const BYTE *)m.BaseAddress + m.RegionSize - p;
    return left < n ? left : n;
}

static bool endsWith(const char *s, const char *suffix) {
    size_t a = strlen(s), b = strlen(suffix);
    return a >= b && !_stricmp(s + a - b, suffix);
}
static bool isBubble(const char *n) {
    const char *base = strrchr(n, '\\') ? strrchr(n, '\\') + 1 : n;   // "dir\\name.spr|name.spr" → last part
    const char *bar = strrchr(base, '|');
    if (bar) base = bar + 1;
    return !_strnicmp(base, "bubble", 6) && endsWith(base, ".spr");
}

// Water=worms1 (2026-12-10): W:A draws its waves as rows of one sprite, Water.dir\layer\layer.spr (160 frames, cell
// 256 × 48, waves in rows 10–42), tiled sideways. Worms 1's DATA\WATER holds 5 layers × 8 frames of 264 × 9 strips with
// pointed crests (layers = the same shape, brighter towards the front; indices 80–92 are a dark → bright ramp in every
// theme's COLTAB1). Each W:A frame gets one Worms 1 strip (middle layer), scaled like the worms and bottom-aligned; the
// colours are the sprite's own water colours sorted by brightness, so the level's water colour stays. W:A keeps drawing,
// layering and scrolling its rows – no extra draw calls. One W:A loop (160 frames) runs the 8 Worms 1 frames 4 times.
static DWORD slotRgb(BYTE slot) {
    for (int k = 1; k <= 3 && g_display; k++) {
        BYTE *pal = *(BYTE **)(g_display + 0x311C + 4 * k);
        if (!pal || readable(pal, 0x710) < 0x710) continue;
        int used = *(short *)(pal + 0x606);
        for (int i = 0; i < used && i < 256; i++) if (pal[0x608 + i] == slot) return *(DWORD *)(pal + 4 + 4 * slot) & 0xFFFFFF;
    }
    return 0xFFFFFFFF;
}
// Terrain sprites (layer.spr) end up as one drawing surface per frame (loader 0x5733B0). While loading, each frame's
// rows are read from the file straight into the locked surface, then 0x5B2BEB (stdcall: pixels, pitch, colour map[256],
// width/4, height; ret 0x14, keeps all registers) turns the file's colour indices into palette slots. During the
// layer.spr load we hook that call: the buffer gets a Worms 1 strip in the file's own indices (sorted by brightness via
// the map), then W:A's remap runs as usual. g_waterLoading is set by the terrain loader hook around layer.spr only.
typedef void(__stdcall *Remap_t)(BYTE *, int, const BYTE *, int, int);
static Remap_t origRemap = nullptr;
static void __stdcall hookRemap(BYTE *px, int pitch, const BYTE *map, int w4, int h) {
    if (g_waterLoading && !g_w1Water.empty() && px && map && w4 > 0 && h > 0 && pitch >= w4 * 4) {
        const int w = w4 * 4, s = g_w1ScaleEarly, L = 4, SW = 264, SH = 9;
        auto strip = [&](int fr) { return g_w1Water.data() + (size_t)(L * 8 + fr) * SH * SW; };
        if (g_waterIdx.empty()) {                         // first frame: the file's colours, by the brightness of their slot
            bool used[256] = {};
            for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) used[px[y * pitch + x]] = true;
            for (int v = 1; v < 256; v++) if (used[v]) {
                DWORD c = slotRgb(map[v]);
                if (c != 0xFFFFFFFF) g_waterIdx.push_back({3 * (int)(c & 0xFF) + 6 * (int)(c >> 8 & 0xFF) + (int)(c >> 16 & 0xFF), (BYTE)v});
            }
            std::sort(g_waterIdx.begin(), g_waterIdx.end());
            logf("worms1: water – %d colours in layer.spr\n", (int)g_waterIdx.size());
            // aik (2026-12-11): "genauer wie Worms 1" – the map's water colours (lilac, even a red one) become Worms 1's own
            // water blues: rank r (dark → bright) gets the COLTAB1 colour the strip pixel would have had (index 80..92).
            const int n = (int)g_waterIdx.size();
            if (n >= 2 && g_display) for (int r = 0; r < n; r++) {
                BYTE slot = map[g_waterIdx[r].second];
                if (!g_w1WaterRgbOk) break;
                int vi = 80 + r * 12 / (n - 1);
                DWORD rgb = g_w1WaterRgb[vi - 80];
                for (int k = 1; k <= 3; k++) {
                    BYTE *pal = *(BYTE **)(g_display + 0x311C + 4 * k);
                    if (!pal || readable(pal, 0x710) < 0x710) continue;
                    int used = *(short *)(pal + 0x606); bool has = false;
                    for (int i = 0; i < used && i < 256; i++) if (pal[0x608 + i] == slot) has = true;
                    if (!has) continue;
                    DWORD *c = (DWORD *)(pal + 4 + 4 * slot); *c = (*c & 0xFF000000) | rgb; pal[0x404 + slot] = 1; *(WORD *)(pal + 0x708) = 1;
                    logf("worms1: water rank %d slot %u (palette %d) -> Worms 1 colour %d = %06lX\n", r, slot, k, vi, rgb);
                    break;
                }
            }
            if (n >= 2 && g_w1WaterRgbOk) {                 // the deep water below = the front layer's body colour (as in Worms 1)
                int cntv[256] = {0};
                const BYTE *last = g_w1Water.data() + (size_t)(4 * 8) * SH * SW + (SH - 1) * SW;   // layer 4, frame 0, bottom row
                for (int x = 0; x < SW; x++) cntv[last[x]]++;
                int bv = 80; for (int v = 0; v < 256; v++) if (v != 128 && cntv[v] > cntv[bv]) bv = v;
                int r = (bv - 80) * (n - 1) / 12; r = r < 0 ? 0 : r >= n ? n - 1 : r;
                g_w1DeepSlot = map[g_waterIdx[r].second];
                logf("worms1: deep water slot %lu (front body index %d)\n", g_w1DeepSlot, bv);
            }
        }
        int cw = 256 / s; if (cw > SW) cw = SW;
        if (g_waterX0 < 0) {                              // crop that tiles: column x0 ≈ column x0 + cw
            long bestD = LONG_MAX; g_waterX0 = 0;
            for (int x = 0; x < SW; x++) {
                long d = 0;
                for (int fr = 0; fr < 8; fr++) for (int y = 0; y < SH; y++) {
                    int a = strip(fr)[y * SW + x], b = strip(fr)[y * SW + (x + cw) % SW];
                    d += (a == 128) != (b == 128) ? 8 : abs(a - b);
                }
                if (d < bestD) { bestD = d; g_waterX0 = x; }
            }
        }
        const int n = (int)g_waterIdx.size();
        if (n >= 2) {
            int wl = g_waterFrame / 32 > 4 ? 4 : g_waterFrame / 32, wf = (g_waterFrame % 32) / 4;   // 5 layers × 8 frames × 4
            const BYTE *st = g_w1Water.data() + (size_t)(wl * 8 + wf) * SH * SW;
            int top = g_waterTop;                            // [Water] W1Top= rows from the frame box top (W:A's fill covers the lower part)
            // Worms 1 bends the flat 9-row strips into big humps per column (measured in aik's capture: top edge ±3–4 px,
            // moving); W:A's tile is 256 screen px → one hump per tile so the copies join. Rows below the strip repeat its
            // last row (the body) – before, rows 9+ read the next frame's empty crest rows → flat edges (aik 2026-12-11).
            static const double PI2 = 6.283185307179586;
            const int tileW1 = cw;                                   // W1 px per 256-px tile
            // rows from here down must be water: the box of the layer behind ends there (32 px tall), so a deep trough
            // would let the land shine through (aik). Back layer 0 has nothing behind it.
            const bool bodyOnly = (g_waterFrame & 3) == 3;          // copy 3 of each frame: body only (box below each layer, waveFrame)
            for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
                BYTE out = 0;
                const int X = x / s;
                const int dy = g_waveHump ? (int)lround(g_waveHump * (1.0 + sin(PI2 * X / tileW1 + PI2 * wf / 8 + 0.35 * wl))) : 0;   // layers nearly in phase
                if (y >= top) {
                    int sy = (y - top) / s - dy;
                    if (g_waterDebug && (g_waterFrame & 1) == 0) { px[y * pitch + x] = g_waterIdx[(g_waterFrame & 3) ? n / 2 : n - 1].second; continue; }   // W1Debug: copies 0/2 solid → shows if W:A picks other frames than we think
                    if (bodyOnly) {                                       // the layer's own shape continued 16 px further down
                        if ((y + 16 - top) / s - dy < 0) { px[y * pitch + x] = 0; continue; }   // (a flat top showed in deep troughs – aik)
                        sy = SH - 1;
                    } else if (sy < 0) { px[y * pitch + x] = 0; continue; }
                    if (sy >= SH) sy = SH - 1;
                    if (g_waterFlip) sy = SH - 1 - sy;                  // the buffer runs bottom-up (aik: crest tips ended up at the bottom)
                    BYTE v = st[sy * SW + (g_waterX0 + X) % SW];
                    if (v != 128) { int r = (v - 80) * (n - 1) / 12; out = g_waterIdx[r < 0 ? 0 : r >= n ? n - 1 : r].second; }
                }
                px[y * pitch + x] = out;
            }
        }
        g_waterFrame++;
    }
    origRemap(px, pitch, map, w4, h);
}
// Draw-time half of Water=worms1: W:A draws its wave rows through the 3.8.1 sprite draw (row 0 = layer 0x20000, behind
// the worms; more rows at higher detail: 0x20000+n, 0x1A0000+n – SMALLER layer = further in front (sky 0x1B0000); frame
// argument = animation progress 0..0xFFFF over the sprite's 160 frames, one W:A cycle ≈ 33 game frames). The loader
// packed 5 Worms 1 layers × 8 frames (each 4×) into those 160 frames. Only row 0 is drawn; for it the stub calls this
// for k = 0 … g_waveFront: back layers (k < front) are extra draws higher up on the same layer, drawn first; the front
// layer replaces W:A's own call. Animation: own phase from row 0's progress deltas, so it runs steadily at W1Speed
// Worms 1 frames per W:A cycle.
static DWORD g_waveBackLayer = 0x1FFF0;   // back boxes: this + rank (smaller = further in front)
extern "C" DWORD __cdecl waveFrame(DWORD k, DWORD y, DWORD frame) {
    // phase from one reference row only (several rows at higher detail have different progress → jumps, aik: "zittrig")
    static DWORD last = 0, phase = 0, refY = 0, miss = 0;
    if (k == 0) {
        if (y == refY) { phase += (frame - last) & 0xFFFF; last = frame; miss = 0; }
        else if (++miss > 64) { refY = y; last = frame; miss = 0; }   // reference row gone (camera, rising water)
    }
    int w1f = (int)(((unsigned long long)phase * g_waveSpeed >> 16) % 8);
    // the sprite box is only 32 px: crest + hump need up to ~24 px of headroom, the next layer sits up to 15 px lower →
    // flat-cut crests or land shining through (aik). So every layer gets a body-only box (frame copy 3, see the remap)
    // 16 px lower, behind it. Calls: k = 2L → body of layer L, 2L+1 → layer L, …, 2F → body of the front, 2F+1 = W:A's.
    int i = (int)(k / 2), body = !(k & 1);
    int L = 4 - ((int)g_waveFront - i);                     // front = Worms 1 layer 4 (brightest)
    if (L < 0) L = 0;
    int idx = L * 32 + w1f * 4 + (body ? 3 : 1);
    g_waveY = y - ((g_waveOff[L] * g_waveSquash / 100 * g_w1ScaleEarly) << 16) + (body ? 16 << 16 : 0);
    // own render layer per box (same layer = unstable order in the queue sort → back layers now and then drawn over the
    // front ones every few seconds: flat crests, aik). In this queue a SMALLER value is further in front (W1Debug run
    // 2026-12-11: with "larger = front" the darkest layer lay over all others) → back boxes get W:A's value + rank.
    int rank = 2 * ((int)g_waveFront - i) + body;
    g_waveLayer = k < g_waveExtra ? g_waveBackLayer + rank : 0;
    // a quarter into the frame, not its middle: layer.spr is loaded with "nearest frame" rounding, so the middle picked
    // the next frame (W1Debug run 2026-12-11: solid debug copies showed in the front layers) – right for both roundings
    return (DWORD)((idx * 0x10000 + 0x4000) / 160);
}
static void installWaterRemap() {
    static const BYTE pat[] = "\x60\x8b\x7c\x24\x24\x8b\x74\x24\x2c\x8b\x4c\x24\x34\x8b\x5c\x24\x30\xc1\xe3\x02\xf7\xdb\x03\x5c\x24\x28\xfc\x33\xc0";
    BYTE *fn = find("RemapPixels (terrain sprites)", pat, "xxxxxxxxxxxxxxxxxxxxxxxxxxxxx");
    if (fn && MH_CreateHook(fn, (void *)&hookRemap, (void **)&origRemap) == MH_OK && MH_EnableHook(fn) == MH_OK)
        logf("worms1: water – remap hooked at 0x%08lX\n", (DWORD)fn);
}

extern "C" void __cdecl onSpriteProcessed(BYTE *sprite) {
    if (!g_loadingFile || !sprite) return;
    const char *n = g_loadingFile;
    if (!g_noBubbles || !isBubble(n)) return;   // Bubbles=0: underwater bubbles fully transparent
    if (readable(sprite, 0x70) < 0x70) return;
    int frames = *(WORD *)(sprite + 0x16);
    BYTE *table = *(BYTE **)(sprite + 0x28), *data = *(BYTE **)(sprite + 0x64);
    if (!table || !data || readable(table, 12 * frames) < (size_t)(12 * frames)) return;
    int done = 0;
    for (int f = 0; f < frames; f++) {
        BYTE *e = table + 12 * f;
        int x1 = *(WORD *)(e + 4), y1 = *(WORD *)(e + 6), w = *(WORD *)(e + 8) - x1, h = *(WORD *)(e + 10) - y1;
        BYTE *px = data + *(DWORD *)e;
        if (w <= 0 || h <= 0 || readable(px, (size_t)w * h) < (size_t)w * h) continue;
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++)
                px[y * w + x] = 0;
        done++;
    }
    logf("bubbles removed: %s, %d of %d frames\n", n, done, frames);
}

extern "C" void hookProcessSprite();
asm(R"(
.intel_syntax noprefix
.globl _hookProcessSprite
_hookProcessSprite:                    # sprite in EAX, palette in ECX, file data on the stack, ret 4
    push ebp
    mov  ebp, esp
    push eax
    push dword ptr [ebp+8]
    call dword ptr [_g_origProcessSprite]
    push eax
    push dword ptr [ebp-4]
    call _onSpriteProcessed
    add  esp, 4
    pop  eax
    mov  esp, ebp
    pop  ebp
    ret  4
.att_syntax
)");

static void installSpriteHooks() {
    // patterns from wkJellyWorm / wkTerrainSync (rm-rf-worms, WTFPL), as used in wkHatFun
    static const BYTE loadPat[] = "\x55\x8B\x6C\x24\x0C\xF7\xC5\x00\x00\x00\x00\x56\x8B\xF1\x74\x0A\x5E\xB8\x00\x00\x00\x00\x5D\xC2\x14\x00\x53\x8B\x5C\x24\x10\x8D\x43\xFF\x83\xF8\x02\x0F\x87";
    static const BYTE procPat[] = "\x51\x8B\x54\x24\x08\x53\x55\x8B\x2D\x00\x00\x00\x00\x56\x8D\x72\x04\x83\xC6\x04\x57\x8B\xF8\x8B\x46\xFC\x01\x05\x00\x00\x00\x00\x89\x77\x60\x0F\xB7\x1E\x83\xC6\x02\x89\x77\x68\x66\x89\x5F\x14";
    BYTE *load = find("LoadSprite", loadPat, "??????x????xxxxxxx????xxxxxxxxxxxxxxxxx");
    BYTE *proc = find("ProcessSprite", procPat, "??????xxx????xxxxxxxxxxxxxxx????xxxxxxxxxxxxxxxx");
    static const BYTE terrPat[] = "\x53\x8B\x5C\x24\x0C\xF7\xC3\x00\x00\x00\x00\x56\x8B\xF1\x74\x0A\x5E\xB8\x00\x00\x00\x00\x5B\xC2\x10\x00\x8B\x4C\x24\x0C\x8B\x06\x8B\x50\x14\x51";
    BYTE *terr = find("LoadTerrainSprite", terrPat, "??????x????xxxxxxx????xxxxxxxxxxxxxx");
    if (terr && MH_CreateHook(terr, (void *)&hookLoadTerrainSprite, (void **)&origLoadTerrainSprite) == MH_OK &&
        MH_EnableHook(terr) == MH_OK)
        logf("terrain loader hooked\n");
    if (!load || !proc) { logf("sprite hooks not available in this version\n"); return; }
    if (MH_CreateHook(load, (void *)&hookLoadSprite, (void **)&origLoadSprite) == MH_OK && MH_EnableHook(load) == MH_OK &&
        MH_CreateHook(proc, (void *)&hookProcessSprite, &g_origProcessSprite) == MH_OK && MH_EnableHook(proc) == MH_OK)
        logf("sprite hooks active\n");
    else logf("sprite hooks FAILED\n");
}

// [Land] Filter=N (wkBallisticHistory): land texture in N × N blocks on the world grid (the worms' Snap grid).
// SAFE variant: only colours change – every land pixel of a block gets the block's most frequent land colour;
// empty pixels (0) stay empty and land stays land, so the land's *shape* is untouched (W:A might read this
// image for more than drawing – not checked yet). Throttled, whole image (~1.3 M px) per pass.
static int g_landFilter = 0;
static void filterLand() {
    if (g_landFilter < 2 || !g_ddgame) return;
    static DWORD last = 0; DWORD now = GetTickCount();
    if (now - last < 100) return;
    last = now;
    BYTE *land = *(BYTE **)(g_ddgame + 0x20);
    if (!land || readable(land + 0x910, 4) < 4) return;
    BYTE *img = *(BYTE **)(land + 0x910);
    if (!img || readable(img, 0x20) < 0x20) return;
    BYTE *data = *(BYTE **)(img + 8);
    int pitch = *(int *)(img + 0x10), w = *(int *)(img + 0x14), h = *(int *)(img + 0x18), s = g_landFilter;
    if (!data || w <= 0 || h <= 0 || pitch < w) return;
    static bool logged = false;
    if (!logged) { logged = true; logf("land filter: image %dx%d pitch %d, blocks %d\n", w, h, pitch, s); }
    int cx1 = w, cy1 = h, cx2 = -1, cy2 = -1;                // changed area → W:A redraws it (live display caches the land)
    for (int by = 0; by < h; by += s) for (int bx = 0; bx < w; bx += s) {
        BYTE vals[64]; int cnt[64], n = 0, ye = by + s < h ? by + s : h, xe = bx + s < w ? bx + s : w;
        for (int y = by; y < ye; y++) for (int x = bx; x < xe; x++) {
            BYTE v = data[y * pitch + x];
            if (!v) continue;
            int k = 0; while (k < n && vals[k] != v) k++;
            if (k == n) { if (n == 64) continue; vals[n] = v; cnt[n++] = 0; }
            cnt[k]++;
        }
        if (n < 2) continue;                                  // empty, or already one colour
        int best = 0; for (int k = 1; k < n; k++) if (cnt[k] > cnt[best]) best = k;
        for (int y = by; y < ye; y++) for (int x = bx; x < xe; x++) { BYTE &v = data[y * pitch + x]; if (v) v = vals[best]; }
        if (bx < cx1) cx1 = bx; if (by < cy1) cy1 = by; if (xe > cx2) cx2 = xe; if (ye > cy2) cy2 = ye;
    }
    if (cx2 >= 0 && g_redrawLand) {
        callRedrawLand(land, cx1, cy1, cx2, cy2);
        static int n = 0;
        if (n++ < 20) logf("land filter: redraw %d,%d..%d,%d\n", cx1, cy1, cx2, cy2);
    }
}

typedef int(__fastcall *HandleMessage_t)(BYTE *, DWORD, void *, int, int, void *);
typedef void(__fastcall *DrawRect_t)(void *, int, DWORD, int, int, int, int, DWORD);
static void *g_queue = nullptr;      // render queue (first DrawRect argument, same every frame)
static DrawRect_t origDrawRect = nullptr;
static int g_researchHud = 0;           // [Research] Hud=1
static DWORD g_frameNo = 0, g_ghostFrame = 0xFFFFFF00;
// Screen-space blits (HUD): display vtable +0x50 "DrawScaled" (WormForge: thiscall display, x, y, bitmap, src x, y,
// w, h, flags). Research: log what goes through it.
typedef void(__fastcall *DrawScaled_t)(void *, int, int, int, BYTE *, int, int, int, int, DWORD);
static DrawScaled_t origDrawScaled = nullptr;
// GORILLA HUD (3.8.1 at 1280×720, found 2026-12-11 by dumping the blits): team flag 20×17 → hidden; team bar 128×17
// (grey border 55, black frame 19, fill in the team colour) → one flat block in the EGA team colour; clock boxes 56×42
// → hidden (the digits are text boxes, EGA already); wind bar 181×17 (white frame, chevrons from the middle, col 90)
// → a blocky arrow from the middle, as long as W:A's chevrons, in light red. Bitmaps persist: repainted only when
// they hold a pixel that is not ours (W:A redrew them).
static int g_hud = 1;                   // [Gorilla] Hud=1
static DWORD teamSlot(int colour);
static DWORD slotRgb(BYTE slot);
static bool hudBlit(BYTE *bmp) {        // false = skip the blit
    int bw = *(int *)(bmp + 0x14), bh = *(int *)(bmp + 0x18), row = *(int *)(bmp + 0x10);
    BYTE *d = *(BYTE **)(bmp + 8);
    if ((bw == 20 && bh == 17) || (bw == 56 && bh == 42)) return false;
    bool bar = bw == 128 && bh == 17, wind = bw == 181 && bh == 17;
    if (!bar && !wind) return true;
    if (!d || row < bw || readable(d, (size_t)row * bh) < (size_t)row * bh) return true;
    static std::map<BYTE *, BYTE> ink;              // per bitmap: the colour we painted
    BYTE mine = ink.count(bmp) ? ink[bmp] : 0;
    bool foreign = false;
    for (int i = 0; i < bh && !foreign; i++) for (int j = 0; j < bw; j++) { BYTE v = d[i * row + j]; if (v && v != mine) { foreign = true; break; } }
    if (!foreign) return true;
    if (bar) {                                       // fill colour = most common pixel that is not frame/border
        int cnt[256] = {0};
        for (int i = 0; i < bh; i++) for (int j = 0; j < bw; j++) cnt[d[i * row + j]]++;
        cnt[0] = cnt[19] = cnt[55] = 0;
        for (int v = 1; v < 256; v++) if (cnt[v]) {             // only coloured pixels count (the active bar flashes white)
            DWORD q = slotRgb((BYTE)v); int qr = q & 0xFF, qg = q >> 8 & 0xFF, qb = q >> 16 & 0xFF;
            if (std::max({qr, qg, qb}) - std::min({qr, qg, qb}) < 60) cnt[v] = 0;
        }
        int best = 0; for (int v = 1; v < 256; v++) if (cnt[v] > cnt[best]) best = v;
        if (!cnt[best]) {                                        // no colour at all: keep our last colour
            if (mine) for (int i = 0; i < bh; i++) for (int j = 0; j < bw; j++) { BYTE &v = d[i * row + j]; v = v ? mine : 0; }
            return true;
        }
        DWORD c = slotRgb((BYTE)best); int r = c & 0xFF, g = c >> 8 & 0xFF, b = c >> 16 & 0xFF;
        static const int team[6][3] = {{255,128,128},{128,128,255},{128,255,128},{255,255,128},{255,128,255},{128,255,255}};
        int t = 0; long bd = LONG_MAX;
        for (int k = 0; k < 6; k++) { long dd = (long)(r-team[k][0])*(r-team[k][0]) + (long)(g-team[k][1])*(g-team[k][1]) + (long)(b-team[k][2])*(b-team[k][2]); if (dd < bd) { bd = dd; t = k; } }
        BYTE slot = (BYTE)teamSlot(t);
        if (!g_osc) for (int i = 0; i < bh; i++) for (int j = 0; j < bw; j++) { BYTE &v = d[i * row + j]; v = v ? slot : 0; }
        else {   std::vector<BYTE> m((size_t)bw * bh);           // osc: the bar's outline + every other row (scanlines)
            for (int i = 0; i < bh; i++) for (int j = 0; j < bw; j++) m[i * bw + j] = d[i * row + j] != 0;
            auto on = [&](int i, int j) { return i >= 0 && i < bh && j >= 0 && j < bw && m[i * bw + j]; };
            for (int i = 0; i < bh; i++) for (int j = 0; j < bw; j++) {
                if (!m[i * bw + j]) { d[i * row + j] = 0; continue; }
                bool edge = !on(i - 1, j) || !on(i + 1, j) || !on(i, j - 1) || !on(i, j + 1);
                d[i * row + j] = edge || i % 3 == 1 ? slot : 0;
            } }
        ink[bmp] = slot;
        logf("gorilla: HUD bar %p fill %u (%06lX) -> team %d, slot %u\n", bmp, best, c, t, slot);
    } else {                                         // wind: extent of the chevrons (anything but frame/black/clear)
        int lo = 999, hi = -1;
        for (int i = 2; i < bh - 2; i++) for (int j = 2; j < bw - 2; j++) { BYTE v = d[i * row + j]; if (v && v != 19 && v != 56) { if (j < lo) lo = j; if (j > hi) hi = j; } }
        const int mid = bw / 2;
        int len = hi < 0 ? 0 : (hi > mid ? hi - mid : -(mid - lo));
        BYTE slot = (BYTE)teamSlot(0);
        for (int i = 0; i < bh; i++) memset(d + i * row, 0, bw);
        int dir = len < 0 ? -1 : 1, n = len < 0 ? -len : len;
        for (int k = 0; k <= n; k++) for (int i = 7; i <= 9; i++) d[i * row + mid + dir * k] = slot;       // shaft, 3 rows
        for (int k = 0; k < 5 && n >= 5; k++) for (int i = 8 - k; i <= 8 + k; i++)                         // head
            d[i * row + mid + dir * (n - 4 + (4 - k))] = slot;
        ink[bmp] = slot;
        {   static int last = -9999; if (len != last) { last = len; logf("gorilla: HUD wind %d px\n", len); } }
        g_windLen = len;
        if (g_look == LOOK_GUNNER) return false;
    }
    return true;
}
static void pollGameKeyTick();
static void toastDraw(void *disp);
static bool g_byoOption = false;          // this look has a BYO variant at all
static void __fastcall hookDrawScaled(void *disp, int edx, int x, int y, BYTE *bmp, int sx, int sy, int sw, int sh, DWORD flags) {
    pollGameKeyTick();   // HUD blits come every frame (the game input call does not: frame 49, then 234 …)
    if (g_off) { origDrawScaled(disp, edx, x, y, bmp, sx, sy, sw, sh, flags); return; }
    if (g_researchHud && g_frameNo > 60 && g_frameNo < 62) {
        int bw = 0, bh = 0, depth = 0;
        if (bmp && readable(bmp, 0x2C) >= 0x2C) { depth = *(int *)(bmp + 0xC); bw = *(int *)(bmp + 0x14); bh = *(int *)(bmp + 0x18); }
        logf("hud blit f%lu at %d,%d bmp %p (%dx%d d%d vt %06lX) src %d,%d %dx%d flags %lX\n", g_frameNo, x, y, bmp, bw, bh, depth,
             bmp ? *(DWORD *)bmp - (DWORD)g_base + 0x400000 : 0, sx, sy, sw, sh, flags);
    }
    if (bmp && readable(bmp, 0x2C) >= 0x2C) {   // log every new bitmap size once (work list for the HUD)
        static std::map<long long, int> seen; int bw = *(int *)(bmp + 0x14), bh = *(int *)(bmp + 0x18);
        long long key = (long long)bw << 32 | (unsigned)bh;
        if (seen.size() < 100 && seen[key]++ == 0) logf("osc: screen blit %dx%d depth %d at %d,%d\n", bw, bh, *(int *)(bmp + 0xC), x >> 16, y >> 16);
    }
    if (g_look == LOOK_GUNNER) gunnerDraw(disp);   // the teletype lines, once per frame, before W:A's HUD
    toastDraw(disp);
    if (g_hud && bmp && readable(bmp, 0x2C) >= 0x2C && *(int *)(bmp + 0xC) == 8 && !hudBlit(bmp)) return;
    origDrawScaled(disp, edx, x, y, bmp, sx, sy, sw, sh, flags);
}
static void installDrawScaled() {
    static bool done = false;
    if (done || !g_display) return;
    done = true;
    void *fn = (*(void ***)g_display)[0x50 / 4];
    if (MH_CreateHook(fn, (void *)&hookDrawScaled, (void **)&origDrawScaled) == MH_OK && MH_EnableHook(fn) == MH_OK)
        logf("gorilla: display DrawScaled hooked at 0x%08lX\n", (DWORD)fn);
}
static int g_waterLift = 4;             // [Display] WaterLift= px the water box reaches above the real surface
static DWORD g_waterRgb = 0xFF5555;    // [Display] Water= (EGA light blue #5555FF), -1 = W:A's
static DWORD g_skyRgb = 0xAA0000;      // [Display] Sky= (R | G<<8 | B<<16; EGA royal blue #0000AA), -1 = W:A's
static DWORD g_skySlot = 0; static bool g_skyFound = false;
static DWORD nearestSlot(DWORD rgb);
extern "C" void *g_drawPolyline;
static void glowTick();
static void oscWater(int x1, int x2, int y);
static void __fastcall hookDrawRect(void *q, int edx, DWORD layer, int x1, int y1, int x2, int y2, DWORD colour) {
    g_queue = q;   // the render queue: wkBallisticHistory draws its blocks through the same DrawRect
    if (g_off) { origDrawRect(q, edx, layer, x1, y1, x2, y2, colour); return; }
    if (layer == 0x1B0000) { g_frameNo++; if (g_osc) glowTick(); if (g_look == LOOK_GUNNER) gunnerTick(); }   // the sky rect comes once per frame
    if (g_researchHud || g_hud || g_byoOption) installDrawScaled();   // BYO looks: per-frame key poll
    if (g_researchHud && g_frameNo > 60 && g_frameNo < 63) {   // research: every rect of a few frames
        static int n = 0;
        if (n++ < 600) logf("hud rect f%lu layer 0x%lX colour %lu  %d,%d .. %d,%d\n", g_frameNo, layer, colour, x1 >> 16, y1 >> 16, x2 >> 16, y2 == 0x7FFFFFFF ? -1 : y2 >> 16);
    }
    if (g_researchHud && g_frameNo == 60 && g_display) {        // research: palettes 1 and 2
        static bool done = false;
        if (!done) { done = true;
            for (int k = 1; k <= 3; k++) { BYTE *pal = *(BYTE **)(g_display + 0x311C + 4 * k); if (!pal || readable(pal, 0x710) < 0x710) continue;
                int used = *(short *)(pal + 0x606);
                for (int i = 0; i < used && i < 256; i++) { BYTE sl = pal[0x608 + i]; logf("hud pal%d #%d slot %u %06lX\n", k, i, sl, *(DWORD *)(pal + 4 + 4 * sl) & 0xFFFFFF); } } }
    }
    if (layer == 0x1B0000 && g_skyRgb != 0xFFFFFFFF && g_display) {   // detail 0: the whole sky is this one rect
        if (!g_skyFound) {
            g_skyFound = true; g_skySlot = nearestSlot(g_skyRgb);
            logf("gorilla: sky rect colour 0x%lX -> slot %lu\n", colour, g_skySlot);
        }
        colour = g_skySlot;
    }
    if (layer == 0x170000 && g_osc && g_drawPolyline) { oscWater(x1 >> 16, x2 >> 16, (y1 >> 16) - g_waterLift); return; }
    if (layer == 0x170000 && g_waterW1 && g_w1DeepSlot) {   // worms1: Worms 1's deep blue, its top further down – it showed
        colour = g_w1DeepSlot;                                //   as a block behind the back waves (aik); the body boxes cover
        if (y2 - y1 > (g_w1DeepDrop << 16)) y1 += g_w1DeepDrop << 16;   //   the gap
    }
    if (layer == 0x170000 && g_waterRgb != 0xFFFFFFFF && g_display) {   // detail 0: deep water = this one rect
        static DWORD slot = 0; if (!slot) { slot = nearestSlot(g_waterRgb); logf("gorilla: water rect colour 0x%lX -> slot %lu\n", colour, slot); }
        colour = slot;
        y1 -= g_waterLift << 16;          // surface a bit higher: nothing of a sinking worm peeks out
    }
    origDrawRect(q, edx, layer, x1, y1, x2, y2, colour);
    if (layer == 0x1B0000 && g_look == LOOK_SCORCH) { scorchStars(q); scorchTrailsDraw(); }
}
static void installDrawRect() {
    static const BYTE pat[] = {0x68, 0x00, 0x00, 0x17, 0x00, 0x33, 0xD2, 0xE8};
    BYTE *p = find("DrawRect", pat, "xxxxxxxx");
    if (!p) return;
    BYTE *fn = p + 12 + *(int32_t *)(p + 8);
    bool ret18 = false;
    for (BYTE *q = fn; q < fn + 0x100; q++)
        if (q[0] == 0xC2 && q[1] == 0x18 && q[2] == 0x00) { ret18 = true; break; }
    if (!ret18) { logf("DrawRect at 0x%08lX: no ret 0x18 – unknown version\n", (DWORD)fn); return; }
    if (MH_CreateHook(fn, (void *)&hookDrawRect, (void **)&origDrawRect) == MH_OK && MH_EnableHook(fn) == MH_OK)
        logf("DrawRect hooked at 0x%08lX\n", (DWORD)fn);
    else logf("DrawRect hook FAILED\n");
}


// ---------------------------------------------------------------- shared drawing helpers
static DWORD g_objLayer = 0x20000;   // render layer of wkBallisticHistory's own blocks (in front of worms and land)
static DWORD nearestSlot(DWORD rgb) {   // rgb = R | G<<8 | B<<16, among palettes #1/#2
    long best = 0x7FFFFFFF; DWORD slot = 0;
    for (int k = 1; k <= 2 && g_display; k++) {
        BYTE *pal = *(BYTE **)(g_display + 0x311C + 4 * k);
        if (!pal || readable(pal, 0x710) < 0x710) continue;
        int used = *(short *)(pal + 0x606);
        for (int i = 0; i < used && i < 256; i++) {
            BYTE sl = pal[0x608 + i]; DWORD c = *(DWORD *)(pal + 4 + 4 * sl) & 0xFFFFFF;
            int dr = (int)(c & 0xFF) - (int)(rgb & 0xFF), dg = (int)(c >> 8 & 0xFF) - (int)(rgb >> 8 & 0xFF), db = (int)(c >> 16) - (int)(rgb >> 16);
            long d = 3L * dr * dr + 4L * dg * dg + 2L * db * db;
            if (d < best) { best = d; slot = sl; }
        }
    }
    return slot;
}
static void installDrawLocal() {
    // DrawSpriteGlobal and DrawSpriteLocal share their first bytes; Local follows Global at +0x80 (wkHatFun)
    static const BYTE pat[] = "\x8B\x91\x00\x00\x00\x00\x81\xFA\x00\x00\x00\x00\x56\x57\x8B\x7C\x24\x10\x8B\xF0\x7D\x5B\x8B\x01\x83\xC0\xE8\x78\x54\x89\x01\x8D\x44\x08\x04\x89\x84\x91\x00\x00\x00\x00\x8B\x91\x00\x00\x00\x00";
    BYTE *g = find("DrawSpriteGlobal", pat, "??????xx????xxxxxxxxxxxxxxxxxxxxxxxxxx????xx????");
    if (!g) return;
    BYTE *fn = g + 0x80;
    if (MH_CreateHook(fn, (void *)&stubDrawLocal, &g_origDrawLocal) == MH_OK && MH_EnableHook(fn) == MH_OK)
        logf("worms: DrawSpriteLocal 0x%08lX hooked\n", (DWORD)fn);
}
// ---------------------------------------------------------------- research: object log ([Research] Objects=1)
// Every RENDER_SCENE of a worm: climb CTask::Parent (+0x4) to the root, walk all children (CList at +0x8:
// Count +0x10, array +0x14) and log every new combination of class (+0x20), MaskIndex (+0x38) and vtable.
static HandleMessage_t origWormMessage = nullptr;
static std::map<unsigned long long, int> g_seen;
static int g_walkTick = 0;
// Mask objects cut from masks.img (3.8.1, found 2026-12-03):
//  DDGame+0x46C..0x488 (built in ConstructDDGame by 0x57DB20) and Landscape+0x8C..0xC4 (0x57BD20 via 0x57AAC0).
//  DDGame = Landscape+0x4, Landscape = DDGame+0x20 (vtable 0x66B208).
struct MaskRef { const char *name; DWORD ptr; };
static MaskRef g_masks[32]; static int g_nMasks = 0;
static bool isLandscape(BYTE *l) {
    return l && readable(l, 0xC8) >= 0xC8 && *(DWORD *)l == (DWORD)g_base + (0x66B208 - 0x400000);
}
static void findMasks(BYTE *task) {
    // try every pointer in the task's first 0x200 bytes (and one level deeper) as DDGame candidate
    for (int pass = 0; pass < 2 && !g_ddgame; pass++)
        for (int o = 0; o < 0x200 && !g_ddgame; o += 4) {
            BYTE *p = *(BYTE **)(task + o);
            if (pass == 1 && p && readable(p, 0x200) >= 0x200) {
                for (int o2 = 0; o2 < 0x200 && !g_ddgame; o2 += 4) {
                    BYTE *q = *(BYTE **)(p + o2);
                    if (q && readable(q, 0x490) >= 0x490 && isLandscape(*(BYTE **)(q + 0x20))) g_ddgame = q;
                }
            } else if (p && readable(p, 0x490) >= 0x490 && isLandscape(*(BYTE **)(p + 0x20))) g_ddgame = p;
        }
    if (!g_ddgame) return;
    static const char *dn[] = {"dd46C(7x5@45,7)", "dd470(worm9x16)", "dd474(circle19@46,36)", "dd478(24x29@0,32)",
                               "dd47C(1px@0,0)", "dd480(1px@45,7)", "dd484(bar101x18)", "dd488(shield20x27)"};
    // Filled again in every match (g_ddgame is reset per match): start from 0. Without this, match 2 wrote past
    // g_masks[32] into the globals behind it (origWormMessage) → W:A jumped into garbage (2026-12-11, 2 crashes).
    g_nMasks = 0;
    for (int i = 0; i < 8 && g_nMasks < 32; i++) g_masks[g_nMasks++] = {dn[i], *(DWORD *)(g_ddgame + 0x46C + 4 * i)};
    BYTE *land = *(BYTE **)(g_ddgame + 0x20);
    static const struct { int off; const char *n; } ln[] = {
        {0x8C, "L8C(circle)"}, {0x90, "L90(vase@104,8)"}, {0x94, "L94(bubble?@200,3)"}, {0x98, "L98(square@136,8)"},
        {0x9C, "L9C(diamond@165,6)"}, {0xA0, "LA0(@320,0)"}, {0xA4, "LA4(@256,0)"}, {0xA8, "LA8(@288,0)"},
        {0xB0, "LB0(@320,32)"}, {0xB4, "LB4(@288,32)"}, {0xB8, "LB8(dot6)"}, {0xBC, "LBC(dot5)"}, {0xC0, "LC0(dot4)"},
        {0xC4, "LC4(dot3)"}};
    for (auto &e : ln) if (g_nMasks < 32) g_masks[g_nMasks++] = {e.n, *(DWORD *)(land + e.off)};
    if (!g_research) return;
    logf("research: DDGame %p, landscape %p, %d mask pointers\n", g_ddgame, land, g_nMasks);
    for (int i = 0; i < g_nMasks; i++) logf("  mask %-22s %08lX\n", g_masks[i].name, g_masks[i].ptr);
}
static void scanForMasks(BYTE *t, int cls, DWORD vt) {
    size_t n = readable(t, 0x800);
    for (size_t o = 0; o + 4 <= n; o += 4) {
        DWORD v = *(DWORD *)(t + o);
        for (int i = 0; i < g_nMasks; i++) {
            if (!g_masks[i].ptr || v != g_masks[i].ptr) continue;
            unsigned long long key = 0x8000000000000000ull | ((unsigned long long)(vt - (DWORD)g_base) << 24) |
                                     ((unsigned)o << 8) | (unsigned)i;
            if (g_seen.count(key)) continue;
            g_seen[key] = 1;
            logf("maskref: class %2d (vt %06lX) +0x%03X -> %s\n", cls, vt - (DWORD)g_base + 0x400000, (unsigned)o,
                 g_masks[i].name);
        }
    }
}
static void walk(BYTE *t, int depth) {
    if (!t || depth > 12 || readable(t, 0x100) < 0x100) return;
    DWORD vt = *(DWORD *)t; int cls = *(int *)(t + 0x20);
    if (g_nMasks) scanForMasks(t, cls, vt);
    int n = *(int *)(t + 0x10); BYTE **arr = *(BYTE ***)(t + 0x14);
    if (n <= 0 || n > 4096 || !arr || readable((BYTE *)arr, 4 * n) < (size_t)(4 * n)) return;
    for (int i = 0; i < n; i++) walk(arr[i], depth + 1);
}
// ---------------------------------------------------------------- wkBallisticHistory proof of concept
// [Worms] Mode=worms1: the worm is drawn with a Worms 1 (DOS) sprite, every source
// pixel as a Scale × Scale block (runs of one colour merged into one DrawRect). The sheet comes from the
// user's own Worms 1 copy (../wkwormsone/tools/export_sheet.py → worms1.bin: "W1S1", u16 w, h, pixels, 256 RGB).
// Cells 16 × 16, 20 per row. Row 0: 0 standing, 0–4 walking (flat), 5–9 (downhill?), 10–14 (uphill?) – the
// inchworm cycle; rows 1–5 the same holding a weapon (1 = bazooka). Facing right as drawn in the sheet.
static int g_w1Scale = 2, g_w1Snap = 1;
static std::string g_w1Path;
static std::vector<BYTE> g_w1Pix; static int g_w1W = 0, g_w1H = 0; static BYTE g_w1Bg = 0;
static DWORD g_w1Slot[256]; static bool g_w1Slots = false;
static int g_w1AnchorX = 8, g_w1AnchorY = 15;   // feet / middle in the standing cell (row 0, col 0), from the pixels
// ---- Worms 1 graphics straight from the player's own Worms 1 copy (nothing from Team17 ships with the module).
// Team17's GSC3 packing, rebuilt from WRMS.EXE (see README / tools/gsc3.py): token byte – bit 7 back-reference,
// bits 5–6 = number of extra big-endian count bytes, count = value + 1; a back-reference is followed by an offset byte
// (bits 6–7 = extra bytes, distance = value + 1). Checksum: h = rol(h, 1) ^ byte over the unpacked data.
static bool gsc3Unpack(const std::vector<BYTE> &d, std::vector<BYTE> &out) {
    if (d.size() < 12 || memcmp(d.data(), "GSC3", 4)) return false;
    DWORD chk = *(const DWORD *)(d.data() + 4), size = *(const DWORD *)(d.data() + 8);
    if (size > 16u << 20) return false;
    out.clear(); out.reserve(size);
    size_t p = 12;
    while (out.size() < size) {
        if (p >= d.size()) return false;
        BYTE b = d[p++];
        DWORD v = b & 0x1F;
        for (int i = 0; i < ((b >> 5) & 3); i++) { if (p >= d.size()) return false; v = v << 8 | d[p++]; }
        DWORD n = v + 1;
        if (b & 0x80) {
            if (p >= d.size()) return false;
            BYTE c = d[p++]; DWORD o = c & 0x3F;
            for (int i = 0; i < ((c >> 6) & 3); i++) { if (p >= d.size()) return false; o = o << 8 | d[p++]; }
            if (o + 1 > out.size()) return false;
            size_t s = out.size() - (o + 1);
            for (DWORD i = 0; i < n; i++) out.push_back(out[s + i]);
        } else {
            if (p + n > d.size()) return false;
            out.insert(out.end(), d.begin() + p, d.begin() + p + n); p += n;
        }
    }
    out.resize(size);
    DWORD h = 0;
    for (BYTE c : out) h = (h << 1 | h >> 31) ^ c;
    return h == chk;
}
static bool readFile(const std::string &path, std::vector<BYTE> &d) {
    FILE *f = fopen(path.c_str(), "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    d.resize(n > 0 ? n : 0);
    bool ok = n > 0 && fread(d.data(), 1, n, f) == (size_t)n;
    fclose(f);
    return ok;
}
static std::string g_w1Dir;               // [Worms] Worms1Dir= (empty: look in the usual GOG / Steam folders)
// Worms 1's small font DATA\MARS\FONT2: 296 × 24, not packed; 4 bands of 6 rows (white, yellow, blue, red = the team
// colours), 59 characters of 5 px each, ' ' … 'Z' (upper case only), index 128 = background, 15 = black shadow.
static std::vector<BYTE> g_font;
static const int FONT_W = 296, FONT_ROWS = 6, FONT_CW = 5;
static void loadFont(const std::string &d) {
    std::vector<BYTE> raw, un;
    if (!g_font.empty() || !readFile(d + "DATA\\MARS\\FONT2", raw)) return;
    if (raw.size() >= 4 && !memcmp(raw.data(), "GSC3", 4)) { if (!gsc3Unpack(raw, un)) return; raw.swap(un); }
    if (raw.size() < (size_t)FONT_W * FONT_ROWS * 4) return;
    g_font = raw;
    logf("worms1: font FONT2 (%u bytes)\n", (unsigned)raw.size());
}
static bool buildFromWorms1(const std::string &dir) {
    std::vector<BYTE> raw, worms, cross, pal;
    std::string d = dir;
    if (!d.empty() && d.back() != '\\' && d.back() != '/') d += '\\';
    if (!readFile(d + "DATA\\MARS\\WORMS", raw) || !gsc3Unpack(raw, worms) || worms.size() % 320) return false;
    if (!readFile(d + "DATA\\MARS\\CROSS", raw) || !gsc3Unpack(raw, cross) || cross.size() % 320) cross.clear();
    if (!readFile(d + "DATA\\MARS\\COLTAB1", pal) || pal.size() < 1024) return false;
    loadFont(d);
    {   std::vector<BYTE> w;
        if (readFile(d + "DATA\\WATER", raw) && gsc3Unpack(raw, w) && w.size() == 40 * 9 * 264) { g_w1Water = w; logf("worms1: water waves DATA\\WATER\n"); }
      // the water blues: the strip's colour indices 80..95 are theme colours – MARS has greens there, JUNK the blue sea
      // aik's reference shot shows (aik's capture 2026-12-10, 5 rows of blues + deep (0,113,207) = JUNK index 89)
      std::vector<BYTE> jp; if (readFile(d + "DATA\\JUNK\\COLTAB1", jp) && jp.size() >= 1024) {
          for (int i = 0; i < 16; i++) g_w1WaterRgb[i] = jp[(80 + i) * 4 + 1] | jp[(80 + i) * 4 + 2] << 8 | jp[(80 + i) * 4 + 3] << 16;
          g_w1WaterRgbOk = true; logf("worms1: water colours DATA\\JUNK\\COLTAB1\n"); } }
    // 320 wide: WORMS (y 0–783), CROSS = 8 gravestones (y 784–809), then our own 8 rows: the crosshair, which Worms 1
    // draws in code – white plus with an open centre (W:A's palettes have no pure black for an outline).
    static const char *cross7[7] = { ".......", "...w...", "...w...", ".ww.ww.", "...w...", "...w...", "......." };
    BYTE bg = worms[0];
    std::vector<BYTE> extra(320 * 8, bg);
    for (int y = 0; y < 7; y++) for (int x = 0; x < 7; x++) if (cross7[y][x] == 'w') extra[y * 320 + x] = 1;   // 1 = white
    g_w1Pix = worms;
    if (cross.empty()) cross.assign(320 * 26, bg);    // keep the layout of worms1-map.txt
    g_w1Pix.insert(g_w1Pix.end(), cross.begin(), cross.end());
    g_w1Pix.insert(g_w1Pix.end(), extra.begin(), extra.end());
    g_w1W = 320; g_w1H = (int)(g_w1Pix.size() / 320);
    for (int i = 0; i < 256; i++) memcpy(g_w1Rgb + i * 3, pal.data() + i * 4 + 1, 3);   // COLTAB1: 256 × (0, R, G, B)
    logf("worms1: graphics from %s (WORMS + CROSS + COLTAB1, checksums ok)\n", dir.c_str());
    return true;
}
// A Worms 1 folder as the user sees it is not always the folder with DATA\MARS: the Steam edition (app 70640) ships
// a DOSBox wrapper with the CD files in WormsCD\ and an installed copy in DriveC\WORMS\ (both identical to the CD).
static bool buildFromAny(const std::string &dir) {
    std::string d = dir;
    if (!d.empty() && d.back() != '\\' && d.back() != '/') d += '\\';
    for (const char *sub : { "", "WormsCD\\", "DriveC\\WORMS\\" })
        if (buildFromWorms1(d + sub)) return true;
    return false;
}
// Steam libraries: the Steam folder from the registry, plus every "path" line in steamapps\libraryfolders.vdf.
// The vdf is plain text, paths are written with doubled backslashes ("D:\\SteamLibrary").
static void steamLibraries(std::vector<std::string> &out) {
    char buf[MAX_PATH]; DWORD n = sizeof buf;
    if (RegGetValueA(HKEY_CURRENT_USER, "Software\\Valve\\Steam", "SteamPath", RRF_RT_REG_SZ, nullptr, buf, &n) != ERROR_SUCCESS)
        return;
    std::string steam = buf;
    std::replace(steam.begin(), steam.end(), '/', '\\');
    out.push_back(steam);
    std::vector<BYTE> vdf;
    if (!readFile(steam + "\\steamapps\\libraryfolders.vdf", vdf)) return;
    std::string s(vdf.begin(), vdf.end());
    for (size_t p = 0; (p = s.find("\"path\"", p)) != std::string::npos; ) {
        size_t a = s.find('"', p + 6), b = a == std::string::npos ? a : s.find('"', a + 1);
        if (b == std::string::npos) break;
        std::string lib;
        for (size_t i = a + 1; i < b; i++) { lib += s[i]; if (s[i] == '\\' && i + 1 < b && s[i + 1] == '\\') i++; }
        out.push_back(lib);
        p = b + 1;
    }
}
static bool findWorms1() {
    if (!g_w1Dir.empty()) {
        if (buildFromAny(g_w1Dir)) return true;
        logf("worms1: no Worms 1 graphics in Worms1Dir=%s (needs DATA\\MARS\\WORMS)\n", g_w1Dir.c_str());
        return false;
    }
    std::vector<std::string> libs;
    steamLibraries(libs);
    for (const std::string &l : libs)
        if (buildFromAny(l + "\\steamapps\\common\\Worms")) return true;
    static const char *guess[] = {                    // Worms United (GOG), Worms (Steam) and next to W:A
        "C:\\GOG Games\\Worms United", "D:\\GOG Games\\Worms United", "C:\\GOG Games\\Worms", "D:\\GOG Games\\Worms",
        "C:\\Program Files (x86)\\GOG Galaxy\\Games\\Worms United", "C:\\Program Files (x86)\\GOG.com\\Worms United",
        "C:\\Program Files (x86)\\Steam\\steamapps\\common\\Worms", "C:\\Program Files\\Steam\\steamapps\\common\\Worms",
        "D:\\SteamLibrary\\steamapps\\common\\Worms", "..\\Worms United", "..\\Worms", "Worms1" };
    for (const char *g : guess) if (buildFromAny(g)) return true;
    logf("worms1: Worms 1 not found – set [Worms] Worms1Dir= to your Worms 1 / Worms United folder (the one with DATA\\MARS)\n");
    logf("worms1: legal sources: \"Worms\" on Steam (app 70640) or \"Worms United\" on GOG – often a euro or two on sale\n");
    return false;
}
static bool finishSheet();
// "chimp mode": own pixel worms + own water in the Worms 1 style (tools/make_w1chimp.py) – no Worms 1 copy needed.
// [Worms] Chimp=auto (default: own graphics only when no Worms 1 is found), 1 = always own, 0 = never.
static std::string g_w1MapPath;
static int g_w1Chimp = 2;
static bool g_chimpOn = false;         // own graphics active
static int g_miniHatScale = 0;         // [Gorilla] MiniHatScale= (0 = auto: 2 in chimp mode)                 // 0 never, 1 always, 2 auto
static std::string g_chimpSheet, g_chimpMap, g_chimpWater;
static bool loadChimpWater() {
    std::vector<BYTE> d;
    const size_t n = 40 * 9 * 264;
    if (!readFile(g_chimpWater, d) || d.size() < 4 + n + 48 || memcmp(d.data(), "W1W1", 4)) {
        logf("worms1: chimp water %s missing – W:A's waves\n", g_chimpWater.c_str()); return false; }
    g_w1Water.assign(d.begin() + 4, d.begin() + 4 + n);
    for (int i = 0; i < 16; i++) { const BYTE *c = d.data() + 4 + n + 3 * i; g_w1WaterRgb[i] = c[0] | c[1] << 8 | c[2] << 16; }
    g_w1WaterRgbOk = true;
    logf("worms1: chimp water %s\n", g_chimpWater.c_str());
    return true;
}
static bool loadWorms1() {
    FILE *f = g_w1Path.empty() ? nullptr : fopen(g_w1Path.c_str(), "rb");
    if (!f) {                             // normal case: no prepared sheet → straight from Worms 1, else our own
        if (g_w1Chimp != 1 && findWorms1()) return finishSheet();
        if (g_w1Chimp == 0) return false;
        logf("worms1: chimp mode – own Worms 1 style graphics (%s)\n", g_w1Chimp == 1 ? "Chimp=1" : "no Worms 1 found");
        g_w1Path = g_chimpSheet; g_w1MapPath = g_chimpMap; g_chimpOn = true;
        loadChimpWater();
        f = fopen(g_w1Path.c_str(), "rb");
        if (!f) { logf("worms1: chimp sheet %s missing\n", g_w1Path.c_str()); return false; }
    }
    char magic[4]; unsigned short wh[2];
    bool ok = fread(magic, 1, 4, f) == 4 && !memcmp(magic, "W1S1", 4) && fread(wh, 2, 2, f) == 2;
    if (ok) {
        g_w1W = wh[0]; g_w1H = wh[1]; g_w1Pix.resize((size_t)g_w1W * g_w1H);
        ok = fread(g_w1Pix.data(), 1, g_w1Pix.size(), f) == g_w1Pix.size() && fread(g_w1Rgb, 1, 768, f) == 768;
    }
    fclose(f);
    if (!ok) { logf("worms1: %s is not a W1S1 sheet\n", g_w1Path.c_str()); return false; }
    return finishSheet();
}
static bool finishSheet() {
    g_w1Bg = g_w1Pix[0];
    int x0 = 99, x1 = -1, y1 = -1;   // anchor: standing frame's horizontal middle and lowest row
    for (int y = 0; y < 16; y++) for (int x = 0; x < 16; x++)
        if (g_w1Pix[y * g_w1W + x] != g_w1Bg) { if (x < x0) x0 = x; if (x > x1) x1 = x; if (y > y1) y1 = y; }
    if (x1 >= 0) { g_w1AnchorX = (x0 + x1) / 2; g_w1AnchorY = y1; }
    logf("worms1: sheet %d x %d, background %d, anchor %d,%d, scale %d, snap %d\n", g_w1W, g_w1H, g_w1Bg, g_w1AnchorX, g_w1AnchorY, g_w1Scale, g_w1Snap);
    return true;
}
// ---- mapping table (worms1-map.txt, see there): W:A sprite → rectangle strip in the Worms 1 sheet
struct W1Entry { std::string name; bool prefix = false; int x = 0, y = 0, w = 16, h = 16, frames = 1, sx = 16, sy = 0; bool feet = false, flip = false;
                 char glyph = 0; bool shot = false;   // GUNNER: glyph=C draws one character on the 8×14 text grid; shot = a projectile
                 int mode = 0;            // 0 cycle (progress picks the frame), 1 aim (band from the aim angle), 2 slope (band from the name's d/u)
                 int bx = 80, by = 0;     // band step: band 0 flat, 1 down, 2 up
                 int size = 100;
                 bool flipInv = false;
                 int tint = 0;
                 bool align = false;      // feet: put the lowest worm-body (pink) row of each cell where the standing worm has it            // 1 = worm body red, 2 = weapon red (marks animations without own entry)    // flip 2: the sheet faces left (mirror when W:A's sprite faces right)
                 int rot = 0;             // frame offset (Worms 1 rotation strips start at another angle than W:A's)
                 int offx = 0, offy = 0;
                 int spin = 0;
                 int vec = 0; };          // vec=<shape>: wkBallisticHistory vector shape instead of sheet pixels (see VEC_NAMES)          // spin=N: frame from the world position (one turn step per N px) – bananas tumble   // shift in sheet pixels       // % of the block size (objects that are too big in Worms 1 proportions)
static std::vector<W1Entry> g_w1Worm, g_w1Obj;
static const char *baseName(const char *name) {               // "gfx0\wbaz.spr|wbaz.spr" → "wbaz.spr"
    if (!name) return nullptr;
    const char *bar = strrchr(name, '|');
    return bar ? bar + 1 : name;
}
static int vecCode(const char *n);
static bool loadWorms1Map() {
    FILE *f = fopen(g_w1MapPath.c_str(), "r");
    if (!f) { logf("worms1: map %s not found\n", g_w1MapPath.c_str()); return false; }
    char line[512]; std::vector<W1Entry> *cur = nullptr; int n = 0;
    while (fgets(line, sizeof line, f)) {
        if (char *h = strchr(line, '#')) *h = 0;
        char name[128], anchor[16] = "c", opt[4][32] = {}; W1Entry e; int flip = 0;
        if (sscanf(line, " [%15[^]]]", anchor) == 1) { cur = !_stricmp(anchor, "worm") ? &g_w1Worm : !_stricmp(anchor, "object") ? &g_w1Obj : nullptr; continue; }
        int k = sscanf(line, "%127s %d %d %d %d %d %d %d %15s %d %31s %31s %31s %31s", name, &e.x, &e.y, &e.w, &e.h, &e.frames, &e.sx, &e.sy, anchor, &flip,
                       opt[0], opt[1], opt[2], opt[3]);
        if (k < 5 || !cur) continue;
        for (int i = 0; i < 4 && i + 10 < k; i++) {          // options: aim | slope | band=dx,dy | size=percent
            if (!_stricmp(opt[i], "aim")) e.mode = 1;
            else if (!_stricmp(opt[i], "slope")) e.mode = 2;
            else if (!_strnicmp(opt[i], "band=", 5)) sscanf(opt[i] + 5, "%d,%d", &e.bx, &e.by);
            else if (!_strnicmp(opt[i], "size=", 5)) e.size = atoi(opt[i] + 5);
            else if (!_strnicmp(opt[i], "rot=", 4)) e.rot = atoi(opt[i] + 4);
            else if (!_stricmp(opt[i], "tint=body")) e.tint = 1;
            else if (!_stricmp(opt[i], "align")) e.align = true;
            else if (!_stricmp(opt[i], "tint=gun")) e.tint = 2;
            else if (!_stricmp(opt[i], "tint=all")) e.tint = 3;
            else if (!_strnicmp(opt[i], "off=", 4)) sscanf(opt[i] + 4, "%d,%d", &e.offx, &e.offy);
            else if (!_strnicmp(opt[i], "spin=", 5)) e.spin = atoi(opt[i] + 5);
            else if (!_strnicmp(opt[i], "glyph=", 6)) e.glyph = opt[i][6] && opt[i][7] ? (char)atoi(opt[i] + 6) : opt[i][6];
            else if (!_stricmp(opt[i], "shot")) e.shot = true;
            else if (!_strnicmp(opt[i], "vec=", 4)) e.vec = vecCode(opt[i] + 4);
        }
        e.name = name;
        if (!e.name.empty() && e.name.back() == '*') { e.prefix = true; e.name.pop_back(); }
        if (e.frames < 1) e.frames = 1;
        e.feet = !_stricmp(anchor, "feet"); e.flip = flip != 0; e.flipInv = flip == 2;
        cur->push_back(e); n++;
    }
    fclose(f);
    logf("worms1: map %s – %u worm, %u object entries\n", g_w1MapPath.c_str(), (unsigned)g_w1Worm.size(), (unsigned)g_w1Obj.size());
    return n > 0;
}
// ---- two graphics sets per look: [0] own ("out of the box": chimp worms / own drawings), [1] BYO (bring your own:
// Worms 1 folder, or a sheet made from your own GORILLA.BAS). Both are loaded at start; Ctrl+B switches in a match
// (purely local drawing → no desync). The water is baked into layer.spr when a match loads → it follows next match.
struct SheetSet { bool ok = false; std::vector<BYTE> pix; int w = 0, h = 0; BYTE rgb[768];
                  std::vector<W1Entry> worm, obj; std::vector<BYTE> water; DWORD waterRgb[16]; bool waterOk = false; };
static SheetSet g_set[2];
static int g_setCur = -1;
static bool g_w1Look = false;             // worms1 look: own = chimp files, BYO = the Worms 1 folder
static int g_sheetGen = 0;                // bumped on every switch – caches keyed on sheet cells check it
static std::string g_looksDir;
static bool loadSheetFile(const std::string &path) {
    FILE *f = fopen(path.c_str(), "rb");
    if (!f) { logf("worms1: sheet %s missing\n", path.c_str()); return false; }
    char magic[4]; unsigned short wh[2];
    bool ok = fread(magic, 1, 4, f) == 4 && !memcmp(magic, "W1S1", 4) && fread(wh, 2, 2, f) == 2;
    if (ok) {
        g_w1W = wh[0]; g_w1H = wh[1]; g_w1Pix.resize((size_t)g_w1W * g_w1H);
        ok = fread(g_w1Pix.data(), 1, g_w1Pix.size(), f) == g_w1Pix.size() && fread(g_w1Rgb, 1, 768, f) == 768;
    }
    fclose(f);
    if (!ok) { logf("worms1: %s is not a W1S1 sheet\n", path.c_str()); return false; }
    return finishSheet();
}
static void stash(int k) {
    SheetSet &s = g_set[k];
    s.ok = true; s.pix = g_w1Pix; s.w = g_w1W; s.h = g_w1H; memcpy(s.rgb, g_w1Rgb, 768);
    s.worm = g_w1Worm; s.obj = g_w1Obj; s.water = g_w1Water; memcpy(s.waterRgb, g_w1WaterRgb, sizeof s.waterRgb); s.waterOk = g_w1WaterRgbOk;
    g_w1Worm.clear(); g_w1Obj.clear(); g_w1Water.clear(); g_w1WaterRgbOk = false;
}
static void useSet(int k) {
    const SheetSet &s = g_set[k];
    g_w1Pix = s.pix; g_w1W = s.w; g_w1H = s.h; memcpy(g_w1Rgb, s.rgb, 768);
    g_w1Worm = s.worm; g_w1Obj = s.obj; g_w1Water = s.water; memcpy(g_w1WaterRgb, s.waterRgb, sizeof s.waterRgb); g_w1WaterRgbOk = s.waterOk;
    finishSheet();
    g_chimpOn = k == 0 && g_w1Look;
    g_w1Slots = false; g_sheetGen++; g_waterX0 = -1; g_setCur = k;
    logf("graphics: %s\n", k ? "BYO" : "own");
}
// Is there BYO material for look i (for the lobby list – without loading it)?
static bool fileExists(const std::string &p) { DWORD a = GetFileAttributesA(p.c_str()); return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY); }
static void steamLibraries(std::vector<std::string> &out);
static bool worms1Present() {
    std::vector<std::string> bases;
    if (!g_w1Dir.empty()) bases.push_back(g_w1Dir);
    else {
        std::vector<std::string> libs; steamLibraries(libs);
        for (auto &l : libs) bases.push_back(l + "\\steamapps\\common\\Worms");
        for (const char *g : { "C:\\GOG Games\\Worms United", "D:\\GOG Games\\Worms United", "C:\\GOG Games\\Worms", "D:\\GOG Games\\Worms",
                               "C:\\Program Files (x86)\\GOG Galaxy\\Games\\Worms United", "C:\\Program Files (x86)\\GOG.com\\Worms United",
                               "C:\\Program Files (x86)\\Steam\\steamapps\\common\\Worms", "C:\\Program Files\\Steam\\steamapps\\common\\Worms",
                               "D:\\SteamLibrary\\steamapps\\common\\Worms", "..\\Worms United", "..\\Worms", "Worms1" }) bases.push_back(g);
    }
    for (std::string b : bases) {
        if (!b.empty() && b.back() != '\\' && b.back() != '/') b += '\\';
        for (const char *sub : { "", "WormsCD\\", "DriveC\\WORMS\\" }) if (fileExists(b + sub + "DATA\\MARS\\WORMS")) return true;
    }
    return false;
}
static std::string byoSheetOf(int look) {             // "" = no BYO variant
    if (look == LOOK_WORMS1) return "worms1";
    std::string dir = g_looksDir + "\\" + LOOKS[look].key; char b[MAX_PATH] = "";
    GetPrivateProfileStringA("Worms", "ByoSheet", "", b, sizeof b, (dir + "\\look.ini").c_str());
    if (!*b) return "";
    std::string q = b; if (q.size() < 2 || (q[1] != ':' && q[0] != '\\' && q[0] != '/')) q = dir + "\\" + q;
    return q;
}
static bool byoAvailable(int look) {
    std::string b = byoSheetOf(look);
    return b == "worms1" ? worms1Present() : !b.empty() && fileExists(b);
}
static const char *byoName(int look) { return look == LOOK_WORMS1 ? "your Worms 1" : look == LOOK_GORILLA ? "your GORILLA.BAS" : "your own copy"; }
static const char *byoHowTo(int look) {
    return look == LOOK_WORMS1 ? "set [Worms1] Worms1Dir= in wkBallisticHistory.ini (Worms on Steam / Worms United on GOG)"
         : look == LOOK_GORILLA ? "make gorilla-byo.bin from your own GORILLA.BAS (tools/byo_gorilla.py)" : "see the README";
}
static const W1Entry *findEntry(const std::vector<W1Entry> &tab, const char *name) {
    for (const W1Entry &e : tab) {
        if (e.prefix ? !_strnicmp(name ? name : "", e.name.c_str(), e.name.size()) : (name && !_stricmp(name, e.name.c_str()))) return &e;
    }
    return nullptr;
}
static DWORD g_w1SlotTint[4][256];      // + [3] everything → red (objects without a Worms 1 counterpart)        // [0] as is, [1] pink (worm body) → red, [2] grey (weapons) → red
static bool ensureW1Slots() {
    if (!g_w1Slots && g_display) {
        g_w1Slots = true;
        for (int i = 0; i < 256; i++) {
            int r = g_w1Rgb[i * 3], g = g_w1Rgb[i * 3 + 1], b = g_w1Rgb[i * 3 + 2];
            g_w1Slot[i] = nearestSlot(r | g << 8 | b << 16);
            int lum = (r * 3 + g * 6 + b) / 10;
            int rr = lum * 3 / 2 > 255 ? 255 : lum * 3 / 2, gg = lum / 5;      // same brightness, red
            DWORD red = nearestSlot(rr | gg << 8 | gg << 16);
            bool pink = r > 150 && r > g + 30 && b > 60;                         // worm body
            bool grey = abs(r - g) < 24 && abs(g - b) < 24 && r > 50 && r < 240; // weapons (not white, not black)
            g_w1SlotTint[0][i] = g_w1Slot[i];
            g_w1SlotTint[1][i] = pink ? red : g_w1Slot[i];
            g_w1SlotTint[2][i] = grey ? red : g_w1Slot[i];
            g_w1SlotTint[3][i] = red;
        }
    }
    return g_w1Slots;
}
// Lowest row with worm-body colour (pink) in a sheet rectangle, cached; standing worm: = g_w1AnchorY.
static int pinkBottom(int rx, int ry, int w, int h) {
    static std::map<long long, int> cache;
    static int gen = -1; if (gen != g_sheetGen) { cache.clear(); gen = g_sheetGen; }
    long long key = (long long)rx << 32 | (unsigned)ry << 8 | (unsigned)h;
    auto it = cache.find(key);
    if (it != cache.end()) return it->second;
    int bottom = ry + g_w1AnchorY;
    for (int y = h - 1; y >= 0; y--) {
        bool found = false;
        for (int x = 0; x < w && !found; x++) {
            BYTE c = g_w1Pix[(size_t)(ry + y) * g_w1W + rx + x];
            int r = g_w1Rgb[c * 3], g = g_w1Rgb[c * 3 + 1], b = g_w1Rgb[c * 3 + 2];
            found = c != g_w1Bg && r > 150 && r > g + 30 && b > 60;
        }
        if (found) { bottom = ry + y; break; }
    }
    return cache[key] = bottom;
}
// ================================================================ wkBallisticHistory: vector drawing
// Everything is a polyline through W:A's own DrawPolyline (3.8.1 0x541DD0, render command 8 – the rope's): EAX =
// scene (the render queue, = DrawRect's first argument), EDI = point count, stack: points (x, y, 0 – 16.16 world
// coordinates, 12 bytes each), palette slot; ret 8. No layer: drawn like the rope, in front of the landscape.
// Colours: 8 shades of phosphor green in palette #3 (the map colours – wkBallisticHistory owns the land's colours anyway,
// see oscPalette). Afterglow: every polyline of a frame is kept for Glow frames and drawn again, fading.
extern "C" void *g_drawPolyline;
void *g_drawPolyline = nullptr;
extern "C" void __cdecl drawPolyline(void *scene, DWORD count, const void *points, DWORD colour);
asm(R"(
.intel_syntax noprefix
.globl _drawPolyline
_drawPolyline:
    push ebp
    mov  ebp, esp
    push edi
    push dword ptr [ebp+20]
    push dword ptr [ebp+16]
    mov  edi, [ebp+12]
    mov  eax, [ebp+8]
    call dword ptr [_g_drawPolyline]
    pop  edi
    pop  ebp
    ret
.att_syntax
)");
static const char *VEC_NAMES[] = {"", "worm", "hat", "ball", "mine", "drum", "crate", "ring", "gas", "flame", "arrow", "grave"};
enum { V_NONE, V_WORM, V_HAT, V_BALL, V_MINE, V_DRUM, V_CRATE, V_RING, V_GAS, V_FLAME, V_ARROW, V_GRAVE, V_COUNT };
static int vecCode(const char *n) {
    for (int i = 1; i < V_COUNT; i++) if (!_stricmp(n, VEC_NAMES[i])) return i;
    logf("osc: unknown vec=%s\n", n);
    return V_NONE;
}
static DWORD g_phosphor = 0x60FF40;     // [Osc] Colour= (R | G<<8 | B<<16; P1-ish green)
static int g_glow = 6;                  // [Osc] Glow= afterglow frames (0 = off)
static int g_glowPoints = 2500;         // [Osc] GlowPoints= most afterglow points per frame (older frames are dropped first)
static int g_halo = 1;                  // [Osc] Halo=1: a fainter twin line 1 px below the beam (thicker, softer look)
static int g_vecScale = 100;            // [Osc] WormSize= % of the worm figure
static int g_outline = 1;               // [Osc] Outline= land outline width in px
static int g_style = 0;                 // display style, cycled with W:A's detail key (see oscStyle)
static int g_styles = 4;
static DWORD g_shade[8];                // palette slots: 0 brightest … 7 faintest
static DWORD g_landEdge = 0, g_landFill = 0, g_soilSlot = 0;
static bool g_oscPal = false;
struct GlowFrame { std::vector<int32_t> pts; std::vector<int> counts; };
static GlowFrame g_glowCur;
static std::vector<GlowFrame> g_glowHist;   // [0] = last frame
static int g_glowLimit = 99;            // frames actually drawn (shrinks when the point budget is hit)
static DWORD shadeSlot(int level) {
    if (level < 0) level = 0; if (level > 7) level = 7;
    if (!g_oscPal) {                    // before the land palette is ours: nearest existing colours
        static DWORD fb[8]; static bool init = false;
        if (!init && g_display) { init = true;
            for (int i = 0; i < 8; i++) { int k = 100 - i * 12;
                fb[i] = nearestSlot(((g_phosphor & 0xFF) * k / 100) | (((g_phosphor >> 8 & 0xFF) * k / 100) << 8) | (((g_phosphor >> 16) * k / 100) << 16)); } }
        return fb[level];
    }
    return g_shade[level];
}
static void polyRaw(const int32_t *p, int n, DWORD slot) {
    if (!g_drawPolyline || !g_queue || n < 2) return;
    for (int i = 0; i + 1 < n; i += 127) drawPolyline(g_queue, (DWORD)std::min(128, n - i), p + 3 * i, slot);
}
// W:A's render queue (3.8.1): ≤ 0x800 commands and 64 KB of data per frame (a polyline costs 0x1C + 12 bytes per point);
// overflowing it silently drops later commands – the labels went first. So: halo only for the big beams, afterglow
// only for what moves (a line that was in both of the last two frames is static and not drawn again).
static bool g_haloNext = false;
static void emit(const int32_t *p, int n) {
    if (n < 2) return;
    polyRaw(p, n, shadeSlot(0));
    bool halo = g_haloNext; g_haloNext = false;
    if (g_halo && halo) {
        static int32_t q[3 * 512]; int m = std::min(n, 512);
        for (int i = 0; i < m; i++) { q[3 * i] = p[3 * i]; q[3 * i + 1] = p[3 * i + 1] + 0x10000; q[3 * i + 2] = 0; }
        polyRaw(q, m, shadeSlot(3));
    }
    if (g_glow > 0) { g_glowCur.pts.insert(g_glowCur.pts.end(), p, p + 3 * n); g_glowCur.counts.push_back(n); }
}
// Once per frame (the sky rect): the last frames' beams again, fading; over budget → fewer frames (cheaper first).
static void glowTick() {
    if (g_glow <= 0) { g_glowCur = GlowFrame(); return; }
    g_glowHist.insert(g_glowHist.begin(), std::move(g_glowCur));
    g_glowCur = GlowFrame();
    if ((int)g_glowHist.size() > g_glow) g_glowHist.resize(g_glow);
    auto hashOf = [](const int32_t *p, int n) { DWORD h = 2166136261u; for (int i = 0; i < 2 * n; i++) h = (h ^ (DWORD)p[i / 2 * 3 + i % 2]) * 16777619u; return h; };
    std::vector<DWORD> h0, h1;                       // static = in both of the last two frames
    for (int k = 0; k < 2 && k < (int)g_glowHist.size(); k++) {
        const int32_t *p = g_glowHist[k].pts.data();
        for (int n : g_glowHist[k].counts) { (k ? h1 : h0).push_back(hashOf(p, n)); p += 3 * n; }
    }
    std::sort(h0.begin(), h0.end()); std::sort(h1.begin(), h1.end());
    auto isStatic = [&](DWORD h) { return std::binary_search(h0.begin(), h0.end(), h) && std::binary_search(h1.begin(), h1.end(), h); };
    int used = 0, drawn = 0;
    for (size_t i = 0; i < g_glowHist.size(); i++) {
        const GlowFrame &f = g_glowHist[i];
        int pts = 0; { const int32_t *q = f.pts.data(); for (int n : f.counts) { if (!isStatic(hashOf(q, n))) pts += n; q += 3 * n; } }
        if (used + pts > g_glowPoints) break;
        used += pts; drawn++;
        int level = 1 + (int)i * 6 / std::max(1, g_glow - 1);
        const int32_t *p = f.pts.data();
        for (int n : f.counts) { if (!isStatic(hashOf(p, n))) polyRaw(p, n, shadeSlot(level)); p += 3 * n; }
    }
    if (drawn < (int)g_glowHist.size() && drawn != g_glowLimit) {
        g_glowLimit = drawn;
        static int nl = 0; if (nl++ < 20) logf("osc: afterglow over budget (%d points) – %d of %d frames drawn\n", used, drawn, (int)g_glowHist.size());
    }
}
// Shapes are built in px around an origin and emitted in 16.16 world coordinates.
struct Shape {
    int32_t p[3 * 64]; int n = 0;
    void add(double x, double y) { if (n < 64) { p[3 * n] = (int32_t)lround(x * 65536); p[3 * n + 1] = (int32_t)lround(y * 65536); p[3 * n + 2] = 0; n++; } }
    void out() { emit(p, n); n = 0; }
};
static void circle(double cx, double cy, double r, int segs) {
    Shape s;
    for (int i = 0; i <= segs; i++) { double a = 2 * M_PI * i / segs; s.add(cx + r * cos(a), cy + r * sin(a)); }
    s.out();
}
static void line(double x0, double y0, double x1, double y1) { Shape s; s.add(x0, y0); s.add(x1, y1); s.out(); }
// The worm, facing right, feet at (0,0), y up = negative: a tail on the ground behind, the body rising at the front,
// round head on top (aik's request: simple outline vector style, facing readable). Team = the eye's mark.
static const double WORM[][2] = {{-9, 0}, {2, 0}, {4, -1}, {5, -3}, {5, -7}, {6, -9}, {6.5, -12}, {5.5, -14.5}, {3, -16},
                                 {0, -16}, {-2, -14.5}, {-2.8, -12}, {-2.5, -9}, {-3, -6}, {-5, -3.5}, {-8, -2}, {-9, -1}, {-9, 0}};
static void oscWormFigure(int fx, int fy, bool right, const char *name, DWORD progress, int team, BYTE *w, const char *hat) {
    const double k = g_vecScale / 100.0, dir = right ? 1 : -1;
    double ph = (progress & 0xFFFF) / 65536.0;
    double rot = 0, squash = 1, bob = 0, wig = 0;
    auto is = [&](const char *p) { return name && !_strnicmp(name, p, strlen(p)); };
    if (is("wroll") || is("wbackflp") || is("wfly")) rot = 2 * M_PI * ph * dir;
    else if (is("wdie")) squash = 1 - 0.8 * ph;
    else if (is("wwinner") || is("wskipgo")) bob = -3 * fabs(sin(2 * M_PI * ph));
    else if (is("wwalk")) wig = sin(2 * M_PI * ph);
    else bob = -0.6 * (1 - cos(2 * M_PI * ph)) / 2;           // breathing
    const double cx = -1, cy = -7;                              // rotation centre
    auto tf = [&](double x, double y, double &ox, double &oy) {
        if (y < -8) y += bob;                                   // the head moves
        if (x < -4) y += wig * (x + 4) / 4;                     // the tail wiggles
        y *= squash;
        double rx = x - cx, ry = y - cy, c = cos(rot), s = sin(rot);
        double X = cx + rx * c - ry * s, Y = cy + rx * s + ry * c;
        ox = fx + X * k * dir; oy = fy + Y * k;
    };
    Shape s; double X, Y;
    for (auto &pt : WORM) { tf(pt[0], pt[1], X, Y); s.add(X, Y); }
    g_haloNext = true; s.out();
    double ex, ey; tf(3, -12, ex, ey);                           // the eye (a ring), the pupil looks ahead: team mark
    circle(ex, ey, 2.2 * k, 8);
    { double mx, my, nx, ny; tf(4.6, -8.2, mx, my); tf(5.8, -8.6, nx, ny); line(mx, my, nx, ny); }   // mouth
    tf(3.8, -12, ex, ey);
    switch (team < 0 ? -1 : team % 6) {
        case 0: line(ex - 0.5, ey, ex + 0.5, ey); break;
        case 1: { Shape d; d.add(ex, ey - 1.5); d.add(ex + 1.5, ey); d.add(ex, ey + 1.5); d.add(ex - 1.5, ey); d.add(ex, ey - 1.5); d.out(); } break;
        case 2: line(ex - 1.2, ey - 1.2, ex + 1.2, ey + 1.2); line(ex - 1.2, ey + 1.2, ex + 1.2, ey - 1.2); break;
        case 3: line(ex, ey - 1.5, ex, ey + 1.5); break;
        case 4: line(ex - 1.5, ey, ex - 0.7, ey); line(ex + 0.7, ey, ex + 1.5, ey); break;
        case 5: { Shape d; d.add(ex, ey - 1.5); d.add(ex + 1.5, ey + 1.2); d.add(ex - 1.5, ey + 1.2); d.add(ex, ey - 1.5); d.out(); } break;
        default: line(ex - 0.5, ey, ex + 0.5, ey);
    }
    if (hat) {                                                   // wkHatFun: "100% compatible" – a two-stroke top hat
        Shape b; double a1, b1, a2, b2; tf(-4, -15.5, a1, b1); tf(7, -15.5, a2, b2); b.add(a1, b1); b.add(a2, b2); b.out();
        Shape c; for (auto &pt : {std::pair<double,double>{-1.5, -15.5}, {-1.5, -21}, {4.5, -21}, {4.5, -15.5}}) { tf(pt.first, pt.second, X, Y); c.add(X, Y); } c.out();
    }
    if (w) {                                                     // aiming: a dashed beam from the head, longer with power
        DWORD st = *(DWORD *)(w + 0x44);
        if (st == 0x67 || st == 0x68) {
            int a = *(int *)(w + 0x24C);
            double th = (a - 0x8000) / 32768.0 * M_PI / 2, ux = cos(th) * dir, uy = -sin(th);
            double hx, hy; tf(3, -12, hx, hy);
            double len = 18;
            if (st == 0x68) { int p = *(int *)(w + 0x248); if (p < 0) p = 0; if (p > 0x10000) p = 0x10000; len = 18 + 36.0 * p / 0x10000; }
            for (double r = 8; r < len; r += 5) line(hx + ux * r, hy + uy * r, hx + ux * std::min(r + 2.5, len), hy + uy * std::min(r + 2.5, len));
        }
    }
}
static void oscShape(int v, int x, int y, int size, DWORD progress) {
    double k = size / 100.0, ph = (progress & 0xFFFF) / 65536.0;
    switch (v) {
        case V_BALL: circle(x, y, 2.5 * k, 8); break;
        case V_MINE: circle(x, y, 3, 8); line(x - 5, y, x - 3, y); line(x + 3, y, x + 5, y); line(x, y - 5, x, y - 3); break;
        case V_DRUM: { Shape s; s.add(x - 4, y - 6); s.add(x + 4, y - 6); s.add(x + 4, y + 6); s.add(x - 4, y + 6); s.add(x - 4, y - 6); s.out();
                       line(x - 4, y - 2, x + 4, y - 2); line(x - 4, y + 2, x + 4, y + 2); } break;
        case V_CRATE: { Shape s; s.add(x - 6, y - 6); s.add(x + 6, y - 6); s.add(x + 6, y + 6); s.add(x - 6, y + 6); s.add(x - 6, y - 6); s.out();
                        line(x - 6, y - 6, x + 6, y + 6); line(x - 6, y + 6, x + 6, y - 6); } break;
        case V_RING: g_haloNext = true; circle(x, y, 20 * k * (0.35 + 0.65 * ph), 20); break;
        case V_GAS: { double r = 20 * k * (0.5 + 0.5 * ph); Shape s;          // dashed: every other segment
                      for (int i = 0; i < 16; i += 2) { double a0 = 2 * M_PI * i / 16, a1 = 2 * M_PI * (i + 1) / 16;
                          line(x + r * cos(a0), y + r * sin(a0), x + r * cos(a1), y + r * sin(a1)); } } break;
        case V_FLAME: { double h = 4 + 3 * fabs(sin(2 * M_PI * ph * 2)); Shape s; s.add(x - 2.5, y + 2); s.add(x, y + 2 - h); s.add(x + 2.5, y + 2); s.out(); } break;
        case V_ARROW: { Shape s; for (auto &pt : {std::pair<int,int>{0, 0}, {0, 13}, {3, 10}, {6, 15}, {8, 14}, {5, 9}, {9, 9}, {0, 0}}) s.add(x + pt.first, y + pt.second); s.out(); } break;
        case V_GRAVE: { line(x, y - 9, x, y + 7); line(x - 4, y - 4, x + 4, y - 4); line(x - 6, y + 7, x + 6, y + 7); } break;
    }
}
// Land: palette #3 is the map's colours only. All of its slots become black, except: one for the outline (bright
// green), one for the inside (black, or a faint "afterglow" green in style 2 – aik's idea), one for the soil texture
// (crater insides = empty), eight for our green shades. Every land pixel is then rewritten to "edge" or "inside" (a
// colour change only – nothing becomes empty or solid, collision has its own mask).
static void oscPalette(bool force = false) {
    if (!g_display) return;
    BYTE *pal = *(BYTE **)(g_display + 0x311C + 4 * 3);
    if (!pal || readable(pal, 0x710) < 0x710) return;
    int used = *(short *)(pal + 0x606);
    static int done = -1, doneStyle = -1; static DWORD gen = 0;
    if (gen != g_matchGen) { gen = g_matchGen; done = -1; }
    if (used < 12 || used > 256 || (used == done && g_style == doneStyle && !force)) return;
    done = used; doneStyle = g_style;
    auto set = [&](BYTE slot, DWORD rgb) { DWORD *c = (DWORD *)(pal + 4 + 4 * slot); *c = (*c & 0xFF000000) | rgb; pal[0x404 + slot] = 1; };
    auto shade = [&](int pct) { return ((g_phosphor & 0xFF) * pct / 100) | (((g_phosphor >> 8 & 0xFF) * pct / 100) << 8) | (((g_phosphor >> 16) * pct / 100) << 16); };
    BYTE *u = pal + 0x608;
    g_landFill = u[0]; g_landEdge = u[1]; g_soilSlot = u[2];
    static const int pct[8] = {100, 70, 50, 36, 26, 18, 12, 8};
    for (int i = 0; i < used; i++) set(u[i], 0);
    set(u[1], shade(g_style == 3 ? 55 : 100));
    if (g_style == 2) set(u[0], shade(14));
    for (int i = 0; i < 8; i++) { g_shade[i] = u[3 + i]; set(u[3 + i], shade(pct[i])); }
    *(WORD *)(pal + 0x708) = 1;
    if (!g_oscPal) logf("osc: palette #3 taken: fill %lu edge %lu soil %lu, shades %lu..%lu (%d land colours)\n", g_landFill, g_landEdge, g_soilSlot, g_shade[0], g_shade[7], used);
    g_oscPal = true;
}
static void oscLand() {
    if (!g_oscPal || !g_ddgame) return;
    static DWORD last = 0; DWORD now = GetTickCount();
    if (now - last < 100) return;
    last = now;
    BYTE *land = *(BYTE **)(g_ddgame + 0x20);
    if (!land || readable(land + 0x910, 4) < 4) return;
    BYTE *img = *(BYTE **)(land + 0x910);
    if (!img || readable(img, 0x20) < 0x20) return;
    BYTE *d = *(BYTE **)(img + 8);
    int pitch = *(int *)(img + 0x10), w = *(int *)(img + 0x14), h = *(int *)(img + 0x18);
    if (!d || w <= 0 || h <= 0 || pitch < w) return;
    const BYTE E = (BYTE)g_landEdge, F = (BYTE)g_landFill, S = (BYTE)g_soilSlot;
    {   static BYTE *firstFor = nullptr;      // once per map: land that already used the soil slot's colour is land, not crater
        if (firstFor != d) { firstFor = d; int n = 0;
            for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) if (d[y * pitch + x] == S) { d[y * pitch + x] = F; n++; }
            logf("osc: %d land pixels moved off the soil slot\n", n); } }
    const int r = std::max(1, std::min(4, g_outline));
    auto empty = [&](int x, int y) { if (x < 0 || x >= w || y < 0 || y >= h) return false; BYTE v = d[y * pitch + x]; return !v || v == S; };
    int cx1 = w, cy1 = h, cx2 = -1, cy2 = -1;
    for (int y = 0; y < h; y++) {
        BYTE *row = d + y * pitch;
        for (int x = 0; x < w; x++) {
            BYTE v = row[x];
            if (!v || v == S) continue;
            bool edge = false;
            for (int k = 1; k <= r && !edge; k++) edge = empty(x - k, y) || empty(x + k, y) || empty(x, y - k) || empty(x, y + k);
            BYTE want = edge ? E : F;
            if (v != want) { row[x] = want; if (x < cx1) cx1 = x; if (x > cx2) cx2 = x; if (y < cy1) cy1 = y; if (y > cy2) cy2 = y; }
        }
    }
    if (cx2 >= 0 && g_redrawLand) {
        callRedrawLand(land, cx1, cy1, cx2 + 1, cy2 + 1);
        static int n = 0; if (n++ < 20) logf("osc: land outline %d,%d..%d,%d\n", cx1, cy1, cx2, cy2);
    }
}
// Water: no box – a beam at the surface. Style 0 flat, 1/2 a running sine, 3 flat + fainter depth lines.
static void oscWater(int x1, int x2, int y) {
    {   static int n = 0; if (n++ < 3) logf("osc: water beam y %d, x %d..%d, style %d\n", y, x1, x2, g_style); }
    x1 = std::max(x1, -2048); x2 = std::min(x2, 8192);
    static int32_t p[3 * 4096]; int n = 0;
    const bool sine = g_style == 1 || g_style == 2;
    const int step = sine ? 8 : std::max(8, x2 - x1);       // flat: two points (the render queue is small – overflowing
    for (int x = x1 - (x1 % 8); x <= x2 + step - 1 && n < 4096; x += step) {   // it drops later commands, e.g. the labels)
        double yy = y + (sine ? 2.5 * sin((x + g_frameNo * 2.0) / 9.0) : 0);
        p[3 * n] = x << 16; p[3 * n + 1] = (int32_t)lround(yy * 65536); p[3 * n + 2] = 0; n++;
    }
    polyRaw(p, n, shadeSlot(0));
    if (g_halo) { for (int i = 0; i < n; i++) p[3 * i + 1] += 0x10000; polyRaw(p, n, shadeSlot(3)); }
    if (g_style == 3) for (int k = 1; k <= 3; k++) {
        for (int i = 0; i < n; i++) p[3 * i + 1] = (y + 10 * k) << 16;
        polyRaw(p, n, shadeSlot(2 + 2 * k));
    }
}
static const char *STYLE_NAMES[] = {"outline + flat water", "outline + sine water", "afterglow fill + sine water", "dim outline + depth lines"};
static std::vector<BYTE> g_ega;          // 256 × 14 (IBM EGA 8×14)
static int g_aimText = 1, g_textScale = 1;
static DWORD g_textSlot = 0;
static void drawEga(const char *txt, int x0, int y0, DWORD layer, DWORD slot);
static DWORD g_hatSlot = 0;             // sheet index 8 ('H') is painted in this slot (the current pixel hat's colour)
// Draws frame `progress` of entry e with its anchor at world pixel (ax, ay); mirrored if `mirror`.
static DWORD teamSlot(int colour);
static void drawGlyph(char c, int ax, int ay, DWORD layer, DWORD slot) {   // one character, snapped to the 8×14 text grid
    char t[2] = {c, 0};
    int gx = (ax >= 0 ? ax / 8 : (ax - 7) / 8) * 8, gy = ((ay - 7) >= 0 ? (ay - 7) / 14 : (ay - 20) / 14) * 14;
    drawEga(t, gx - 4 + 4, gy, layer, slot);
}
static int g_miniHat = 1;               // [Gorilla] MiniHat= 1..3 blocks (worms1 mini hat)
static int g_lastCellX = -1, g_lastCellY, g_lastCellW, g_lastCellH, g_lastOX, g_lastOY, g_lastScale = 1; static bool g_lastMirror;
struct CellPos { int x = -1, y, w, h, ox, oy, s; bool mirror; };
// A worm animation without own graphics (map option tint=body, e.g. the jetpack) used to colour the whole worm red.
// aik (2026-12-11): mark it differently – now the worm stays as it is and a tiny flickering flame burns under its feet.
static void wormFlame(const CellPos &c) {
    if (!g_queue || !origDrawRect) return;
    static DWORD col[3]; static int gen = -1;
    if (gen != g_sheetGen || !col[0]) { gen = g_sheetGen; col[0] = nearestSlot(0x00E0FF); col[1] = nearestSlot(0x0080FF); col[2] = nearestSlot(0x0020D0); }
    const int s = c.s, cx = c.ox + c.w * s / 2, y0 = c.oy + c.h * s;    // under the cell's middle (feet)
    const int f = (g_frameNo / 3) & 1;                                     // flicker
    static const signed char shape[2][5][3] = {                            // dx, dy, colour (0 yellow, 1 orange, 2 red)
        {{0, 0, 0}, {-1, 0, 1}, {1, 0, 1}, {0, 1, 1}, {-1, 1, 2}},
        {{0, 0, 0}, {-1, 0, 1}, {1, 0, 1}, {0, 1, 2}, {1, 1, 2}}};
    for (auto &p : shape[f])
        origDrawRect(g_queue, 0, g_objLayer, (cx + (p[0] - 0) * s - s / 2) << 16, (y0 + p[1] * s) << 16,
                     (cx + (p[0] + 1) * s - s / 2) << 16, (y0 + (p[1] + 1) * s) << 16, col[(int)p[2]]);
}
static CellPos g_wormCell;               // the worm body's cell of this render (the extras drawn after it must not move the hat)
static void drawEntry(const W1Entry &e, DWORD progress, int ax, int ay, DWORD layer, bool mirror, int band = 0) {
    if (e.glyph) { if (!g_ega.empty() && g_queue && origDrawRect) drawGlyph(e.glyph, ax - 4, ay, layer, teamSlot(6)); return; }
    if (e.vec) {                                      // wkBallisticHistory
        if (e.vec == V_WORM) oscWormFigure(ax, ay + 8, !mirror, nullptr, progress, -1, nullptr, nullptr);
        else oscShape(e.vec, ax, ay, e.size, progress);
        return;
    }
    if (g_w1Pix.empty() || !g_queue || !origDrawRect || !ensureW1Slots()) return;
    int fi = e.frames > 1 ? (int)((((progress & 0xFFFF) * (DWORD)e.frames) >> 16) + e.rot) % e.frames : 0;
    if (e.spin > 0 && e.frames > 1) fi = (((ax + ay) / e.spin) % e.frames + e.frames) % e.frames;   // position, not time: same in replays
    int rx = e.x + fi * e.sx + band * e.bx, ry = e.y + fi * e.sy + band * e.by;
    if (rx < 0 || ry < 0 || rx + e.w > g_w1W || ry + e.h > g_w1H) return;
    int s = g_w1Scale * e.size / 100;
    if (s < 1) s = 1;
    int ox, oy;
    if (e.feet) {                        // worm: standing feet on the hitbox bottom, as in the first POC
        ox = ax - (mirror ? 15 - g_w1AnchorX : g_w1AnchorX) * s;
        oy = ay + 8 - (g_w1AnchorY + 1) * s;
        ox += (mirror ? -e.offx : e.offx) * s; oy += e.offy * s;    // cells where Worms 1 put the worm elsewhere
        if (e.align) oy += (g_w1AnchorY - (pinkBottom(rx, ry, e.w, e.h) - ry)) * s;
    } else { ox = ax - e.w * s / 2 + (mirror ? -e.offx : e.offx) * s; oy = ay - e.h * s / 2 + e.offy * s; }
    if (g_w1Snap) { ox -= ((ox % s) + s) % s; oy -= ((oy % s) + s) % s; }
    g_lastCellX = rx; g_lastCellY = ry; g_lastCellW = e.w; g_lastCellH = e.h; g_lastOX = ox; g_lastOY = oy; g_lastMirror = mirror; g_lastScale = s;
    for (int y = 0; y < e.h; y++) {
        const BYTE *line = g_w1Pix.data() + (size_t)(ry + y) * g_w1W + rx;
        for (int x = 0; x < e.w;) {
            int sx = mirror ? e.w - 1 - x : x;
            BYTE c = line[sx];
            if (c == g_w1Bg) { x++; continue; }
            int x2 = x + 1;
            while (x2 < e.w && line[mirror ? e.w - 1 - x2 : x2] == c) x2++;
            origDrawRect(g_queue, 0, layer, (ox + x * s) << 16, (oy + y * s) << 16, (ox + x2 * s) << 16, (oy + (y + 1) * s) << 16,
                         c == 8 && g_hatSlot ? g_hatSlot : g_w1SlotTint[e.tint == 1 ? 0 : e.tint][c]);   // tint=body: flame instead (wormFlame)
            x = x2;
        }
    }
}
// Every DrawSpriteLocal outside a worm's render (stub): sprites in the [object] table are drawn by us.
static const W1Entry *g_objForId[1024]; static bool g_objKnown[1024];
static bool isPlainMove(const char *name);
static bool g_wormId[1024];             // sprite ids seen as a worm's body sprite
static int g_hideUnmapped = 1;          // [Gorilla] HideUnmapped=1: object sprites without table entry are hidden
static int g_passExtras = 1;            // [Worms] PassExtras=1: a worm's other sprites without table entry are drawn by W:A
int __cdecl replaceSprite(int y, DWORD layer, int x, DWORD sprite, DWORD frame) {
    DWORD id = sprite & 0xFFFF;
    if (id == 0x26C && g_w1WaveRows) { static int n = 0; if (n < 80) { n++; logf("wave local: layer 0x%lX x %d y %d sprite 0x%lX frame 0x%lX\n", layer, x >> 16, y >> 16, sprite, frame); } }
    if (id >= 1024) { static DWORD seenH[16]; static int nh = 0; bool f = false; for (int i = 0; i < nh; i++) if (seenH[i] == id) f = true;
                      if (!f && nh < 16) { seenH[nh++] = id; logf("worms1: high sprite id %lu (0x%lX, arg 0x%lX) layer 0x%lX\n", id, id, sprite, layer); } }
    if (id >= 1024 || !g_queue) return 0;
    {   static int gen = -1;   // graphics switched: the cached entries point into the other map's list (drums became bananas – aik)
        if (gen != g_sheetGen) { memset(g_objKnown, 0, sizeof g_objKnown); gen = g_sheetGen; } }
    if (!g_objKnown[id]) {
        if (!g_spriteName[id]) { static bool seenU[1024]; if (!seenU[id]) { seenU[id] = true; logf("worms1: unnamed object sprite id %lu (0x%lX)\n", id, id); } return 0; }
        g_objKnown[id] = true;
        g_objForId[id] = findEntry(g_w1Obj, baseName(g_spriteName[id]));
        if (g_objForId[id]) logf("worms1: %s -> object entry %s\n", baseName(g_spriteName[id]), g_objForId[id]->name.c_str());
        else logf("worms1: unmapped object sprite %s\n", baseName(g_spriteName[id]));   // work list for the mapping
    }
    const W1Entry *e = g_objForId[id];
    if (!e) {
        // A worm sprite outside a worm's own render (seen: wbrth1.spr, the active worm at times) – hidden it would make
        // the chimp vanish/flicker → draw it as the chimp too, from the [worm] table (feet on W:A's spot).
        const char *n = baseName(g_spriteName[id]);
        const W1Entry *we = g_wormId[id] || isPlainMove(n) ? findEntry(g_w1Worm, n) : nullptr;
        if (we) {
            // seen: W:A's placement preview (teleport, start placement) at the cursor → the chimp with both arms up,
            // and the mouse arrow steps aside (one chimp, where it will land)
            if (const W1Entry *g = findEntry(g_w1Worm, "?ghost")) we = g;
            g_ghostFrame = g_frameNo;
            {   static bool seenW[1024]; if (!seenW[id]) { seenW[id] = true; logf("gorilla: worm sprite %s outside a worm render -> chimp\n", n); } }
            drawEntry(*we, frame, x >> 16, y >> 16, layer, we->flip && !(sprite & 0x40000));
            return 1;
        }
        return g_hideUnmapped;
    }      // GORILLA.BAS look: what has no entry is not drawn at all
    if (e->shot) { void gunnerShot(int, int); gunnerShot(x >> 16, y >> 16); }
    if (g_look == LOOK_GORILLA && e->x == 112 && e->y == 0 && g_frameNo - g_ghostFrame <= 1) return 1;   // arrow while a preview chimp is shown
    drawEntry(*e, frame, x >> 16, y >> 16, layer, e->flip && (e->flipInv ? (sprite & 0x40000) != 0 : !(sprite & 0x40000)));
    return 1;
}
// ---------------------------------------------------------------- Worms 1 name/health labels ([Worms] Labels=1)
// W:A draws team name, worm name, health and jetpack fuel in DrawWormLabels (3.8.1 0x50FDC0; worm in ESI, plain ret;
// found by rUNaW4y's wkRGBA, used by wkHatFun). Worms 1 (aik's screenshots): name and health in the small font, team
// colour, no box, no team name; health right on top of the head, the name right above it (rows of 6 px, touching).
// The hook draws that and skips W:A's labels; the conditions are the game's own (decompiled 2026-12-10):
//   labels at all: worm+0x390 ≠ 0 (pop-in scale) · name: [game+0x7640] < 2, team not hidden ([game+0x4618+team*0x51C],
//   [[game+0x24]+team*3000−0x766]), blank if [[game+0x24]+0xD99D] > 0 · health: [game+0x7640] < 3, [game+0x45D8] = 0
//   colour worm+0x10C (0 red, 1 blue, 2 green, 3 yellow, 4 magenta, 5 cyan; 6 = flashing, active worm) · layer from +0x158.
static int g_labelsW1 = 1;
static int g_chimpLabelGap = 3;          // [Worms] ChimpLabelGap= Worms 1 px between a chimp's head and its labels
static int g_standH = -1;               // standing Worms 1 worm: rows from its top to its feet
static void drawText(const char *txt, int cx, int top, int team, DWORD layer) {
    static const int band[8] = {3, 2, 0, 1, 0, 0, 0, 0};          // W:A colour → Worms 1 band (white for the rest)
    static const DWORD recol[8] = {0, 0, 0x00D000, 0, 0xFF40FF, 0x00FFFF, 0, 0}; // green / magenta / cyan: white recoloured
    const int s = g_w1Scale, b = band[team & 7];
    DWORD map[256];
    for (int i = 0; i < 256; i++) map[i] = g_w1Slot[i];
    if (recol[team & 7]) {
        DWORD c = recol[team & 7];
        auto shade = [&](int k) { return nearestSlot(((c & 0xFF) * k / 100) | (((c >> 8 & 0xFF) * k / 100) << 8) | (((c >> 16) * k / 100) << 16)); };
        map[1] = shade(100); map[4] = shade(67); map[5] = shade(40);
    }
    int n = (int)strlen(txt);
    if (n > 20) n = 20;
    int ox = cx - (n * FONT_CW - 1) * s / 2, oy = top;
    if (g_w1Snap) { ox -= ((ox % s) + s) % s; oy -= ((oy % s) + s) % s; }
    for (int i = 0; i < n; i++) {
        int ch = (BYTE)txt[i];
        if (ch >= 'a' && ch <= 'z') ch -= 32;
        if (ch < 32 || ch > 'Z') ch = 32;
        if (ch == 32) continue;
        const int gx = (ch - 32) * FONT_CW;
        for (int y = 0; y < FONT_ROWS; y++) {
            const BYTE *line = g_font.data() + (size_t)(b * FONT_ROWS + y) * FONT_W + gx;
            for (int x = 0; x < FONT_CW;) {
                BYTE c = line[x];
                if (c == 128) { x++; continue; }
                int x2 = x + 1;
                while (x2 < FONT_CW && line[x2] == c) x2++;
                int px = ox + (i * FONT_CW + x) * s, py = oy + y * s;
                origDrawRect(g_queue, 0, layer, px << 16, py << 16, (px + (x2 - x) * s) << 16, (py + s) << 16, map[c]);
                x = x2;
            }
        }
    }
}
static DWORD teamSlot(int colour) {      // osc: one colour – the beam's
    if (g_osc) {                          // text boxes / HUD bitmaps show only palettes #1/#2 → the nearest real green
        static DWORD g = 0; if (!g && g_display) { g = nearestSlot(g_phosphor); logf("osc: text/HUD green slot %lu\n", g); }
        return g;
    }      // W:A team colour 0 red 1 blue 2 green 3 yellow 4 magenta 5 cyan (6 = white)
    static const DWORD team[7] = {0x5555FF, 0xFFFF55, 0x55FF55, 0x55FFFF, 0xFF55FF, 0xFFFF55, 0xFFFFFF};   // R|G<<8|B<<16, EGA bright
    static DWORD slot[7]; static bool init = false;                                                      // (blue → light cyan)
    if (!init) { init = true; for (int i = 0; i < 7; i++) slot[i] = nearestSlot(team[i]); }
    return slot[colour >= 0 && colour < 7 ? colour : 6];
}
static void drawEgaC(const char *txt, int cx, int top, int colour, DWORD layer) {   // centred, team colour
    int n = (int)strlen(txt);
    drawEga(txt, cx - n * 8 * g_textScale / 2, top, layer, teamSlot(colour));
}
extern "C" int __cdecl w1Labels(BYTE *w) {
    if (!g_labelsW1 || (g_font.empty() && g_ega.empty()) || !g_queue || !origDrawRect || !ensureW1Slots() || readable(w, 0x3A0) < 0x3A0) return 0;
    BYTE *game = *(BYTE **)(w + 0x2C);
    if (!game || readable(game, 0x8160) < 0x8160) return 0;
    BYTE *gg = *(BYTE **)(game + 0x24);
    if (!gg || readable(gg, 0xF384) < 0xF384) return 0;
    if (*(int *)(w + 0x390) == 0) return 1;                      // labels popped away: nothing (also not W:A's)
    {   static int gen = -1; if (gen != g_sheetGen) { gen = g_sheetGen; g_standH = -1; } }   // other graphics: measure again
    if (g_standH < 0) {                                          // top of the standing worm (cell 0,0) → its height
        g_standH = 10;
        for (int y = 0; y < 16; y++) {
            bool any = false;
            for (int x = 0; x < 16; x++) if (g_w1Pix[y * g_w1W + x] != g_w1Bg) any = true;
            if (any) { g_standH = g_w1AnchorY - y + 1; break; }
        }
        logf("worms1: labels in Worms 1 style (standing worm %d rows)\n", g_standH);
    }
    int team = *(int *)(w + 0xFC), mode = *(int *)(game + 0x7640);
    int colour = *(int *)(w + 0x10C);
    if (*(int *)(w + 0x104) && !*(int *)(w + 0x108) && (*(int *)(game + 0x77D4) / 0x19 & 1)) colour = 6;
    int slot;                                                    // layer: the same as the game's
    int ls = *(int *)(w + 0x158);
    if (ls < 0) { slot = *(int *)(game + 0x3608); if (slot < 0x101) slot = *(int *)(game + 0x3604); }
    else slot = *(int *)(game + 0x2600 + ls * 4);
    DWORD layer = slot * 4 + 0xD0100;
    const int s = g_w1Scale;
    int x = *(int *)(w + 0x84) >> 16, feet = (*(int *)(w + 0x88) >> 16) + 8;
    int top = feet - g_standH * s;                                // top of the head
    if (g_chimpOn) top -= g_chimpLabelGap * s;                   // chimp mode: room for the (2×) hat – aik: labels sat too close
    bool teamShown = team >= 0 && team < 8 && *(int *)(game + 0x4618 + team * 0x51C) == 0 && *(char *)(gg + team * 3000 - 0x766) == 0;
    const bool ega = g_font.empty();                             // GORILLA: IBM EGA font, 14 rows
    const int rows = ega ? 14 * g_textScale : FONT_ROWS * s;
    if (mode < 3 && *(int *)(game + 0x45D8) == 0) {
        top -= rows;
        if (ega) drawEgaC((const char *)(w + 0x312), x, top, colour, layer); else drawText((const char *)(w + 0x312), x, top, colour, layer);
    }
    if (mode < 2 && teamShown && *(signed char *)(gg + 0xD99D) <= 0) {
        top -= rows;
        char name[17]; memcpy(name, w + 0x2F0, 16); name[16] = 0;
        if (ega) drawEgaC(name, x, top, colour, layer); else drawText(name, x, top, colour, layer);
    }
    return 1;
}
extern "C" void *g_origWormLabels;
void *g_origWormLabels = nullptr;
extern "C" DWORD g_labelsDone;
DWORD g_labelsDone = 0;
asm(R"(
.intel_syntax noprefix
.globl _stubWormLabels
_stubWormLabels:                        # worm in ESI, no stack arguments, plain ret
    pushad
    push esi
    call _w1Labels
    add  esp, 4
    mov  [_g_labelsDone], eax
    popad
    cmp  dword ptr [_g_labelsDone], 0
    je   1f
    ret
1:  jmp  dword ptr [_g_origWormLabels]
.att_syntax
)");
extern "C" void stubWormLabels();
// W:A's own labels (now in the EGA font, see egaBox) sit where a W:A worm's head is; the chimp is taller → lift them:
// the worm's y (+0x88, 16.16) goes up by LabelLift px only while DrawWormLabels runs, then back – bit-exact (as wkHatFun).
extern "C" DWORD g_liftFixed;
DWORD g_liftFixed = 0;
asm(R"(
.intel_syntax noprefix
.globl _stubLiftLabels
_stubLiftLabels:                        # worm in ESI, no stack arguments, plain ret
    push esi
    mov  eax, [_g_liftFixed]
    sub  [esi+0x88], eax
    call dword ptr [_g_origWormLabels]
    pop  esi
    mov  ecx, [_g_liftFixed]
    add  [esi+0x88], ecx
    ret
.att_syntax
)");
extern "C" void stubLiftLabels();
extern "C" DWORD g_labelsOwn;
DWORD g_labelsOwn = 0;
extern "C" void stubLabels();
asm(R"(
.intel_syntax noprefix
.globl _stubLabels
_stubLabels:
    cmp  dword ptr [_g_labelsOwn], 0
    jne  _stubWormLabels
    jmp  _stubLiftLabels
.att_syntax
)");
static void installLabels() {
    static const BYTE pat[] = "\x81\xEC\x28\x01\x00\x00\x8B\x86\x0C\x01\x00\x00\x8B\x4E\x2C\x33\xD2\x89\x44\x24\x14\x8B\x41\x24\x89\x44\x24\x04\x39\x90\x80\xF3\x00\x00\x53\x0F\x95\xC2\x55\x57\x83\xC2\x01\x80\xB8\x9D\xD9\x00\x00\x01\x8B\x14\x95";
    BYTE *fn = find("DrawWormLabels", pat, "??????xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx");
    void *stub = (void *)&stubLabels;   // own labels or W:A's lifted – decided per call (g_labelsOwn, per look)
    if (fn && MH_CreateHook(fn, stub, &g_origWormLabels) == MH_OK && MH_EnableHook(fn) == MH_OK)
        logf("worms1: labels hooked (DrawWormLabels 0x%08lX)\n", (DWORD)fn);
}

// ---------------------------------------------------------------- other world text in Worms 1 font ([Worms] Texts=1)
// Every text box in the game world (damage numbers, fuse timers, jetpack fuel …) is built by SetTextboxText (3.8.1
// 0x4FB070, stdcall: box, text, colour, colour 1, colour 2, &w, &h, opacity → bitmap; ret 0x20) and drawn by
// DrawTextboxLocal (0x542200, fastcall: ECX scene, EDX y, stack layer, x, bitmap, w, h, flags; ret 0x18; also via the
// wrapper 0x547F00). Both from wkJellyWorm. We remember bitmap → text + colour and draw that text centred in the small
// Worms 1 font instead. Screen text (HUD, messages) goes elsewhere and stays. Bitmaps without known text pass through
// (logged once each – e.g. the weapon icon next to a worm on the rope).
static int g_textsW1 = 1;
static int g_hideIcons = 1;   // [Worms] WeaponIcon=0: hide the weapon icon shown next to a worm on the rope (Worms 1 has none)
struct TbText { char text[24]; int colour; };
static std::map<void *, TbText> g_tbText;
typedef void *(__stdcall *SetTB_t)(void *, const char *, int, int, int, int *, int *, int);
static SetTB_t origSetTB = nullptr;
// GORILLA: W:A's text box bitmap (BitmapImage, layout from wkJellyWorm: +0x8 data, +0xC bit depth, +0x10 row size,
// +0x14/+0x18 max size, +0x24/+0x28 current size) is repainted with the IBM EGA font – plain text, no box, one draw
// call per text as before. (Drawing glyphs as DrawRect runs overflowed the render queue: chimps vanished.)
static int g_egaBoxes = 1;               // [Gorilla] EgaTexts=1
static DWORD teamSlot(int colour);
static bool egaBox(void *bmp, const char *msg, int colour, int *w, int *h) {
    BYTE *b = (BYTE *)bmp;
    if (!g_egaBoxes || g_ega.empty() || readable(b, 0x2C) < 0x2C || *(int *)(b + 0xC) != 8) return false;
    BYTE *data = *(BYTE **)(b + 8); int row = *(int *)(b + 0x10), maxw = *(int *)(b + 0x14), maxh = *(int *)(b + 0x18);
    int n = (int)strlen(msg), W = n * 8, H = 14;
    if (!data || n == 0 || W > maxw || H > maxh || row < W || strchr(msg, '\n')) {
        static int nl = 0; if (nl++ < 20) logf("gorilla: text \"%.40s\" stays W:A's (%d x %d, box max %d x %d)\n", msg, W, H, maxw, maxh);
        return false;
    }
    if (readable(data, (size_t)row * H) < (size_t)row * H) return false;
    BYTE clear = data[0];                 // the W:A box's rounded corner = transparent
    BYTE ink = (BYTE)(colour >= 0 && colour < 6 ? teamSlot(colour) : teamSlot(6));
    for (int y = 0; y < H; y++) {
        BYTE *line = data + (size_t)y * row;
        memset(line, clear, W);
        for (int i = 0; i < n; i++) {
            BYTE g = g_ega[(BYTE)msg[i] * 14 + y];
            for (int x = 0; x < 8; x++) if (g & (0x80 >> x)) line[i * 8 + x] = ink;
        }
    }
    *(int *)(b + 0x24) = W; *(int *)(b + 0x28) = H;
    if (w) *w = W;
    if (h) *h = H;
    static int nl = 0; if (nl++ < 30) logf("gorilla: text \"%s\" colour %d -> EGA (clear %u ink %u)\n", msg, colour, clear, ink);
    return true;
}
static void *__stdcall hookSetTB(void *box, const char *msg, int colour, int c1, int c2, int *w, int *h, int opacity) {
    if (g_off) return origSetTB(box, msg, colour, c1, c2, w, h, opacity);
    // osc: everything is green – worm and team names get the team's mark in front, the same shape as the worm's pupil
    // (dot, diamond, x, bar, two dots, triangle; IBM font glyphs). W:A sizes the box for "W " + name, we paint the glyph.
    static const char MARK[6] = {7, 4, 'x', '|', '"', 30};
    char pre[300];
    bool mark = g_osc && msg && colour >= 0 && colour < 6 && strlen(msg) < 280 && strpbrk(msg, "0123456789") != msg && msg[0]
                && !strchr(msg, '\n') && strspn(msg, "0123456789 ") != strlen(msg);
    if (mark) snprintf(pre, sizeof pre, "W %s", msg);
    void *bmp = origSetTB(box, mark ? pre : msg, colour, c1, c2, w, h, opacity);
    if (mark) pre[0] = MARK[colour];
    if (bmp && msg && egaBox(bmp, mark ? pre : msg, colour, w, h)) return bmp;
    if (bmp && msg) {
        if (g_tbText.size() > 4096) g_tbText.clear();
        TbText &e = g_tbText[bmp];
        strncpy(e.text, msg, sizeof e.text - 1); e.text[sizeof e.text - 1] = 0; e.colour = colour;
        if (strlen(msg) >= sizeof e.text - 1) e.text[0] = 0;       // long text: not ours (keep W:A's box)
    }
    return bmp;
}
typedef int(__fastcall *DrawTB_t)(void *, int, DWORD, int, void *, int, int, int);
static DrawTB_t origDrawTB = nullptr;
static int __fastcall hookDrawTB(void *scene, int y, DWORD layer, int x, void *bmp, int w, int h, int flags) {
    if (g_off) return origDrawTB(scene, y, layer, x, bmp, w, h, flags);
    if (g_researchHud && g_frameNo > 60 && g_frameNo < 62) logf("hud textbox f%lu layer 0x%lX %d,%d %dx%d flags %X bmp %p\n", g_frameNo, layer, x >> 16, y >> 16, w, h, flags, bmp);
    if (g_hideIcons && w == h && w > 0 && w <= 32 && g_tbText.find(bmp) == g_tbText.end()) return 0;   // weapon icon (rope)
    if (g_textsW1 && !g_font.empty() && g_egaBoxes == 0 && g_queue && origDrawRect && ensureW1Slots()) {
        auto it = g_tbText.find(bmp);
        if (it != g_tbText.end() && it->second.text[0]) {
            static std::map<std::string, int> seen;
            if (seen.size() < 200 && seen[it->second.text]++ == 0) logf("worms1: text \"%s\" colour %d -> Worms 1 font\n", it->second.text, it->second.colour);
            drawText(it->second.text, x >> 16, (y >> 16) - FONT_ROWS * g_w1Scale / 2, it->second.colour, layer);
            return 0;
        }
        if (g_hideIcons && w == h && w > 0 && w <= 32) return 0;  // weapon icon next to a worm on the rope (30 × 30, grows in square)
        static std::map<void *, int> unknown;
        if (unknown.size() < 100 && unknown[bmp]++ == 0) logf("worms1: text box %p without known text (%d x %d, layer 0x%lX) -> W:A\n", bmp, w, h, layer);
    }
    return origDrawTB(scene, y, layer, x, bmp, w, h, flags);
}
static void installTexts() {
    static const BYTE setPat[] = "\x6A\xFF\x68\x00\x00\x00\x00\x64\xA1\x00\x00\x00\x00\x50\x8B\x44\x24\x18\x64\x89\x25\x00\x00\x00\x00\x83\xEC\x10\x53\x8B\x5C\x24\x24\x3B\x83\x00\x00\x00\x00\x55\x8B\x6C\x24\x3C\x56\x8B\x74\x24\x3C";
    static const BYTE drawPat[] = "\x8B\x81\x00\x00\x00\x00\x3D\x00\x00\x00\x00\x56\x8B\x74\x24\x0C\x7D\x7D\x53\x57\x8B\x39\x83\xC7\xCC\x33\xDB\x3B\xFB\x7C\x6E\x89\x39\x8D\x7C\x0F\x04\x89\xBC\x81\x00\x00\x00\x00\x8B\xB9\x00\x00\x00\x00\x8B\x84\xB9\x00\x00\x00\x00\x83\xC7\x01\x3B\xC3\x89\xB9\x00\x00\x00\x00\x74\x47\x8B\x4C\x24\x10";
    BYTE *s = find("SetTextboxText", setPat, "???????xx????xxxxxxxx????xxxxxxxxxx????xxxxxxxxxx");
    BYTE *d = find("DrawTextboxLocal", drawPat, "??????x????xxxxxxxxxxxxxxxxxxxxxxxxxxxxx????xx????xxx????xxxxxxx????xxxxxx");
    if (!s || !d) { logf("worms1: texts stay W:A's\n"); return; }
    if (MH_CreateHook(s, (void *)&hookSetTB, (void **)&origSetTB) == MH_OK && MH_EnableHook(s) == MH_OK &&
        MH_CreateHook(d, (void *)&hookDrawTB, (void **)&origDrawTB) == MH_OK && MH_EnableHook(d) == MH_OK)
        logf("worms1: world texts hooked (SetTextboxText 0x%08lX, DrawTextboxLocal 0x%08lX)\n", (DWORD)s, (DWORD)d);
}

// ---------------------------------------------------------------- Worms 1 ninja rope ([Worms] Rope=worms1)
// aik's DOSBox screenshots: Worms 1's rope (and bungee) is a 1-px line whose pixels alternate red (index 10) and orange
// (index 9). W:A draws its rope with DrawPolyline (see above); the hook draws that line ourselves as blocks of the worm
// scale, alternating the two colours along the line, and skips W:A's line. (DrawPolyline seems to be used for the rope
// only in a game – logged with its colour, to see if anything else comes through.)
extern "C" void *g_origPolyline;
void *g_origPolyline = nullptr;
extern "C" DWORD g_ropeOn, g_ropeDone;
DWORD g_ropeOn = 0, g_ropeDone = 0;
static int g_ropeW1 = 1;
static int g_ropeBlock = 6;             // [Gorilla] RopeBlock= block size of the rope in px (0 = Scale)
extern "C" int __cdecl ropeLine(void *scene, DWORD count, const int32_t *pts, DWORD colour);
asm(R"(
.intel_syntax noprefix
.globl _stubPolyline
_stubPolyline:                          # EAX scene, EDI count, stack points, colour; ret 8
    cmp  dword ptr [_g_ropeOn], 0
    je   1f
    push eax
    push ecx
    push edx
    push dword ptr [esp+20]            # colour (ret, points, colour + 3 pushes)
    push dword ptr [esp+20]            # points
    push edi                           # count
    push eax                           # scene
    call _ropeLine
    add  esp, 16
    mov  [_g_ropeDone], eax
    pop  edx
    pop  ecx
    pop  eax
    cmp  dword ptr [_g_ropeDone], 0
    je   1f
    ret  8
1:  jmp  dword ptr [_g_origPolyline]
.globl _stubPolyline2
_stubPolyline2:                         # 0x541E50, render command 9 (two-colour line, the rope in a game):
    cmp  dword ptr [_g_ropeOn], 0       # ECX scene, ESI count, stack points, colour, colour 2; ret 0xC
    je   2f
    push eax
    push ecx
    push edx
    push dword ptr [esp+20]            # colour (ret, points, colour, colour2 + 3 pushes)
    push dword ptr [esp+20]            # points
    push esi                           # count
    push ecx                           # scene
    call _ropeLine
    add  esp, 16
    mov  [_g_ropeDone], eax
    pop  edx
    pop  ecx
    pop  eax
    cmp  dword ptr [_g_ropeDone], 0
    je   2f
    ret  0xC
2:  jmp  dword ptr [_g_origPolyline2]
.att_syntax
)");
extern "C" void *g_origPolyline2;
void *g_origPolyline2 = nullptr;
extern "C" void stubPolyline2();
extern "C" void stubPolyline();
int __cdecl ropeLine(void *, DWORD count, const int32_t *pts, DWORD colour) {
    {   static int n = 0;
        if (n < 5) { n++; logf("worms1: polyline call: queue %p rect %p slots %d count %lu colour %lu\n", g_queue, (void *)origDrawRect, (int)g_w1Slots, count, colour); } }
    if (!g_queue || count < 2 || count > 4096) return 0;
    if (g_osc && g_drawPolyline) { g_haloNext = true; emit(pts, (int)count); return 1; }   // osc: the rope is one beam (with afterglow)
    {   static std::map<DWORD, int> seen;
        if (seen[colour]++ == 0) logf("worms1: polyline colour %lu, %lu points -> Worms 1 rope\n", colour, count); }
    const int s = g_ropeBlock > 0 ? g_ropeBlock : g_w1Scale;       // GORILLA: a coarse liana in the chimp's browns
    DWORD col[2] = { g_w1SlotTint[0][1], g_w1SlotTint[0][5] };
    if (g_look == LOOK_WORMS1) { col[0] = g_w1SlotTint[0][10]; col[1] = g_w1SlotTint[0][9]; }   // Worms 1: red, orange
    int k = 0;
    auto fl = [&](int v) { return v >= 0 ? v / s : -((-v + s - 1) / s); };   // pixel → block (floor)
    int lastX = INT_MIN, lastY = INT_MIN;
    for (DWORD i = 0; i + 1 < count; i++) {
        int x0 = fl(pts[3 * i] >> 16), y0 = fl(pts[3 * i + 1] >> 16);
        int x1 = fl(pts[3 * (i + 1)] >> 16), y1 = fl(pts[3 * (i + 1) + 1] >> 16);
        int dx = abs(x1 - x0), dy = -abs(y1 - y0), sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, err = dx + dy;
        for (int guard = 0; guard < 20000; guard++) {             // Bresenham in blocks
            if (x0 != lastX || y0 != lastY) {
                origDrawRect(g_queue, 0, g_objLayer, (x0 * s) << 16, (y0 * s) << 16, ((x0 + 1) * s) << 16, ((y0 + 1) * s) << 16, col[k++ & 1]);
                lastX = x0; lastY = y0;
            }
            if (x0 == x1 && y0 == y1) break;
            int e2 = 2 * err;
            if (e2 >= dy) { err += dy; x0 += sx; }
            if (e2 <= dx) { err += dx; y0 += sy; }
        }
    }
    return 1;
}
static void installRope() {
    static const BYTE polyPat[] = "\x8b\x88\x04\x00\x01\x00\x8d\x14\x7f\x03\xd2\x03\xd2\x81\xf9\x00\x08\x00\x00\x53\x8d\x5a\x1c\x7d\x58\x56\x8b\x30\x2b\xf3\x78\x50\x89\x30";
    BYTE *fn = find("DrawPolyline (rope)", polyPat, "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx");
    if (!fn) { logf("worms1: rope stays W:A's\n"); return; }
    // RenderRope (3.8.1 0x500720, the only caller of both) uses 0x541E50 when the rope has a second colour (always in a
    // game, 2026-12-10 – the plain DrawPolyline was never called for the rope).
    static const BYTE poly2Pat[] = "\x8b\x81\x04\x00\x01\x00\x8d\x14\x76\x03\xd2\x03\xd2\x3d\x00\x08\x00\x00\x53\x8d\x5a\x20\x7d\x5f\x57\x8b\x39\x2b\xfb\x78\x57\x89\x39";
    BYTE *fn2 = find("DrawPolyline2 (rope, two colours)", poly2Pat, "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx");
    if (fn2 && MH_CreateHook(fn2, (void *)&stubPolyline2, &g_origPolyline2) == MH_OK && MH_EnableHook(fn2) == MH_OK)
        logf("worms1: rope (two colours) hooked at 0x%08lX\n", (DWORD)fn2);
    g_drawPolyline = fn;                // osc: our own beams go to the original (or, once hooked, its trampoline)
    if (MH_CreateHook(fn, (void *)&stubPolyline, &g_origPolyline) == MH_OK && MH_EnableHook(fn) == MH_OK) {
        g_ropeOn = 1; g_drawPolyline = g_origPolyline;
        logf("worms1: rope hooked (DrawPolyline 0x%08lX)\n", (DWORD)fn);
    }
}

// W:A names slope variants with a trailing d / u ("wbrth1d.spr", "wbazu.spr") → band 1 (down) / 2 (up)
static int slopeBand(const char *name) {
    if (!name) return 0;
    const char *dot = strrchr(name, '.');
    if (!dot || dot == name) return 0;
    char c = (char)tolower((unsigned char)dot[-1]);
    return c == 'd' ? 1 : c == 'u' ? 2 : 0;
}
// Worms 1 shows the shot power in its fixed bottom panel (aik's screenshot: a bar filling yellow → orange → red in a
// dark purple frame). Stage 1: the same bar in blocks under the charging worm; W:A's own charge blobs are hidden via
// the table (blob.spr). [Worms] PowerBar=0 switches it off.
static int g_powerBar = 1;
static void drawPowerBar(BYTE *w) {
    if (!g_queue || !origDrawRect || *(DWORD *)(w + 0x44) != 0x68) return;     // 0x68 = charging
    static DWORD frame = 0, fillCol[12];
    static bool init = false;
    if (!init) {
        init = true;
        frame = nearestSlot(60 | 0 << 8 | 90 << 16);
        for (int i = 0; i < 12; i++) {                         // yellow (240,230,0) → orange (240,120,0) → red (220,20,0)
            int r, g;
            if (i < 6) { r = 240; g = 230 - i * 110 / 5; } else { r = 240 - (i - 6) * 20 / 5; g = 120 - (i - 6) * 100 / 5; }
            fillCol[i] = nearestSlot(r | g << 8 | 0 << 16);
        }
    }
    int p = *(int *)(w + 0x248);
    {   static int n = 0, last = -1; if (n < 40 && p != last) { n++; last = p; logf("worms1: power %X\n", p); } }
    if (p < 0) p = 0;
    if (p > 0x10000) p = 0x10000;
    const int s = g_w1Scale, W = 12;                           // 12 Worms 1 pixels wide, 1 high, frame around
    int cx = *(int *)(w + 0x84) >> 16, by = (*(int *)(w + 0x88) >> 16) + 8 + s;
    int x0 = cx - (W + 2) * s / 2, y0 = by;
    if (g_w1Snap) { x0 -= ((x0 % s) + s) % s; y0 -= ((y0 % s) + s) % s; }
    origDrawRect(g_queue, 0, g_objLayer, x0 << 16, y0 << 16, (x0 + (W + 2) * s) << 16, (y0 + 3 * s) << 16, frame);
    int filled = (p * W + 0xFFFF) >> 16;
    for (int i = 0; i < filled && i < W; i++)
        origDrawRect(g_queue, 0, g_objLayer, (x0 + (i + 1) * s) << 16, (y0 + s) << 16, (x0 + (i + 2) * s) << 16, (y0 + 2 * s) << 16, fillCol[i]);
}
// GORILLA.BAS asks "Angle:" and "Velocity:" as text. Here: the same two lines above the aiming worm, filled from
// W:A's own analog aim (input unchanged – only the display): angle +0x24C (0 down, 0x8000 level, 0x10000 up) →
// −90..90°, power +0x248 (0..0x10000 while charging) → 0..100. Font: IBM EGA 8×14 (ibm-ega-8x14.bin, 14 bytes/char).
static void drawEga(const char *txt, int x0, int y0, DWORD layer, DWORD slot) {
    const int s = g_textScale;
    if (!slot) slot = g_textSlot;
    for (int i = 0; txt[i]; i++) {
        const BYTE *g = g_ega.data() + (BYTE)txt[i] * 14;
        for (int y = 0; y < 14; y++)
            for (int x = 0; x < 8;) {
                if (!(g[y] & (0x80 >> x))) { x++; continue; }
                int x2 = x + 1;
                while (x2 < 8 && (g[y] & (0x80 >> x2))) x2++;
                int px = x0 + (i * 8 + x) * s, py = y0 + y * s;
                origDrawRect(g_queue, 0, layer, px << 16, py << 16, (px + (x2 - x) * s) << 16, (py + s) << 16, slot);
                x = x2;
            }
    }
}
static void drawAimText(BYTE *w) {
    DWORD st = *(DWORD *)(w + 0x44);
    if (g_ega.empty() || !g_queue || !origDrawRect || (st != 0x67 && st != 0x68)) return;   // 0x67 aiming, 0x68 charging
    if (g_osc) g_textSlot = shadeSlot(0);   // drawn with DrawRect into the world: palette #3 works there
    else if (!g_textSlot) g_textSlot = nearestSlot(0xFFFFFF);
    int a = *(int *)(w + 0x24C), deg = ((a - 0x8000) * 90 + (a >= 0x8000 ? 0x4000 : -0x4000)) / 0x8000;
    char l1[24], l2[24];
    snprintf(l1, sizeof l1, "Angle: %d", deg);
    if (st == 0x68) {
        int p = *(int *)(w + 0x248); if (p < 0) p = 0; if (p > 0x10000) p = 0x10000;
        snprintf(l2, sizeof l2, "Velocity: %d", (p * 100 + 0x8000) >> 16);
    } else snprintf(l2, sizeof l2, "Velocity: _");
    const int s = g_textScale;
    int cx = *(int *)(w + 0x84) >> 16, top = g_osc ? (*(int *)(w + 0x88) >> 16) - 98 - (int)(g_liftFixed >> 16)   // above W:A's name + health
        : (*(int *)(w + 0x88) >> 16) + 8 - 16 * g_w1Scale - 4 * 14 * s - 2 - (int)(g_liftFixed >> 16);           // above name + health
    int wd = (int)strlen(l2) * 8 * s;
    drawEga(l1, cx - wd / 2, top, g_objLayer, 0);
    drawEga(l2, cx - wd / 2, top + 14 * s, g_objLayer, 0);
}
// W:A animations that need no weapon: idle, moving, falling … – they fall back to the plain standing worm, everything
// else without an own entry is a weapon/tool and gets the red marking ("?aim" / "?weapon" in the table).
static bool isPlainMove(const char *name) {
    static const char *plain[] = { "wbrth", "wblink", "wglnce", "wscrtch", "wmunch", "wlazy", "wolook", "wulook", "wpeek",
        "wtache", "wbghead", "wjump", "wland", "wfall", "wslide", "wsldlk", "wroll", "wfly", "wbackflp", "waccuse", "wscarey",
        "wcough", "wdie", "wwinner", "wtwang", "wpbrth", "wpbrtlk", "wwalk", "wbndlnk", "wbndbak", "wbungee" };
    for (const char *p : plain) if (!_strnicmp(name, p, strlen(p))) return true;
    return false;
}
// wkHatFun hats arrive as the worm's extra sprites named "wkhatfun:hats\<name>\…". The colour comes from a keyword
// in the name (EGA colours), else from a hash of the name – same hat, same colour, on every machine.
static int g_hatDrone = 0;              // [Gorilla] HatDrone= n: the hat as ONE block of n×Scale px at the hat's own place
static int g_pixelHat = 1;              // [Gorilla] PixelHat=1 pixel hat in team colour, 2 = in the hat's own colour,
                                        //   0 = hide hats, -1 = leave wkHatFun's hats alone
static DWORD teamSlot(int colour);
static DWORD hatSlot(const char *name) {
    static std::map<std::string, DWORD> cache;
    auto it = cache.find(name);
    if (it != cache.end()) return it->second;
    static const struct { const char *key; DWORD rgb; } kw[] = {    // R | G<<8 | B<<16
        {"mushroom", 0x5555FF}, {"purple", 0xAA00AA}, {"party", 0xFF55FF}, {"black", 0x555555}, {"pirate", 0x555555},
        {"crown", 0x55FFFF}, {"green", 0x55FF55}, {"wizard", 0xFF5555}, {"tinfoil", 0xAAAAAA}, {"alu", 0xAAAAAA},
        {"bobble", 0x5555FF}, {"red", 0x0000AA}, {"blue", 0xAA0000}, {"helmet", 0x00AA00} };
    static const DWORD ega[] = {0x0000AA, 0x00AA00, 0xAAAA00, 0xAA00AA, 0x5555FF, 0x55FF55, 0xFFFF55, 0xFF55FF, 0x55FFFF};
    std::string n = name; for (char &c : n) c = (char)tolower((unsigned char)c);
    DWORD rgb = 0;
    for (auto &k : kw) if (n.find(k.key) != std::string::npos) { rgb = k.rgb; break; }
    if (!rgb) { DWORD h = 2166136261u; for (char c : n) h = (h ^ (BYTE)c) * 16777619u; rgb = ega[h % 9]; }
    DWORD slot = nearestSlot(rgb);
    logf("gorilla: pixel hat for %s -> colour %06lX slot %lu\n", name, rgb, slot);
    return cache[name] = slot;
}
// ================================================================ GUNNER: teletype
// The look of the 1970s BASIC listings (GUNNER, 1973): no pictures – what happens is typed as lines. Worms are one
// character on an 8×14 text grid ('M' in the team colour), crates/mines/drums are characters (map: glyph=), shots are
// invisible until they land. Lines are typed into W:A's world text box (world+0x544) and blitted to the screen with the
// display's DrawScaled (vtable +0x50) – the way WormForge's HUD notices do it. Display only: nothing goes to the
// network, the replay or the chat queue.
#include <deque>
struct GWorm { int x = 0, y = 0, hp = -1, state = 0, angle = 0, power = 0; DWORD seen = 0; char name[17] = ""; bool dead = false; };
static std::map<BYTE *, GWorm> g_gw;
static BYTE *g_gActive = nullptr;
static std::deque<std::string> g_ttyQueue;     // lines still to type
static std::vector<std::string> g_ttyDone;     // typed lines (newest last)
static std::string g_ttyCur; static size_t g_ttyPos = 0;
static int g_shotX = 0, g_shotY = 0; static DWORD g_shotFrame = 0; static bool g_shotLive = false;
static int g_ttyLines = 7;                     // [Gunner] Lines=
static void tty(const char *fmt, ...) {
    char b[160]; va_list a; va_start(a, fmt); vsnprintf(b, sizeof b, fmt, a); va_end(a);
    for (char *c = b; *c; c++) *c = (char)toupper((unsigned char)*c);
    logf("gunner: %s\n", b);
    if (g_ttyQueue.size() < 40) g_ttyQueue.push_back(b);
}
static const char *gName(BYTE *w) { auto it = g_gw.find(w); return it != g_gw.end() && it->second.name[0] ? it->second.name : "WORM"; }
static void dirText(int dx, int dy, char *out, size_t n) {   // "47 PX RIGHT, 12 PX DOWN"
    char h[32] = "", v[32] = "";
    if (dx) snprintf(h, sizeof h, "%d PX %s", abs(dx), dx > 0 ? "RIGHT" : "LEFT");
    if (dy) snprintf(v, sizeof v, "%d PX %s", abs(dy), dy > 0 ? "DOWN" : "UP");
    snprintf(out, n, "%s%s%s", h, *h && *v ? ", " : "", v);
}
// ================================================================ SCORCH: stars, team-coloured tanks, barrel, trails
static int g_stars = 1, g_trails = 1;          // [Scorch] Stars= Trails=
static DWORD g_starLayer = 0x1A0000;           // [Scorch] StarLayer= (hex)
struct Trail { std::vector<int32_t> p; DWORD last = 0; };
static std::vector<Trail> g_trail;
static void scorchTrailAdd(int x, int y) {
    if (!g_trails) return;
    Trail *best = nullptr; long bd = 40 * 40;                 // continue the trail whose end is near (clusters: several)
    for (Trail &t : g_trail) { if (t.p.empty() || g_frameNo - t.last > 3) continue;
        long dx = x - (t.p[t.p.size() - 3] >> 16), dy = y - (t.p[t.p.size() - 2] >> 16), d = dx * dx + dy * dy;
        if (d < bd) { bd = d; best = &t; } }
    if (!best) { if (g_trail.size() >= 24) return; g_trail.emplace_back(); best = &g_trail.back(); }
    best->last = g_frameNo;
    if (!best->p.empty()) { int lx = best->p[best->p.size() - 3] >> 16, ly = best->p[best->p.size() - 2] >> 16;
        if (abs(lx - x) + abs(ly - y) < 3) return; }
    if (best->p.size() < 3 * 1500) { best->p.push_back(x << 16); best->p.push_back(y << 16); best->p.push_back(0); }
}
static void scorchTrailsDraw() {
    if (!g_trails || !g_drawPolyline || !g_queue) return;
    static DWORD slot = 0; if (!slot && g_display) slot = nearestSlot(0xFF9090);   // light violet-blue (R|G<<8|B<<16)
    for (Trail &t : g_trail) if (t.p.size() >= 6) polyRaw(t.p.data(), (int)t.p.size() / 3, slot);
}
static void scorchStars(void *q) {               // a fixed star field in world coordinates (hash per 64-px cell)
    if (!g_stars || !g_display || readable((BYTE *)g_display + 0x3560, 0x20) < 0x20) return;
    BYTE *d = (BYTE *)g_display;
    int camX = *(int *)(d + 0x3560), camY = *(int *)(d + 0x3564), W = *(int *)(d + 0x3548), H = *(int *)(d + 0x354C);
    static DWORD white = 0, grey = 0; if (!white) { white = nearestSlot(0xFFFFFF); grey = nearestSlot(0x909090); }
    int x0 = (-camX) >> 6, y0 = (-camY) >> 6, n = 0;
    for (int cy = y0 - 1; cy <= y0 + H / 64 + 1; cy++)
        for (int cx = x0 - 1; cx <= x0 + W / 64 + 1; cx++) {
            DWORD h = ((DWORD)cx * 73856093u) ^ ((DWORD)cy * 19349663u); h = (h ^ (h >> 13)) * 0x5bd1e995u; h ^= h >> 15;
            if (h % 3) continue;
            int x = cx * 64 + (int)(h >> 8 & 63), y = cy * 64 + (int)(h >> 16 & 63);
            origDrawRect(q, 0, g_starLayer, x << 16, y << 16, (x + 1) << 16, (y + 1) << 16, (h >> 24) & 1 ? white : grey);
            if (++n > 400) break;
        }
    {   static int nl = 0; if (nl++ < 3) logf("scorch: %d stars, view %d,%d %dx%d, slots %lu/%lu\n", n, camX, camY, W, H, white, grey); }
}
static void scorchBarrel(BYTE *w, bool right) {   // the barrel at the real aim angle (last one kept while not aiming)
    static std::map<BYTE *, int> lastAngle;
    DWORD st = *(DWORD *)(w + 0x44);
    if (st == 0x67 || st == 0x68) lastAngle[w] = *(int *)(w + 0x24C);
    int a = lastAngle.count(w) ? lastAngle[w] : 0xC000;          // default 45° up
    double th = (a - 0x8000) / 32768.0 * M_PI / 2;
    int s = g_w1Scale, fx = *(int *)(w + 0x84) >> 16, feet = (*(int *)(w + 0x88) >> 16) + 8;
    double ox = fx, oy = feet - 5 * s, len = 5.5 * s, dir = right ? 1 : -1;
    int32_t p[6] = { (int32_t)lround(ox * 65536), (int32_t)lround(oy * 65536), 0,
                     (int32_t)lround((ox + cos(th) * len * dir) * 65536), (int32_t)lround((oy - sin(th) * len) * 65536), 0 };
    if (g_drawPolyline && g_queue) {
        drawPolyline(g_queue, 2, p, teamSlot(*(int *)(w + 0x10C)));
        p[0] += 0x10000; p[3] += 0x10000; drawPolyline(g_queue, 2, p, teamSlot(*(int *)(w + 0x10C)));   // 2 px thick
    }
}
void gunnerShot(int x, int y) { g_shotX = x; g_shotY = y; g_shotFrame = g_frameNo; g_shotLive = true; if (g_look == LOOK_SCORCH) scorchTrailAdd(x, y); }
static void gunnerTick() {                     // once per frame (the sky rect)
    if (g_shotLive && g_frameNo - g_shotFrame > 2) {          // the shot is gone: it landed (or left the map)
        g_shotLive = false;
        const GWorm *best = nullptr; long bd = LONG_MAX;
        for (auto &kv : g_gw) { const GWorm &g = kv.second;
            if (g.dead || g_frameNo - g.seen > 50) continue;
            long d = (long)(g.x - g_shotX) * (g.x - g_shotX) + (long)(g.y - g_shotY) * (g.y - g_shotY);
            if (d < bd) { bd = d; best = &g; } }
        if (best && bd <= 12 * 12) tty("*** DIRECT HIT ON %s", best->name);
        else if (best) { char d[64]; dirText(g_shotX - best->x, g_shotY - best->y, d, sizeof d); tty("*** IMPACT %s OF %s", d, best->name); }
        else tty("*** IMPACT AT %d,%d", g_shotX, g_shotY);
    }
    if (g_ttyCur.empty() || g_ttyPos >= g_ttyCur.size()) {
        if (!g_ttyCur.empty()) { g_ttyDone.push_back(g_ttyCur); g_ttyCur.clear(); }
        if (g_ttyDone.size() > 40) g_ttyDone.erase(g_ttyDone.begin(), g_ttyDone.begin() + 20);
        if (!g_ttyQueue.empty()) { g_ttyCur = g_ttyQueue.front(); g_ttyQueue.pop_front(); g_ttyPos = 0; }
    }
    if (!g_ttyCur.empty()) g_ttyPos += g_ttyQueue.size() > 3 ? 8 : 2;   // typing speed; a backlog types faster
}
static void *__stdcall hookSetTB(void *box, const char *msg, int colour, int c1, int c2, int *w, int *h, int opacity);
static void gunnerDraw(void *disp) {
    static DWORD last = 0xFFFFFFFF;
    if (last == g_frameNo || !g_ddgame || !disp) return;
    last = g_frameNo;
    BYTE *d = (BYTE *)disp;
    void *box = *(void **)(g_ddgame + 0x544);
    if (!box || readable(d + 0x3560, 8) < 8) return;
    {   static bool once = false; if (!once) { once = true; logf("gunner: world+4 %p display %p, text box %p, view %d,%d, screen %dx%d\n",
            *(void **)(g_ddgame + 4), disp, box, *(int *)(d + 0x3560), *(int *)(d + 0x3564), *(int *)(d + 0x3548), *(int *)(d + 0x354C)); } }
    std::vector<std::string> show;
    int n = (int)g_ttyDone.size(), first = std::max(0, n - (g_ttyCur.empty() ? g_ttyLines : g_ttyLines - 1));
    for (int i = first; i < n; i++) show.push_back(g_ttyDone[i]);
    if (!g_ttyCur.empty()) show.push_back(g_ttyCur.substr(0, std::min(g_ttyPos, g_ttyCur.size())) + ((g_frameNo / 12) & 1 ? "_" : " "));
    int camX = *(int *)(d + 0x3560), camY = *(int *)(d + 0x3564), y = 34;
    for (auto &l : show) {
        if (l.empty()) { y += 16; continue; }
        int w = 0, h = 0;
        BYTE *bmp = (BYTE *)hookSetTB(box, l.c_str(), 6, 0, 0, &w, &h, 0x10000);
        if (!bmp || w <= 0 || h <= 0) { static int nf = 0; if (nf++ < 5) logf("gunner: text box bake failed\n"); return; }
        origDrawScaled(disp, 0, (12 - camX + w / 2) << 16, (y - camY + h / 2) << 16, bmp, 0, 0, w, h, 0x100000);
        y += 16;
    }
}
static void gunnerWorm(BYTE *w) {               // per worm and frame: its character + the events it shows
    GWorm &g = g_gw[w];
    g.x = *(int *)(w + 0x84) >> 16; g.y = *(int *)(w + 0x88) >> 16; g.seen = g_frameNo;
    if (!g.name[0]) { memcpy(g.name, w + 0x2F0, 16); g.name[16] = 0; for (char *c = g.name; *c; c++) *c = (char)toupper((unsigned char)*c); }
    DWORD st = *(DWORD *)(w + 0x44);
    bool active = *(int *)(w + 0x104) && !*(int *)(w + 0x108);
    if (active && g_gActive != w) {
        g_gActive = w;
        tty("%s", "");
        if (g_windLen) tty("%s'S TURN.  WIND %d %s", g.name, abs(g_windLen), g_windLen > 0 ? "RIGHT" : "LEFT");
        else tty("%s'S TURN.  NO WIND", g.name);
        // wkHatFun too? Now and then the hat makes the news (aik). Pick by a hash of name + turn count – never the
        // game's random generator (cosmetic, but keep the simulation untouched).
        for (DWORD i = 1; i < g_nHidden && i < 32; i++) {
            DWORD id = g_hidden[i] & 0xFFFF;
            if (id >= 1024 || !g_spriteName[id] || _strnicmp(g_spriteName[id], "wkhatfun:", 9)) continue;
            static int turns = 0; turns++;
            unsigned hsh = 2166136261u; for (const char *c = g.name; *c; c++) hsh = (hsh ^ (BYTE)*c) * 16777619u;
            hsh = (hsh ^ (unsigned)turns) * 16777619u;
            if (hsh % 3) break;
            // sprite name "wkhatfun:hats\purple-top-hat\…" → "PURPLE TOP HAT" (the hat's folder)
            const char *src = g_spriteName[id] + 9;
            if (const char *b = strchr(src, '\\')) src = b + 1;
            char hn[48]; int k = 0;
            for (const char *c = src; *c && *c != '\\' && *c != '/' && *c != '|' && *c != '.' && k < 47; c++)
                hn[k++] = *c == '-' || *c == '_' ? ' ' : (char)toupper((unsigned char)*c);
            hn[k] = 0;
            static const char *adj[] = {"FANCY", "DASHING", "SPLENDID", "QUESTIONABLE", "MAGNIFICENT", "SUSPICIOUS"};
            const char *a = adj[(hsh >> 8) % 6];
            // one ticker line (the text box takes ~54 characters, longer ones W:A would draw in its own big font):
            // without the adjective if needed, then the name cut
            char line[160]; snprintf(line, sizeof line, "%s IS WEARING A %s %s.", g.name, a, hn);
            if (strlen(line) > 54) snprintf(line, sizeof line, "%s IS WEARING A %s.", g.name, hn);
            if (strlen(line) > 54) { line[53] = '.'; line[54] = 0; }
            tty("%s", line);
            break;
        }
    }
    if (st == 0x67 || st == 0x68) {
        int a = *(int *)(w + 0x24C); g.angle = ((a - 0x8000) * 90 + (a >= 0x8000 ? 0x4000 : -0x4000)) / 0x8000;
        if (st == 0x68) { int p = *(int *)(w + 0x248); p = std::clamp(p, 0, 0x10000); g.power = (p * 100 + 0x8000) >> 16; }
    }
    if (g.state == 0x68 && st != 0x68) tty("%s FIRES: ELEVATION %d, VELOCITY %d", g.name, g.angle, g.power);
    g.state = (int)st;
    int hp = *(int *)(w + 0x17C) >> 16;
    if (g.hp >= 0 && hp < g.hp) {
        if (hp <= 0) { tty("%s IS DESTROYED", g.name); g.dead = true; }
        else tty("%s: %d HP LEFT (-%d)", g.name, hp, g.hp - hp);
    }
    g.hp = hp;
    if (g.dead) return;
    if (!g_ega.empty() && g_queue && origDrawRect) drawGlyph('M', g.x - 4, g.y, g_objLayer, teamSlot(*(int *)(w + 0x10C)));
    if (g_aimText) drawAimText(w);
}
static void gunnerHurt(BYTE *w, int type, BYTE *data) {
    if (!data) return;
    const char *n = gName(w);
    // 0x1C (explosion) goes to every worm with the blast's full strength – the real damage shows at the turn's end ("HP LEFT")
    if (type == 0x4B && readable(data, 0x1C) >= 0x1C && *(int *)(data + 0x14) > 0)
        tty(*(int *)data == 10 ? "%s HIT: %d%% OF ITS HEALTH" : "%s HIT: %d DAMAGE", n, *(int *)(data + 0x14));
    else if (type == 0x3E) { static std::map<BYTE *, DWORD> said; if (g_frameNo - said[w] > 500) { said[w] = g_frameNo; tty("%s IS POISONED", n); } }
}
static void drawWorms1(BYTE *w) {
    if (g_look == LOOK_GUNNER) { gunnerWorm(w); return; }
    const char *name = nullptr; DWORD progress = 0; bool right = false;
    if (g_nHidden) {
        DWORD id = g_hidden[0] & 0xFFFF;
        name = id < 1024 ? baseName(g_spriteName[id]) : nullptr;
        progress = g_hiddenFrame[0];
        right = (g_hidden[0] & 0x40000) != 0;
        if (id < 1024) g_wormId[id] = true;
    }
    const W1Entry *e = findEntry(g_w1Worm, name);
    {   static std::map<std::string, int> seen;                      // work list: worm sprites without own entry
        if (name && seen[name]++ == 0) {
            if (!e || (e->prefix && e->name.empty())) logf("worms1: unmapped worm sprite %s (fallback)\n", name);
            else logf("worms1: worm sprite %s -> %s%s\n", name, e->name.c_str(), e->prefix ? "*" : "");
        } }
    if (!e) for (const W1Entry &x : g_w1Worm) if (x.prefix && x.name.empty()) { e = &x; break; }
    if (e && e->prefix && e->name.empty() && name && !isPlainMove(name)) {   // no own entry and not an idle/move animation:
        DWORD st = *(DWORD *)(w + 0x44);                                       // mark it – "?aim" (aiming: bazooka, red weapon)
        const W1Entry *m = findEntry(g_w1Worm, st == 0x67 || st == 0x68 ? "?aim" : "?weapon");   // or "?weapon" (red worm)
        if (m) e = m;
    }
    {   static int n = 0; static const char *lastName = nullptr; static const W1Entry *lastE = nullptr;
        if ((name != lastName || e != lastE) && n < 5000) { n++; lastName = name; lastE = e;
            logf("worms1: worm %s progress %04lX right %d -> %s\n", name ? name : "?", progress & 0xFFFF, right, e ? (e->name.empty() ? "*" : e->name.c_str()) : "nothing"); } }
    if (g_powerBar) drawPowerBar(w);
    if (g_aimText) drawAimText(w);
    int band = 0;
    if (e && e->mode == 1) {                 // aim: W:A's aim angle (+0x24C: 0 down, 0x8000 level, 0x10000 up) → 3 Worms 1 bands
        int a = *(int *)(w + 0x24C);
        band = a < 0x8000 - 0x1C00 ? 1 : a > 0x8000 + 0x1C00 ? 2 : 0;
        static int lastBand = -1, nb = 0;
        if (band != lastBand && nb < 300) { nb++; lastBand = band; logf("worms1: aim %s angle %X state %lX -> band %d\n", name, a, *(DWORD *)(w + 0x44), band); }
    } else if (e && e->mode == 2) band = slopeBand(name);
    if (g_look == LOOK_SCORCH) {
        static BYTE *active = nullptr;                         // a new turn clears the trails
        if (*(int *)(w + 0x104) && !*(int *)(w + 0x108) && active != w) { active = w; g_trail.clear(); }
        g_hatSlot = teamSlot(*(int *)(w + 0x10C));            // sheet index 8 = the team colour
        if (e && e->x == 0 && e->y == 0) scorchBarrel(w, right);
    }
    g_lastCellX = -1;
    if (e && !e->vec) drawEntry(*e, progress, *(int *)(w + 0x84) >> 16, *(int *)(w + 0x88) >> 16, g_objLayer, e->flip && !right, band);
    g_wormCell = {g_lastCellX, g_lastCellY, g_lastCellW, g_lastCellH, g_lastOX, g_lastOY, g_lastScale, g_lastMirror};
    if (e && e->tint == 1 && g_wormCell.x >= 0) wormFlame(g_wormCell);   // animation without own graphics: a small flame
    if (g_look == LOOK_SCORCH) g_hatSlot = 0;
    // the worm's other sprites (crosshair, arrow …): [object] entries at their own place
    const char *hat = nullptr; int hatI = -1;
    for (DWORD i = 1; i < g_nHidden && i < 32; i++) {
        DWORD id = g_hidden[i] & 0xFFFF;
        if (id < 1024 && g_spriteName[id] && !_strnicmp(g_spriteName[id], "wkhatfun:", 9) && g_pixelHat >= 0) {   // wkHatFun's hat:
            hat = g_spriteName[id]; hatI = (int)i; continue;                                               // never drawn as is
        }
        // wkHatFun can also use the game's own sprites as hats (e.g. hmissil1.spr, sheeplau.spr on a test team): drawn
        // inside the worm's render like its own hats. Anything here that is not the crosshair, an arrow or a rope part
        // counts as a hat (W:A draws weapons as worm sprites, projectiles as their own objects – not in the worm's render).
        if (id < 1024 && g_spriteName[id] && g_pixelHat >= 0 && g_look != LOOK_GORILLA) {
            const char *bn = baseName(g_spriteName[id]);
            if (_strnicmp(bn, "crshair", 7) && _strnicmp(bn, "arrow", 5) && _strnicmp(bn, "rope", 4) && _strnicmp(bn, "cursor", 6)
                && _strnicmp(bn, "blob", 4)) {                 // blob.spr: W:A's own, no hat (gave hatless worms a green block)
                {   static std::map<DWORD, int> seenH; if (seenH[id]++ == 0) logf("worms1: worm extra %s counts as a hat\n", bn); }
                hat = g_spriteName[id]; hatI = (int)i; continue;
            }
        }
        const W1Entry *o = id < 1024 ? findEntry(g_w1Obj, baseName(g_spriteName[id])) : nullptr;
        if (o && o->spin > 0) continue;              // a projectile in the worm's hand: never drawn (its turn would show the
                                                      // aim angle) – the aiming chimp holds a fixed banana in its sheet cell
        if (o) drawEntry(*o, g_hiddenFrame[i], (int)g_hiddenX[i] >> 16, (int)g_hiddenY[i] >> 16, g_hiddenLayer[i], o->flip && !(g_hidden[i] & 0x40000));
        else if (g_hiddenScene[i] && g_passExtras)        // not in the table: W:A draws it (charge indicator, …)
            callDrawLocal(g_hiddenScene[i], g_hiddenY[i], g_hiddenLayer[i], g_hiddenX[i], g_hidden[i], g_hiddenFrame[i]);
        {   static std::map<DWORD, int> seenX;
            if (id < 1024 && seenX[id]++ == 0) logf("worms1: worm extra %s -> %s\n", g_spriteName[id] ? baseName(g_spriteName[id]) : "?",
                                                   o ? "table" : g_hiddenScene[i] && g_passExtras ? "W:A" : "hidden"); }
    }
    if (e && e->vec && e->x >= 0)                       // wkBallisticHistory: the vector worm (+ its hat, aim beam)
        oscWormFigure(*(int *)(w + 0x84) >> 16, (*(int *)(w + 0x88) >> 16) + 8, right, name, progress, *(int *)(w + 0x10C), w,
                      g_pixelHat > 0 ? hat : nullptr);
    else if (hat && g_pixelHat > 0 && g_hatDrone > 0 && hatI >= 0 && g_queue && origDrawRect) {
        // HatDrone: one block where wkHatFun would draw the hat – it follows the hat line, so on a tank it floats
        // beside it like a little blocky companion drone (aik: "charmant", keep it for duel/scorch)
        const int b = g_hatDrone * g_w1Scale, hx = ((int)g_hiddenX[hatI] >> 16) - b / 2, hy = ((int)g_hiddenY[hatI] >> 16) - b / 2;
        DWORD slot = g_pixelHat == 2 ? hatSlot(hat) : teamSlot(*(int *)(w + 0x10C));
        origDrawRect(g_queue, 0, g_objLayer, hx << 16, hy << 16, (hx + b) << 16, (hy + b) << 16, slot);
    }
    else if (hat && g_pixelHat > 0 && e && e->x >= 0) {      // instead: a very rudimentary pixel hat in the hat's colour
        const W1Entry *h = findEntry(g_w1Worm, "?hat");
        if (h && h->name != "?hat") h = nullptr;                // the "*" fallback matches everything – not a hat cell
        if (!h && !g_w1Pix.empty() && g_queue && origDrawRect && ensureW1Slots()) {
            // no hat cell in the sheet (worms1: the sheet is the player's own Worms 1 files): ONE sheet pixel as the hat
            // (aik: "ein Block-Pixel reicht"), on the head behind the eye – found per drawn cell (walking bobs the head):
            // eye = the brightest colour's pixels, the rear one (nearer the body's middle), then up to the first empty pixel.
            // aik's sketch (2026-12-11), MiniHat=1..3: eye = the white column; 1 block = above the rearmost head pixel (2 columns behind
            // the eye), 2 blocks = + above the head pixel next to the eye, 3 blocks = + one more on top of the first. MiniHat=4: a little top hat ON the eye (brim 3 + crown 1).
            static std::map<long long, std::vector<std::pair<int, int>>> spot;   // cell → hat pixels (sheet coords in the cell)
            static int white = -1;
            {   static int gen = -1; if (gen != g_sheetGen) { spot.clear(); white = -1; gen = g_sheetGen; } }
            if (white < 0) { bool used[256] = {}; for (BYTE c : g_w1Pix) used[c] = true;
                             int best = -1; for (int i = 0; i < 256; i++) { if (!used[i] || i == g_w1Bg) continue; int v = g_w1Rgb[3 * i] + g_w1Rgb[3 * i + 1] + g_w1Rgb[3 * i + 2];
                                 if (v > best) { best = v; white = i; } } logf("worms1: mini hat – eye colour index %d, %d block(s)\n", white, g_miniHat); }
            const CellPos &c = g_wormCell;
            if (c.x >= 0) {
                long long key = (long long)c.x << 32 | (unsigned)c.y;
                auto it = spot.find(key);
                if (it == spot.end()) {
                    const int cw = c.w, ch = c.h;
                    auto px = [&](int x, int y) { return g_w1Pix[(size_t)(c.y + y) * g_w1W + c.x + x]; };
                    int sum = 0, cnt = 0, ey = 99, ex = -1;
                    for (int y = 0; y < ch; y++) for (int x = 0; x < cw; x++) {
                        int c = px(x, y); if (c == g_w1Bg) continue; sum += x; cnt++;
                        if (c == white && y < ey) { ey = y; ex = x; } }
                    std::vector<std::pair<int, int>> r;
                    if (cnt && ex >= 0) {
                        int d = (double)sum / cnt >= ex ? 1 : -1;          // "behind the eye" = towards the body's middle
                        auto top = [&](int x) { if (x < 0 || x >= cw) return -1; for (int y = 0; y < ch; y++) if (px(x, y) != g_w1Bg && px(x, y) != white) return y; return -1; };
                        int t1 = top(ex + d), t2 = top(ex + 2 * d);
                        if (g_miniHat == 4) {                     // 4 blocks on the eye: brim 3 + crown 1 (aik's favourite)
                            const int m = g_miniHatScale > 0 ? g_miniHatScale : g_chimpOn ? 2 : 1;   // chimp worms: blocks of 2×2 (aik)
                            for (auto b : {std::pair<int, int>{-1, 0}, {0, 0}, {1, 0}, {0, 1}})
                                for (int i = 0; i < m; i++) for (int j = 0; j < m; j++)
                                    r.push_back({ex + b.first * m + i - (m - 1) / 2 + d * (m - 1), ey - 1 - b.second * m - j});   // chimp: one px back (aik: over the face)
                        } else if (t2 >= 1 && abs(t2 - ey) <= 2) {
                            r.push_back({ex + 2 * d, t2 - 1});
                            if (g_miniHat >= 2 && t1 >= 1 && abs(t1 - t2) <= 1) r.push_back({ex + d, t1 - 1});
                            if (g_miniHat >= 3 && t2 >= 2) r.push_back({ex + 2 * d, t2 - 2});
                        }
                    }
                    if (r.empty() && cnt) {            // no head next to an eye (tanks, cannons): one block on the highest point
                        for (int y = 0; y < ch && r.empty(); y++) {   // (aik: the duel/scorch box hat "knuffig" – keep it)
                            int x0 = -1, x1 = -1;
                            for (int x = 0; x < cw; x++) if (px(x, y) != g_w1Bg) { if (x0 < 0) x0 = x; x1 = x; }
                            if (x0 >= 0 && y >= 1) r.push_back({(x0 + x1) / 2, y - 1});
                            else if (x0 >= 0) r.push_back({(x0 + x1) / 2, 0});
                        }
                    }
                    it = spot.emplace(key, r).first;
                }
                const int s = c.s;
                DWORD slot = g_pixelHat == 2 ? hatSlot(hat) : teamSlot(*(int *)(w + 0x10C));
                for (auto &pt : it->second) {
                    int hx = c.ox + (c.mirror ? c.w - 1 - pt.first : pt.first) * s, hy = c.oy + pt.second * s;
                    origDrawRect(g_queue, 0, g_objLayer, hx << 16, hy << 16, (hx + s) << 16, (hy + s) << 16, slot);
                }
            }
        }
        if (h) {
            g_hatSlot = g_pixelHat == 2 ? hatSlot(hat) : teamSlot(*(int *)(w + 0x10C));
            drawEntry(*h, 0, *(int *)(w + 0x84) >> 16, *(int *)(w + 0x88) >> 16, g_objLayer, e->flip && !right);
            g_hatSlot = 0;
        }
    }
}

// The worm's own render runs with every sprite collected instead of drawn (labels etc. stay if they are not
// sprites); the first collected sprite tells the facing (0x40000 = faces right). Then the Worms 1 frame.
static DWORD g_wormSlot[8], g_whiteSlot = 0, g_aimSlot = 0; static bool g_wormSlots = false;
static void drawWorm(BYTE *w) {
    if (!g_wormSlots && g_display) {
        g_wormSlots = true;
        static const DWORD team[6] = {0x2020FF, 0xFF4020, 0x20C020, 0x20E0FF, 0xFF40FF, 0xFFFF20};   // R|G<<8|B<<16: red blue green yellow magenta cyan
        for (int i = 0; i < 6; i++) g_wormSlot[i] = nearestSlot(team[i]);
        g_whiteSlot = nearestSlot(0xFFFFFF);
        g_aimSlot = nearestSlot(0x0000FF);
        logf("worms: white slot %lu, team slots %lu %lu %lu %lu %lu %lu\n", g_whiteSlot, g_wormSlot[0], g_wormSlot[1], g_wormSlot[2], g_wormSlot[3], g_wormSlot[4], g_wormSlot[5]);
    }
    drawWorms1(w);
}

static int g_maxDetail = 0;            // [Display] MaxDetail= (0..5, -1 = off): from wkMinimal
// [Land] Colours=ega|cga|normal: every map colour (palette #3, see wkMinimal) → the nearest EGA (16) or CGA colour.
// Again whenever the palette's used count changes (new land colours, e.g. girders).
static int g_landColours = 1;
static DWORD g_landMono = 0x1E5A1E;      // [Land] Mono= (Colours=mono)
static void landPalette() {
    if (!g_landColours || !g_display) return;
    BYTE *pal = *(BYTE **)(g_display + 0x311C + 4 * 3);
    if (!pal || readable(pal, 0x710) < 0x710) return;
    int used = *(short *)(pal + 0x606);
    static int done = -1; static DWORD gen = 0;
    if (gen != g_matchGen) { gen = g_matchGen; done = -1; }
    if (used <= 0 || used > 256 || used == done) return;
    done = used;
    static const DWORD ega[16] = {0x000000, 0xAA0000, 0x00AA00, 0xAAAA00, 0x0000AA, 0xAA00AA, 0x0055AA, 0xAAAAAA,   // R|G<<8|B<<16
                                  0x555555, 0xFF5555, 0x55FF55, 0xFFFF55, 0x5555FF, 0xFF55FF, 0x55FFFF, 0xFFFFFF};
    static const DWORD cga[4] = {0x000000, 0x00AA00, 0x0000AA, 0x0055AA};            // palette 0 low: black green red brown
    static DWORD mono[1]; mono[0] = g_landMono;                                      // GUNNER: one colour
    const DWORD *tab = g_landColours == 3 ? mono : g_landColours == 2 ? cga : ega; int nt = g_landColours == 3 ? 1 : g_landColours == 2 ? 4 : 16;
    for (int i = 0; i < used; i++) {
        BYTE slot = pal[0x608 + i];
        DWORD *c = (DWORD *)(pal + 4 + 4 * slot), rgb = *c & 0xFFFFFF, best = 0; long bd = LONG_MAX;
        for (int k = 0; k < nt; k++) {
            int dr = (int)(tab[k] & 0xFF) - (int)(rgb & 0xFF), dg = (int)(tab[k] >> 8 & 0xFF) - (int)(rgb >> 8 & 0xFF), db = (int)(tab[k] >> 16) - (int)(rgb >> 16);
            long d = 3L * dr * dr + 4L * dg * dg + 2L * db * db;
            if (d < bd) { bd = d; best = tab[k]; }
        }
        *c = (*c & 0xFF000000) | best;
        pal[0x404 + slot] = 1;
    }
    *(WORD *)(pal + 0x708) = 1;
    logf("gorilla: land palette -> %s (%d colours)\n", g_landColours == 3 ? "mono" : g_landColours == 2 ? "CGA" : "EGA", used);
}
// Craters: W:A fills them from the soil texture (Landscape = DDGame+0x20, +0x90C CBitmap: +8 data, +0x10 pitch,
// +0x14 w, +0x18 h; see wkMinimal). Fill the whole texture once with the sky's palette slot (index 0 is black, not
// transparent): crater insides look like the royal blue sky. Display only (collision has its own mask).
static int g_clearSoil = 1;             // [Gorilla] SkyCraters=1
static void clearSoil() {
    static DWORD doneGen = 0; bool done = doneGen == g_matchGen;
    if (done || !g_clearSoil || !g_ddgame || !g_display || (g_osc ? !g_oscPal : g_skyRgb == 0xFFFFFFFF)) return;
    doneGen = g_matchGen;
    BYTE *land = *(BYTE **)(g_ddgame + 0x20);
    BYTE *img = land && readable(land + 0x90C, 4) >= 4 ? *(BYTE **)(land + 0x90C) : nullptr;
    if (!img || readable(img, 0x20) < 0x20) { logf("gorilla: soil texture not found\n"); return; }
    BYTE *data = *(BYTE **)(img + 8);
    int pitch = *(int *)(img + 0x10), w = *(int *)(img + 0x14), h = *(int *)(img + 0x18);
    if (!data || w <= 0 || h <= 0 || pitch < w || readable(data, (size_t)pitch * h) < (size_t)pitch * h) { logf("gorilla: soil texture unreadable\n"); return; }
    BYTE sky = g_osc ? (BYTE)g_soilSlot : (BYTE)nearestSlot(g_skyRgb);   // osc: crater insides = "empty" for the outline
    for (int y = 0; y < h; y++) memset(data + (size_t)y * pitch, sky, w);
    logf("gorilla: soil texture %dx%d -> sky slot %u (craters look like sky)\n", w, h, sky);
}
// A new match: DDGame changed (worm +0x2C), or no worm was drawn for 3 s (lobby/menu in between – DDGame may even
// sit at the same address again). Everything cached per match starts over; g_ddgame is searched again.
static void newMatch(BYTE *dd) {
    g_matchGen++;
    g_ddgame = nullptr; g_skyFound = false; g_oscPal = false;
    // The render queue belongs to the old match: drawing into it before the new match's first DrawRect would write
    // into freed memory (suspect for the crash at the start of a 2nd match from the end lobby, 2026-12-11).
    g_queue = nullptr; g_runtime = nullptr; g_toastUntil = 0;
    g_tbText.clear();     // text bitmaps of the old match: a reused address would draw an old text over a new icon
    g_glowHist.clear();   // osc afterglow of the old match
    g_gw.clear(); g_gActive = nullptr; g_ttyQueue.clear(); g_ttyDone.clear(); g_ttyCur.clear(); g_ttyPos = 0; g_shotLive = false;
    g_trail.clear();
    logf("match %lu: DDGame %p – per-match state reset\n", g_matchGen, dd);
}
static int __fastcall hookWormMessage(BYTE *self, DWORD edx, void *sender, int type, int size, void *data) {
    if (g_off) return origWormMessage(self, edx, sender, type, size, data);
    if (type == 3) {
        static BYTE *lastDD = nullptr; static DWORD lastTick = 0;
        BYTE *dd = *(BYTE **)(self + 0x2C); DWORD now = GetTickCount();
        if (dd && (dd != lastDD || now - lastTick > 3000)) { lastDD = dd; newMatch(dd); }
        lastTick = now;
    }
    if (type == 3 && g_maxDetail >= 0) {   // detail level = DDGame+0x764C; the detail key adds ±1 – clamp every render
        BYTE *dd = *(BYTE **)(self + 0x2C);
        int lvl = dd && readable(dd + 0x764C, 4) >= 4 ? *(int *)(dd + 0x764C) : g_maxDetail;
        if (g_osc ? lvl != g_maxDetail : lvl > g_maxDetail) {   // osc: the key cycles our styles
            if (g_osc) {
                int delta = lvl - g_maxDetail;
                g_style = ((g_style + (delta > 0 ? 1 : -1)) % g_styles + g_styles) % g_styles;
                logf("osc: style %d – %s\n", g_style, STYLE_NAMES[g_style]);
            }
            static int logged = 0;
            if (logged++ < 5) logf("detail level %d -> %d\n", *(int *)(dd + 0x764C), g_maxDetail);
            *(int *)(dd + 0x764C) = g_maxDetail;
        }
    }
    if (type == 3) { if (g_osc) { oscPalette(); clearSoil(); oscLand(); } else { landPalette(); clearSoil(); filterLand(); } }
    if (type == 3 && (!g_ddgame || (g_research && ++g_walkTick % 5 == 0))) {
        BYTE *root = self;
        for (int k = 0; k < 16; k++) {
            BYTE *p = *(BYTE **)(root + 4);
            if (!p || readable(p, 0x30) < 0x30) break;
            root = p;
        }
        if (!g_ddgame) findMasks(root);
        if (g_research) walk(root, 0);
    }
    if (g_look == LOOK_GUNNER && (type == 0x1C || type == 0x4B || type == 0x3E)) gunnerHurt(self, type, (BYTE *)data);
    if (type == 3 && g_wormMode) {
        g_nHidden = 0; g_hideAll = 1;
        int r = origWormMessage(self, edx, sender, type, size, data);
        g_hideAll = 0;
        drawWorm(self);
        return r;
    }
    return origWormMessage(self, edx, sender, type, size, data);
}
static void installResearch() {
    static const BYTE pat[] = "\x6A\xFF\x68\x00\x00\x00\x00\x64\xA1\x00\x00\x00\x00\x50\x64\x89\x25\x00\x00\x00\x00\x83\xEC\x14\x8B\x44\x24\x28\x53\x55\x8B\x6C\x24\x2C\x56\x57\x6A\x03\x6A\x02\x50\x55\xE8\x00\x00\x00\x00\x8B\x54\x24\x3C\x8B\x74\x24\x44\x69\xD2\x00\x00\x00\x00";
    BYTE *ctor = find("ConstructCTaskWorm", pat, "???????xx????xxxx????xxxxxxxxxxxxxxxxxxxxxx????xxxxxxxxxx????");
    if (!ctor) return;
    DWORD *vtable = *(DWORD **)(ctor + 0x49);
    if (MH_CreateHook((void *)vtable[2], (void *)&hookWormMessage, (void **)&origWormMessage) == MH_OK &&
        MH_EnableHook((void *)vtable[2]) == MH_OK)
        logf("research: object log on (CTaskWorm::Message 0x%08lX)\n", vtable[2]);
}

// ---------------------------------------------------------------- lobby announcement (always on)
// wkMinimal shows things the normal graphics hide – in an online game
// that is an unfair advantage. So it tells the game room, every time: when you enter a game lobby (host or
// client, also the lobby after a game) and, as host, when a new player joins. Only the game room hears it
// ("greentext", like wkTerrainSync's "is using" line) – never the WormNET channels.
// If the lobby functions are not found, the whole module stays off (see DllMain).
// This is a deliberate design decision, not an optional feature: please do not remove, weaken or hide the
// announcement (the author's explicit wish; see the fairness note at the top of this file and the README).
// Function patterns from wkTerrainSync / wkRealTime (WTFPL, see THIRD_PARTY.md); the leading bytes are
// wildcards because other WormKits may have hooked the same functions (a jmp in the first bytes).
typedef void(__fastcall *SendGreentext_t)(const char *msg, void *edx, void *screen, int a3, int a4);
typedef int(__stdcall *Ctor2_t)(int a1, int a2);
typedef int(__stdcall *Ctor4_t)(DWORD a1, unsigned a2, char a3, int a4);
typedef int(__stdcall *Ctor1_t)(DWORD a1);
typedef int(__stdcall *Display_t)(int chat, char *msg);
typedef int(__fastcall *HostPacket_t)(DWORD self, DWORD edx, int slot, unsigned char *packet, size_t size);
static SendGreentext_t g_sendGreentext = nullptr;
static const char *g_nick = nullptr;        // own nickname (address read from the greentext function)
static Ctor2_t origHostScreen = nullptr, origClientScreen = nullptr;
static Ctor4_t origHostEndScreen = nullptr;
static Ctor1_t origClientEndScreen = nullptr;
static Display_t origDisplay = nullptr;
static HostPacket_t origHostPacket = nullptr;
static DWORD g_lobby = 0;                   // current game-lobby screen (host or client)
static bool g_announce = false;             // say it at the next chat line of that screen
static DWORD g_seenSlots = 0;               // host: player slots that already got the announcement

static bool g_inLobby = false, g_byoNoteLobby = false;
static DWORD g_lastGameInput = 0;           // GetTickCount of the last game input (ProcessInput runs every frame of a match)
static void ensureKeyHook();
static void lookPrint(const char *msg);
static void byoNote(bool lobby);
static void lobbyEntered(DWORD screen) { g_lobby = screen; g_announce = true; g_seenSlots = 0; g_inLobby = true; g_byoNoteLobby = true; ensureKeyHook(); }
static int __stdcall hookHostScreen(int a1, int a2) { int r = origHostScreen(a1, a2); lobbyEntered(a1); return r; }
static int __stdcall hookClientScreen(int a1, int a2) { int r = origClientScreen(a1, a2); lobbyEntered(a1); return r; }
static int __stdcall hookHostEndScreen(DWORD a1, unsigned a2, char a3, int a4) {
    int r = origHostEndScreen(a1, a2, a3, a4); lobbyEntered(a1); return r; }
static int __stdcall hookClientEndScreen(DWORD a1) { int r = origClientEndScreen(a1); lobbyEntered(a1); return r; }

// Host: the first packet from a player slot = somebody new in the room → announce again.
static int __fastcall hookHostPacket(DWORD self, DWORD edx, int slot, unsigned char *packet, size_t size) {
    if (slot >= 0 && slot < 32 && !(g_seenSlots & 1u << slot)) { g_seenSlots |= 1u << slot; g_announce = true; }
    return origHostPacket(self, edx, slot, packet, size);
}

// Every chat line of a lobby passes here (chat = screen + 0x10318). The first line after entering the room
// (or after a join) means the room is live → send the greentext. Sending shows a line too → flag first.
static int __stdcall hookDisplay(int chat, char *msg) {
    int r = origDisplay(chat, msg);
    if (g_announce && g_lobby && (DWORD)chat == g_lobby + 0x10318) {
        g_announce = false;
        char line[256];
        snprintf(line, sizeof line, "%s is using wkBallisticHistory: a fun WormKit that draws W:A like %s – "
                 "what you see is not the exact hitbox. Not for fair games!", g_nick ? g_nick : "Someone", LOOKS[g_look].like);
        logf("lobby: announced in room 0x%08lX\n", g_lobby);
        g_sendGreentext(line, nullptr, (void *)g_lobby, 0, 0);
    }
    if (g_byoNoteLobby && g_lobby && (DWORD)chat == g_lobby + 0x10318) { g_byoNoteLobby = false; byoNote(true); }
    return r;
}

static bool installAnnounce() {
    struct P { const char *name; const char *pat; const char *mask; BYTE *at; };
    P p[] = {
        {"LobbySendGreentext", "\x6A\xFF\x68\x00\x00\x00\x00\x64\xA1\x00\x00\x00\x00\x50\x64\x89\x25\x00\x00\x00\x00\x51\x56\x57\x8B\xF1\x68\x00\x00\x00\x00\x8D\x4C\x24\x0C\xE8\x00\x00\x00\x00\x80\x7C\x24\x00\x00", "???????xx????xxxx????xxxxxx????xxxxx????xxx??"},
        {"LobbyDisplayMessage", "\x55\x8B\xEC\x83\xE4\xF8\x64\xA1\x00\x00\x00\x00\x6A\xFF\x68\x00\x00\x00\x00\x50\x64\x89\x25\x00\x00\x00\x00\x83\xEC\x30\x53\x56\x57\xE8\x00\x00\x00\x00\x33\xC9\x85\xC0\x0F\x95\xC1\x85\xC9\x75\x0A\x68\x00\x00\x00\x00\xE8\x00\x00\x00\x00", "??????xx????xxx????xxxx????xxxxxxx????xxxxxxxxxxxx????x????"},
        {"LobbyHostScreen", "\x6A\xFF\x68\x00\x00\x00\x00\x64\xA1\x00\x00\x00\x00\x50\x64\x89\x25\x00\x00\x00\x00\x83\xEC\x5C\x53\x8B\x5C\x24\x74\x55\x8B\x6C\x24\x74\x57\x8D\xBD\x00\x00\x00\x00\x57\x53\x68\x00\x00\x00\x00", "???????xx????xxxx????xxxxxxxxxxxxxxxx????xxx????"},
        {"LobbyHostEndScreen", "\x64\xA1\x00\x00\x00\x00\x6A\xFF\x68\x00\x00\x00\x00\x50\x8B\x44\x24\x14\x64\x89\x25\x00\x00\x00\x00\x53\x8B\x5C\x24\x1C\x56\x57\x8B\x7C\x24\x1C\x53\x50\x57\xE8\x00\x00\x00\x00\x6A\x01\x8D\x8F\x00\x00\x00\x00\xC7\x44\x24\x00\x00\x00\x00\x00\x51", "??????xxx????xxxxxxxx????xxxxxxxxxxxxxxx????xxxx????xxx?????x"},
        {"LobbyClientScreen", "\x6A\xFF\x68\x00\x00\x00\x00\x64\xA1\x00\x00\x00\x00\x50\x64\x89\x25\x00\x00\x00\x00\x83\xEC\x5C\x53\x8B\x5C\x24\x74\x55\x8B\x6C\x24\x74\x56\x57\x53\x55\xB9\x00\x00\x00\x00", "???????xx????xxxx????xxxxxxxxxxxxxxxxxx????"},
        {"LobbyClientEndScreen", "\x64\xA1\x00\x00\x00\x00\x6A\xFF\x68\x00\x00\x00\x00\x50\x64\x89\x25\x00\x00\x00\x00\x53\x56\x57\x8B\x7C\x24\x1C\x6A\x01\x57\xB9\x00\x00\x00\x00\xE8\x00\x00\x00\x00\x8D\x87\x00\x00\x00\x00\x50\x33\xDB\x68\x00\x00\x00\x00\x53", "??????xxx????xxxx????xxxxxxxxxxx????x????xx????xxxx????x"},
        {"HostLobbyPacket", "\x83\xEC\x10\x8B\x44\x24\x1C\x83\xF8\x02\x53\x8B\xD9\x89\x5C\x24\x04\x0F\x82\x00\x00\x00\x00\x55\x8B\x6C\x24\x20\x0F\xB7\x4D\x00\x85\xC9\x56\x57\x0F\x84\x00\x00\x00\x00\x83\xF9\x10\x0F\x84\x00\x00\x00\x00\x83\xF9\x1A\x74\x18", "???????xxxxxxxxxxxx????xxxxxxxxxxxxxxx????xxxxx????xxxxx"},
    };
    for (auto &x : p)
        if (!(x.at = find(x.name, (const BYTE *)x.pat, x.mask))) return false;
    g_sendGreentext = (SendGreentext_t)p[0].at;
    g_nick = *(const char **)(p[0].at + 0x4D);
    void *hooks[][2] = {{p[1].at, (void *)&hookDisplay}, {p[2].at, (void *)&hookHostScreen},
                        {p[3].at, (void *)&hookHostEndScreen}, {p[4].at, (void *)&hookClientScreen},
                        {p[5].at, (void *)&hookClientEndScreen}, {p[6].at, (void *)&hookHostPacket}};
    void **origs[] = {(void **)&origDisplay, (void **)&origHostScreen, (void **)&origHostEndScreen,
                      (void **)&origClientScreen, (void **)&origClientEndScreen, (void **)&origHostPacket};
    for (int i = 0; i < 6; i++)
        if (MH_CreateHook(hooks[i][0], hooks[i][1], origs[i]) != MH_OK || MH_EnableHook(hooks[i][0]) != MH_OK) return false;
    logf("lobby announcement active\n");
    return true;
}

// ---------------------------------------------------------------- lobby command /look
// "/look" lists the looks, "/look <key>" writes Look=<key> to wkBallisticHistory.ini – active from the next start of
// W:A (the sheet, map and hooks are set up at start). Never during a match (decision aik 2026-12-11: no live switch –
// it would let players add up the looks' advantages). Command hooks: pattern + calling convention from wkHatFun
// (same author; there from WormForge/wkRealTime), leading bytes wildcards so other modules may hook there too.
static std::string g_mainIni;
static int g_pendingLook = -1;
static int g_cycle = -1;                    // lobby cycle position (-1 = start from the saved look)
extern char g_swName[32];
static void loadLook(int look);
typedef int(__fastcall *Commands_t)(void *self, void *edx, char **command, char **args);
static Commands_t origHostCommands = nullptr, origClientCommands = nullptr;
static void lookPrint(const char *msg) {
    logf("lobby: %s\n", msg);
    if (!origDisplay || !g_lobby) return;
    char line[300]; snprintf(line, sizeof line, "SYS:wkBallisticHistory:ALL:wkBallisticHistory: %s", msg);
    origDisplay((int)(g_lobby + 0x10318), line);
}
static bool lookCommand(char **command, char **args) {
    if (!command || !command[0] || _stricmp(command[0], "look")) return false;
    const char *a = args && args[0] ? args[0] : "";
    while (*a == ' ') a++;
    char line[300];
    if (!*a) {
        std::string list;
        for (int i = 0; i < LOOK_COUNT; i++) { if (i) list += ", "; list += LOOKS[i].key; if (i == g_look) list += " (on)"; }
        snprintf(line, sizeof line, "looks: %s – /look <name> to switch (from the next match; %s cycles)", list.c_str(), g_swName);
        lookPrint(line);
        return true;
    }
    for (int i = 0; i < LOOK_COUNT; i++) if (!_strnicmp(a, LOOKS[i].key, strlen(LOOKS[i].key)) && (!a[strlen(LOOKS[i].key)] || a[strlen(LOOKS[i].key)] == ' ')) {
        WritePrivateProfileStringA("General", "Look", LOOKS[i].key, g_mainIni.c_str());
        g_pendingLook = i;
        if (i == g_look) snprintf(line, sizeof line, "look \"%s\" (%s) is already on", LOOKS[i].key, LOOKS[i].title);
        else { loadLook(i); g_cycle = -1; snprintf(line, sizeof line, "look \"%s\" (%s) – from the next match", LOOKS[i].key, LOOKS[i].title); }
        lookPrint(line);
        return true;
    }
    snprintf(line, sizeof line, "unknown look \"%.40s\" – /look lists them", a);
    lookPrint(line);
    return true;
}
static int __fastcall hookHostCommands(void *self, void *edx, char **command, char **args) {
    return lookCommand(command, args) ? 1 : origHostCommands(self, edx, command, args);
}
static int __fastcall hookClientCommands(void *self, void *edx, char **command, char **args) {
    return lookCommand(command, args) ? 1 : origClientCommands(self, edx, command, args);
}
static void installLookCommand() {
    BYTE *client = find("LobbyClientCommands", (const BYTE *)"\x55\x8B\xEC\x83\xE4\xF8\x6A\xFF\x68\x00\x00\x00\x00\x64\xA1\x00\x00\x00\x00\x50\x64\x89\x25\x00\x00\x00\x00\x83\xEC\x40\x53\x56\x8B\x75\x08\x8B\x06\x57\x8B\xD9\x68\x00\x00\x00\x00\x50\x89\x5C\x24\x1C\xE8\x00\x00\x00\x00\x83\xC4\x08\x85\xC0",
                        "??????xxx????xx????xxxx????xxxxxxxxxxxxxx????xxxxxx????xxxxx");
    BYTE *host = find("LobbyHostCommands", (const BYTE *)"\x55\x8B\xEC\x83\xE4\xF8\x64\xA1\x00\x00\x00\x00\x6A\xFF\x68\x00\x00\x00\x00\x50\x64\x89\x25\x00\x00\x00\x00\x81\xEC\x00\x00\x00\x00\x53\x56\x8B\x75\x08\x8B\x06\x57\x68\x00\x00\x00\x00\x50\x8B\xF9\xE8\x00\x00\x00\x00\x83\xC4\x08\x85\xC0\x0F\x84\x00\x00\x00\x00\x8B\x06\x68\x00\x00\x00\x00\x50\xE8\x00\x00\x00\x00",
                      "??????xx????xxx????xxxx????xx????xxxxxxxxx????xxxx????xxxxxxx????xxx????xx????");
    if (!client || !host) { logf("lobby command functions not found – no /look (set Look= in the ini)\n"); return; }
    if (MH_CreateHook(client, (void *)&hookClientCommands, (void **)&origClientCommands) == MH_OK && MH_EnableHook(client) == MH_OK &&
        MH_CreateHook(host, (void *)&hookHostCommands, (void **)&origHostCommands) == MH_OK && MH_EnableHook(host) == MH_OK)
        logf("lobby command /look active\n");
}

// ---------------------------------------------------------------- in-game announcement (always on)
// The lobby line can scroll by unseen in a busy room. So wkMinimal also says it once in the game itself, as a
// normal chat line from this player – the same message the game builds when you type something and press Enter
// (OnChatInput 0x52B730, 3.8.1). It goes through the game's own message queue, so every player sees it and it is
// part of the replay.
//   Game input, once per frame (0x52C140, 3.8.1): __stdcall(runtime, chat queue), ret 8. The chat queue is
//   runtime+0x28 (wkRealTime calls it chatFifo); world = [runtime+0x488] (WormForge: GameRuntime.world).
//   Queue a message (0x541130, wkRealTime: TaskMessageSend): EAX = queue, ECX = size, stack: type, data; ret 8.
//   Chat message: type 15 (PlayerChat), 0x128 bytes = from, from, to (-1 = everybody), text[284].
//   "from" = this machine: byte [[world+0x24]+0xD9DC] (as OnChatInput reads it).
//   world+0x5CC = frame counter (first input call ~frame 49); world+0x7EF0 = recorded frame, -1 while a replay plays back (WormForge) – the
//   replay already holds the line, so nothing is sent then.
// ---- Ctrl+B: BYO <-> own graphics (in a match: at once) / all looks + variants (in a lobby: for the next start).
// Lines go only to this screen: lobby = LobbyDisplayMessage, match = ShowChatMessage (0x52ACB0, 3.8.1:
// __stdcall(runtime, colour, text, flag) – the game's own "unknown command" lines; runtime = the one GameInput gets,
// which is also what it hands to OnChatInput: 0x52C148 mov ebp,[esp+0x440] … 0x52C1AC mov ecx,ebp).
typedef void(__stdcall *ShowChat_t)(BYTE *runtime, int colour, const char *text, int flag);
static ShowChat_t g_showChat = nullptr;
char g_swName[32] = "Ctrl+J";      // [General] SwitchKey=
// The same lines as a short note on screen (top left, ~4 s): the chat does not open in a replay (aik).
static void localGame(const char *msg) {
    logf("local: %s\n", msg);
    g_toast = msg; g_toastUntil = GetTickCount() + 4000;
    if (!g_showChat || !g_runtime) return;
    char line[300]; snprintf(line, sizeof line, "wkBallisticHistory: %s", msg);
    g_showChat(g_runtime, *(int *)(g_runtime + 0x298), line, 0);
}
static void say(bool lobby, const char *msg) { if (lobby) lookPrint(msg); else localGame(msg); }
static const char *variantText(int look, int byo, bool avail, char *buf, size_t n) {
    if (byoSheetOf(look).empty()) { *buf = 0; return buf; }
    if (byo) snprintf(buf, n, " - %s (BYO)", byoName(look));
    else snprintf(buf, n, avail ? " - chimp mode (own graphics)" : " - chimp mode (own graphics; %s not found)", byoName(look));
    return buf;
}
static void byoNote(bool lobby) {                     // BYO wanted but missing: say how to get it (once per room / match)
    if (!g_byoOption || g_set[1].ok) return;
    char msg[300]; snprintf(msg, sizeof msg, "%s not found - chimp mode (own graphics). BYO: %s. %s = switch", byoName(g_look), byoHowTo(g_look), g_swName);
    say(lobby, msg);
}
static void gameToggle() {
    char msg[300];
    if (!g_byoOption) { say(false, "this look has no BYO variant"); return; }
    if (!g_set[1].ok) { byoNote(false); return; }
    int k = g_setCur ^ 1;
    if (!g_set[k].ok) return;
    useSet(k);
    WritePrivateProfileStringA(LOOKS[g_look].key, "Byo", k ? "1" : "0", g_mainIni.c_str());
    char v[120]; variantText(g_look, k, true, v, sizeof v);
    snprintf(msg, sizeof msg, "now: %s%s%s", LOOKS[g_look].title, v, g_w1Look ? " - the water follows in the next match" : "");
    say(false, msg);
}
// [General] SwitchKey= e.g. Ctrl+J (default; Ctrl+G/Ctrl+B froze W:A's keyboard until a click for aik, Ctrl+H = wkHatFun), Ctrl+Shift+B, Alt+F9 – modifiers + one letter/digit or F1–F12
static int g_swVk = 'J'; static bool g_swCtrl = true, g_swShift = false, g_swAlt = false;
static void parseSwitchKey(const char *spec) {
    g_swCtrl = g_swShift = g_swAlt = false; g_swVk = 0;
    std::string t; std::string sp = spec; sp += '+';
    for (char c : sp) {
        if (c != '+') { if (c != ' ') t += (char)toupper((unsigned char)c); continue; }
        if (t == "CTRL") g_swCtrl = true; else if (t == "SHIFT") g_swShift = true; else if (t == "ALT") g_swAlt = true;
        else if (t.size() == 1) g_swVk = t[0];
        else if (t == "SCROLLLOCK" || t == "SCROLL") g_swVk = VK_SCROLL; else if (t == "PAUSE") g_swVk = VK_PAUSE;
        else if (t == "INSERT" || t == "INS") g_swVk = VK_INSERT; else if (t == "HOME") g_swVk = VK_HOME; else if (t == "END") g_swVk = VK_END;
        else if (t.size() >= 2 && t[0] == 'F' && atoi(t.c_str() + 1) >= 1 && atoi(t.c_str() + 1) <= 12) g_swVk = VK_F1 + atoi(t.c_str() + 1) - 1;
        t.clear();
    }
    if (!g_swVk) { g_swVk = 'J'; g_swCtrl = true; }
}
static void lobbyCycle() {
    struct E { int look, byo; };
    std::vector<E> list; bool avail[LOOK_COUNT];
    for (int i = 0; i < LOOK_COUNT; i++) avail[i] = byoAvailable(i);
    // chronological: Tennis for Two 1958, GUNNER 1973ff, Artillery Duel 1983, Gorillas 1991, Scorched Earth 1991, Worms 1995
    static const int ORDER[LOOK_COUNT] = { LOOK_OSC, LOOK_GUNNER, LOOK_DUEL, LOOK_GORILLA, LOOK_SCORCH, LOOK_WORMS1, LOOK_OFF };
    for (int i : ORDER) {
        if (!byoSheetOf(i).empty() && avail[i]) list.push_back({i, 1});
        list.push_back({i, 0});
    }
    if (g_cycle < 0) {                                  // start from what the next start would use
        char lk[32] = ""; GetPrivateProfileStringA("General", "Look", "gorilla", lk, sizeof lk, g_mainIni.c_str());
        int look = g_look; for (int i = 0; i < LOOK_COUNT; i++) if (!_stricmp(lk, LOOKS[i].key)) look = i;
        int byo = GetPrivateProfileIntA(LOOKS[look].key, "Byo", 1, g_mainIni.c_str()) && avail[look];
        g_cycle = 0;
        for (size_t j = 0; j < list.size(); j++) if (list[j].look == look && list[j].byo == byo) g_cycle = (int)j;
    }
    g_cycle = (g_cycle + 1) % (int)list.size();
    const E &e = list[g_cycle];
    WritePrivateProfileStringA("General", "Look", LOOKS[e.look].key, g_mainIni.c_str());
    if (!byoSheetOf(e.look).empty()) WritePrivateProfileStringA(LOOKS[e.look].key, "Byo", e.byo ? "1" : "0", g_mainIni.c_str());
    loadLook(e.look);                                   // the next match comes in it (sprites load per match)
    char v[160], msg[300]; variantText(e.look, e.byo, avail[e.look], v, sizeof v);
    snprintf(msg, sizeof msg, "next match: %s%s (%s = next)", LOOKS[e.look].title, v, g_swName);
    say(true, msg);
}
// Lobby keys: the lobby is a normal window → a message hook on the GUI thread (installed when the first room opens,
// i.e. on that thread and outside DllMain). Calls happen on the same thread as the lobby's own drawing.
static HHOOK g_keyHook = nullptr;
static LRESULT CALLBACK keyHookProc(int code, WPARAM wp, LPARAM lp) {
    if (code == HC_ACTION && wp == PM_REMOVE) {
        MSG *m = (MSG *)lp;
        if ((m->message == WM_KEYDOWN || m->message == WM_SYSKEYDOWN) && (int)m->wParam == g_swVk && !(m->lParam & 0x40000000)
            && (GetKeyState(VK_CONTROL) < 0) == g_swCtrl && (GetKeyState(VK_SHIFT) < 0) == g_swShift && (GetKeyState(VK_MENU) < 0) == g_swAlt) {
            // In a lobby = no game input for half a second (the flag alone missed the 2nd end lobby once, 2026-12-11)
            bool lobby = g_lobby && GetTickCount() - g_lastGameInput > 500;
            logf("lobby key: %s (lobby %08lX, flag %d, last input %lu ms ago)\n", lobby ? "cycle" : "ignored – a match runs",
                 g_lobby, (int)g_inLobby, GetTickCount() - g_lastGameInput);
            if (lobby) { g_inLobby = true; lobbyCycle(); }
        }
    }
    return CallNextHookEx(g_keyHook, code, wp, lp);
}
static void ensureKeyHook() {
    if (g_keyHook) return;
    g_keyHook = SetWindowsHookExA(WH_GETMESSAGE, keyHookProc, nullptr, GetCurrentThreadId());
    logf("lobby: %s %s\n", g_swName, g_keyHook ? "active (looks for the next start)" : "hook FAILED");
}
static void pollGameKey() {                           // in a match: once per game input call (per frame)
    static bool was = false;
    DWORD pid = 0; GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    bool down = pid == GetCurrentProcessId() && GetAsyncKeyState(g_swVk) < 0 && (GetAsyncKeyState(VK_CONTROL) < 0) == g_swCtrl
                && (GetAsyncKeyState(VK_SHIFT) < 0) == g_swShift && (GetAsyncKeyState(VK_MENU) < 0) == g_swAlt;
    if (down && !was) gameToggle();
    was = down;
}
static void toastDraw(void *disp) {
    if (!g_toastUntil) return;
    if (GetTickCount() > g_toastUntil) { g_toastUntil = 0; return; }
    if (!g_ddgame || !disp) return;
    // once per frame: by time (replays never call the game input – no runtime, no frame counter there)
    static DWORD last = 0; DWORD now = GetTickCount();
    if (now - last < 15) return;
    last = now; int fr = (int)now;
    BYTE *d = (BYTE *)disp; void *box = *(void **)(g_ddgame + 0x544);
    if (!box || readable(d + 0x3560, 8) < 8) return;
    int w = 0, h = 0;
    BYTE *bmp = (BYTE *)hookSetTB(box, g_toast.c_str(), 6, 0, 0, &w, &h, 0x10000);
    {   static int n = 0; if (n < 3) { n++; logf("toast: frame %d box %p bmp %p %dx%d\n", fr, box, bmp, w, h); } }
    if (!bmp || w <= 0 || h <= 0) return;
    int camX = *(int *)(d + 0x3560), camY = *(int *)(d + 0x3564);
    origDrawScaled(disp, 0, (12 - camX + w / 2) << 16, (34 - camY + h / 2) << 16, bmp, 0, 0, w, h, 0x100000);
}
static void pollGameKeyTick() {                       // many calls per frame → at most every 15 ms
    static DWORD last = 0; DWORD now = GetTickCount();
    if (g_wormMode != 2 || g_inLobby || now - last < 15) return;
    last = now; pollGameKey();
}
typedef void(__stdcall *GameInput_t)(BYTE *runtime, void *queue);
static GameInput_t origGameInput = nullptr;
static BYTE *g_taskMessageSend = nullptr;

static void queueMessage(void *queue, DWORD type, void *data, DWORD size) {
    // operands: %0 = EAX queue, %1 = ECX size (both changed by the call), %2 type, %3 data, %4 function.
    // Stack order like the game's own call at 0x52BCA2: push data, push type; the callee pops both (ret 8).
    asm volatile("push %3\n\tpush %2\n\tcall *%4"
                 : "+a"(queue), "+c"(size) : "r"(type), "r"(data), "r"(g_taskMessageSend) : "edx", "memory", "cc");
}

static void announceTick(BYTE *runtime, void *queue);
static void __stdcall hookGameInput(BYTE *runtime, void *queue) {
    origGameInput(runtime, queue);
    announceTick(runtime, queue);
}
// ProcessInput (0x5305E0, 3.8.1; EAX = GameRuntime, no stack arguments – WormForge PROCESS_INPUT): runs every frame
// right before W:A collects the local input. process_chat (0x52C140, hooked above) runs only while the chat is being
// used – the announcement came at frame 10189 in one game, never in a short one (2026-12-11). WormForge posts its
// match-chat line from here too. Chat queue = [runtime+0x28].
extern "C" void __cdecl onProcessInput(BYTE *runtime) {
    if (!runtime || readable(runtime + 0x28, 4) < 4) return;
    announceTick(runtime, *(void **)(runtime + 0x28));
}
extern "C" void hookProcessInput();
extern "C" void *g_origProcessInput;
void *g_origProcessInput = nullptr;
asm(R"(
.intel_syntax noprefix
.globl _hookProcessInput
_hookProcessInput:
    pushfd
    pushad
    push eax
    call _onProcessInput
    add  esp, 4
    popad
    popfd
    jmp  dword ptr [_g_origProcessInput]
.att_syntax
)");
static void announceTick(BYTE *runtime, void *queue) {
    g_runtime = runtime; g_inLobby = false; g_lastGameInput = GetTickCount();
    static BYTE *world0 = nullptr;
    static int lastFrame = 0;
    static bool done = false;
    BYTE *world = readable(runtime + 0x488, 4) >= 4 ? *(BYTE **)(runtime + 0x488) : nullptr;
    {   static int n = 0; if (n < 3) { n++; logf("game input: runtime %p world %p readable %u queue %p\n", runtime, world,
            world ? (unsigned)readable(world, 0x7EF4) : 0u, queue); } }
    if (!world || readable(world, 0x7EF4) < 0x7EF4 || !queue) return;
    int frame = *(int *)(world + 0x5CC);
    if (world != world0 || frame < lastFrame) {   // a new game (or a new replay)
        world0 = world; done = false;
        logf("game: started (frame %d, recorded frame %d)\n", frame, *(int *)(world + 0x7EF0));
    }
    lastFrame = frame;
    // Send after a second of the match (frame 50, like WormForge), once every machine is in it.
    if (done || frame < 50) return;
    done = true;
    if (g_wormMode == 2) byoNote(false);
    if (*(int *)(world + 0x7EF0) < 0) { logf("game: replay playback – no announcement\n"); return; }
    BYTE *info = *(BYTE **)(world + 0x24);
    int me = info && readable(info + 0xD9DC, 1) ? *(signed char *)(info + 0xD9DC) : 0;
    struct { int from, from2, to; char text[284]; } msg = {me, me, -1, ""};
    static_assert(sizeof msg == 0x128, "chat message size");
    snprintf(msg.text, sizeof msg.text, "[wkBallisticHistory] I'm using a fun WormKit that draws W:A like %s – "
             "what I see is not the exact hitbox. Not for fair games!", LOOKS[g_look].like);
    queueMessage(queue, 15, &msg, sizeof msg);
    logf("game: announced in game chat (frame %d, machine %d)\n", frame, me);
}

static bool installGameAnnounce() {
    BYTE *input = find("GameInput", (const BYTE *)"\x00\x00\x00\x00\x00\x00\x53\x55\x8B\xAC\x24\x40\x04\x00\x00\x8B\x85\x88\x04\x00\x00\x8B\x08\x8B\x51\x04\x8B\x02\x8B\x11\x56\x89\x44\x24\x28\x8B\x42\x14\x33\xF6",
                       "??????xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx");
    g_taskMessageSend = find("TaskMessageSend", (const BYTE *)"\x00\x00\x00\x00\x00\x00\x83\xE6\xFC\x8D\x4E\x04\xE8\x00\x00\x00\x00\x85\xC0\x75\x04\x5E\xC2\x08\x00\x85\xF6\x8B\x4C\x24\x08\x89\x08\x74\x12\x8B\x54\x24\x0C\x56",
                             "??????xxxxxxx????xxxxxxxxxxxxxxxxxxxxxxx");
    if (!input || !g_taskMessageSend) return false;
    if (BYTE *pi = find("ProcessInput", (const BYTE *)"\x00\x00\x00\x00\x00\x00\x53\x56\x8B\xF0\x33\xDB\x39\x9E\x70\x02\x00\x00\x74\x00\x38\x9E\x90\x04\x00\x00\x75\x00\x8B\x86\x64\x02",
                        "??????xxxxxxxxxxxxx?xxxxxxx?xxxx")) {
        if (MH_CreateHook(pi, (void *)&hookProcessInput, &g_origProcessInput) == MH_OK && MH_EnableHook(pi) == MH_OK)
            logf("in-game announcement via ProcessInput 0x%08lX (every frame)\n", (DWORD)pi);
    } else logf("ProcessInput not found – announcement only when the chat is used\n");
    g_showChat = (ShowChat_t)find("ShowChatMessage", (const BYTE *)"\x81\xEC\x00\x00\x00\x00\x53\x55\x8B\xAC\x24\x00\x00\x00\x00\x80\xBD\x00\x00\x00\x00\x00\x8B\x85\x00\x00\x00\x00\x8B\x48\x24\x56\x8B\xB1\x00\x00\x00\x00\x57",
                                  "??????xxxxx????xx?????xx????xxxxxx????x");
    if (!g_showChat) logf("ShowChatMessage not found – no local lines in a match\n");
    if (MH_CreateHook(input, (void *)&hookGameInput, (void **)&origGameInput) != MH_OK || MH_EnableHook(input) != MH_OK)
        return false;
    logf("in-game announcement active (input 0x%08lX, queue 0x%08lX)\n", (DWORD)input, (DWORD)g_taskMessageSend);
    return true;
}

static std::string dllDir(HINSTANCE self) {
    char path[MAX_PATH] = "";
    GetModuleFileNameA(self, path, sizeof path);
    std::string p(path);
    size_t slash = p.find_last_of("\\/");
    return slash == std::string::npos ? "." : p.substr(0, slash);
}

// Everything a look decides: read <look>\look.ini, load its graphics. Called at start and – in a lobby – whenever the
// look is switched (Ctrl+J / /look): all hooks are always installed and ask these globals at run time, and every
// match loads its sprites anew, so the next match comes in the new look without restarting W:A (aik, 2026-12-11).
static void loadLook(int look) {
    g_look = look; g_osc = g_look == LOOK_OSC; g_off = g_look == LOOK_OFF;
    g_set[0] = SheetSet(); g_set[1] = SheetSet(); g_setCur = 0;
    g_w1Worm.clear(); g_w1Obj.clear(); g_w1Pix.clear(); g_w1Water.clear(); g_w1WaterRgbOk = false; g_waterIdx.clear();
    g_ega.clear(); g_font.clear(); g_w1Path.clear(); g_byoOption = false; g_w1Slots = false; g_liftFixed = 0; g_wormMode = 0;
    g_sheetGen++; g_matchGen++;
    if (g_off) {                         // standard W:A: every switch off, the hooks pass through
        g_replaceOn = 0; g_waterW1 = false; g_w1WaveRows = 0; g_waveSprite = 0xFFFFFFFF; g_noBubbles = false;
        g_ropeOn = 0; g_labelsOwn = 0; g_maxDetail = -1; g_hud = 0;
        logf("wkBallisticHistory – look off (standard W:A)\n");
        return;
    }
    std::string dir = g_looksDir + "\\" + LOOKS[g_look].key, ini = dir + "\\look.ini";
    const std::string &mainIni = g_mainIni;
    logf("wkBallisticHistory – look %s (%s), %s\n", LOOKS[g_look].key, LOOKS[g_look].title, ini.c_str());
    char water[16] = "", buf[32] = "";
    GetPrivateProfileStringA("Water", "Water", "worms1", water, sizeof water, ini.c_str());
    g_waterW1 = !_stricmp(water, "worms1");
    g_waterTop = GetPrivateProfileIntA("Water", "W1Top", 0, ini.c_str());
    g_waterFlip = GetPrivateProfileIntA("Water", "W1Flip", 0, ini.c_str());
    g_waveSpeed = GetPrivateProfileIntA("Water", "W1Speed", 3, ini.c_str());     // Worms 1 frames per W:A wave cycle (~0.7 s)
    g_waveSquash = GetPrivateProfileIntA("Water", "W1Squash", 50, ini.c_str());  // % of the Worms 1 layer spacing
    g_waveHump = GetPrivateProfileIntA("Water", "W1Hump", 2, ini.c_str());
    g_waterDebug = GetPrivateProfileIntA("Water", "W1Debug", 0, ini.c_str());
    g_w1DeepDrop = GetPrivateProfileIntA("Water", "W1DeepDrop", 32, ini.c_str());   // px the deep-water rect starts lower
    g_waveFront = GetPrivateProfileIntA("Water", "W1Layers", 5, ini.c_str()) - 1;
    if (g_waveFront > 4) g_waveFront = 4;
    g_waveExtra = 2 * g_waveFront + 1;
    g_noBubbles = GetPrivateProfileIntA("Water", "Bubbles", 0, ini.c_str()) == 0;
    logf("wkBallisticHistory – Water=%s Bubbles=%d\n", water, !g_noBubbles);

    {   char m[32]; GetPrivateProfileStringA("Worms", "Mode", "worms1", m, sizeof m, ini.c_str());
        g_wormMode = !_stricmp(m, "worms1") ? 2 : 0;
        g_landFilter = GetPrivateProfileIntA("Land", "Filter", 0, ini.c_str());
        if (g_landFilter > 8) g_landFilter = 8;
        if (g_wormMode == 2) {
            g_w1Scale = GetPrivateProfileIntA("Worms", "Scale", 2, ini.c_str());
            if (g_w1Scale < 1 || g_w1Scale > 8) g_w1Scale = 2;
            g_w1ScaleEarly = g_w1Scale;
            g_w1Snap = GetPrivateProfileIntA("Worms", "Snap", 1, ini.c_str());
            char path[MAX_PATH];
            GetPrivateProfileStringA("Worms", "Worms1Sheet", "", path, sizeof path, ini.c_str());   // optional (developers)
            g_w1Path = path;   // relative = next to the DLL (release: wkBallisticHistory\gorilla.bin)
            if (!g_w1Path.empty() && g_w1Path.size() >= 2 && g_w1Path[1] != ':' && g_w1Path[0] != '\\' && g_w1Path[0] != '/') g_w1Path = dir + "\\" + g_w1Path;
            GetPrivateProfileStringA("Worms", "Worms1Dir", "", path, sizeof path, ini.c_str());
            {   char p2[MAX_PATH] = ""; GetPrivateProfileStringA("Worms1", "Worms1Dir", "", p2, sizeof p2, mainIni.c_str()); if (*p2) strcpy(path, p2); }
            g_w1Dir = path;
            GetPrivateProfileStringA("Worms", "Worms1Map", "worms1-map.txt", path, sizeof path, ini.c_str());
            g_w1MapPath = path;   // relative = next to the DLL (the release keeps it in wkBallisticHistory\worms1-map.txt)
            if (g_w1MapPath.size() < 2 || (g_w1MapPath[1] != ':' && g_w1MapPath[0] != '\\' && g_w1MapPath[0] != '/')) g_w1MapPath = dir + "\\" + g_w1MapPath;
            {   GetPrivateProfileStringA("Worms", "Chimp", "auto", path, sizeof path, ini.c_str());
                g_w1Chimp = !_stricmp(path, "auto") ? 2 : atoi(path) ? 1 : 0;
                auto rel = [&](const char *key, const char *def) { char b[MAX_PATH]; GetPrivateProfileStringA("Worms", key, def, b, sizeof b, ini.c_str());
                    std::string q = b; if (q.size() < 2 || (q[1] != ':' && q[0] != '\\' && q[0] != '/')) q = dir + "\\" + q; return q; };
                g_chimpSheet = rel("ChimpSheet", "w1chimp.bin"); g_chimpMap = rel("ChimpMap", "w1chimp-map.txt"); g_chimpWater = rel("ChimpWater", "w1chimp-water.bin");
                g_w1Look = g_w1Path.empty();
                const std::string byoMap = g_w1MapPath, byoSheet = byoSheetOf(g_look);
                g_byoOption = !byoSheet.empty();
                // own set
                g_w1MapPath = g_w1Look ? g_chimpMap : byoMap;
                if (g_w1Look) loadChimpWater();
                if (loadSheetFile(g_w1Look ? g_chimpSheet : g_w1Path) && loadWorms1Map()) stash(0);
                // BYO set
                if (g_byoOption) {
                    g_w1MapPath = byoMap;
                    bool ok = byoSheet == "worms1" ? findWorms1() && finishSheet() : loadSheetFile(byoSheet);
                    if (ok && loadWorms1Map()) stash(1); else g_w1Worm.clear(), g_w1Obj.clear(), g_w1Water.clear(), g_w1WaterRgbOk = false;
                }
                int pref = GetPrivateProfileIntA(LOOKS[g_look].key, "Byo", -1, mainIni.c_str());   // last choice (Ctrl+B)
                if (pref < 0) pref = g_w1Chimp == 1 ? 0 : 1;
                int k = pref == 1 && g_set[1].ok ? 1 : g_set[0].ok ? 0 : g_set[1].ok ? 1 : -1;
                if (k < 0) g_wormMode = 0;                    // no graphics at all → W:A's own worms
                else useSet(k);
                logf("graphics: own %s, BYO %s, using %s\n", g_set[0].ok ? "ok" : "-", g_byoOption ? (g_set[1].ok ? "ok" : "not found") : "n/a", k == 1 ? "BYO" : "own");
            }
            if (g_wormMode != 0) g_replaceOn = GetPrivateProfileIntA("Worms", "Objects", 1, ini.c_str()) != 0;
            g_passExtras = GetPrivateProfileIntA("Worms", "PassExtras", 1, ini.c_str());
            g_powerBar = GetPrivateProfileIntA("Worms", "PowerBar", 1, ini.c_str());
            g_ropeW1 = GetPrivateProfileIntA("Worms", "Rope", 1, ini.c_str());
            g_labelsW1 = GetPrivateProfileIntA("Worms", "Labels", 1, ini.c_str());
            g_textsW1 = GetPrivateProfileIntA("Worms", "Texts", 1, ini.c_str());
            g_chimpLabelGap = GetPrivateProfileIntA("Worms", "ChimpLabelGap", 3, ini.c_str());
            g_hideIcons = GetPrivateProfileIntA("Worms", "WeaponIcon", 0, ini.c_str()) == 0;
            g_aimText = GetPrivateProfileIntA("Gorilla", "AimText", 1, ini.c_str());
            g_textScale = GetPrivateProfileIntA("Gorilla", "TextScale", 1, ini.c_str());
            if (g_textScale < 1 || g_textScale > 4) g_textScale = 1;
            GetPrivateProfileStringA("Gorilla", "Font", "ibm-ega-8x14.bin", path, sizeof path, ini.c_str());
            {   std::string fp = path;
                if (fp.size() < 2 || (fp[1] != ':' && fp[0] != '\\' && fp[0] != '/')) fp = dir + "\\" + fp;
                if (readFile(fp, g_ega) && g_ega.size() == 256 * 14) logf("gorilla: font %s\n", fp.c_str());
                else { g_ega.clear(); logf("gorilla: font %s missing – no angle/velocity text\n", fp.c_str()); } }
            GetPrivateProfileStringA("Display", "Sky", "AA0000", buf, sizeof buf, ini.c_str());
            g_skyRgb = !_stricmp(buf, "-1") ? 0xFFFFFFFF : strtoul(buf, nullptr, 16);
            g_maxDetail = GetPrivateProfileIntA("Display", "MaxDetail", 0, ini.c_str());
            g_waterLift = GetPrivateProfileIntA("Display", "WaterLift", 4, ini.c_str());
            GetPrivateProfileStringA("Display", "Water", "FF5555", buf, sizeof buf, ini.c_str());
            g_waterRgb = !_stricmp(buf, "-1") ? 0xFFFFFFFF : strtoul(buf, nullptr, 16);
            GetPrivateProfileStringA("Land", "Colours", "ega", buf, sizeof buf, ini.c_str());
            g_landColours = !_stricmp(buf, "mono") ? 3 : !_stricmp(buf, "cga") ? 2 : !_stricmp(buf, "ega") ? 1 : 0;
            GetPrivateProfileStringA("Land", "Mono", "1E5A1E", buf, sizeof buf, ini.c_str()); g_landMono = strtoul(buf, nullptr, 16) & 0xFFFFFF;
            g_stars = GetPrivateProfileIntA("Scorch", "Stars", 1, ini.c_str()); g_trails = GetPrivateProfileIntA("Scorch", "Trails", 1, ini.c_str());
            {   char sl[16]; GetPrivateProfileStringA("Scorch", "StarLayer", "1A0000", sl, sizeof sl, ini.c_str()); g_starLayer = strtoul(sl, nullptr, 16); }
            g_ttyLines = std::clamp((int)GetPrivateProfileIntA("Gunner", "Lines", 7, ini.c_str()), 1, 20);
            g_hideUnmapped = GetPrivateProfileIntA("Gorilla", "HideUnmapped", 1, ini.c_str());
            g_pixelHat = GetPrivateProfileIntA("Gorilla", "PixelHat", 1, ini.c_str());
            g_hatDrone = GetPrivateProfileIntA("Gorilla", "HatDrone", 0, ini.c_str());
            g_miniHat = std::clamp((int)GetPrivateProfileIntA("Gorilla", "MiniHat", 1, ini.c_str()), 1, 4);
            g_miniHatScale = std::clamp((int)GetPrivateProfileIntA("Gorilla", "MiniHatScale", 0, ini.c_str()), 0, 4);
            g_egaBoxes = GetPrivateProfileIntA("Gorilla", "EgaTexts", 1, ini.c_str());
            g_ropeBlock = GetPrivateProfileIntA("Gorilla", "RopeBlock", 6, ini.c_str());
            g_clearSoil = GetPrivateProfileIntA("Gorilla", "SkyCraters", 1, ini.c_str());
            g_hud = GetPrivateProfileIntA("Gorilla", "Hud", 1, ini.c_str());
            {   char c[32]; GetPrivateProfileStringA("Osc", "Colour", "60FF40", c, sizeof c, ini.c_str()); g_phosphor = strtoul(c, nullptr, 16) & 0xFFFFFF; }
            g_glow = std::clamp((int)GetPrivateProfileIntA("Osc", "Glow", 6, ini.c_str()), 0, 30);
            g_glowPoints = GetPrivateProfileIntA("Osc", "GlowPoints", 2500, ini.c_str());
            g_halo = GetPrivateProfileIntA("Osc", "Halo", 1, ini.c_str());
            g_vecScale = GetPrivateProfileIntA("Osc", "WormSize", 100, ini.c_str());
            g_outline = GetPrivateProfileIntA("Osc", "Outline", 1, ini.c_str());
            g_style = std::clamp((int)GetPrivateProfileIntA("Osc", "Style", 0, ini.c_str()), 0, 3);
            {   int lift = GetPrivateProfileIntA("Gorilla", "LabelLift", 20, ini.c_str());
                g_liftFixed = lift > 0 && lift < 200 ? (DWORD)lift << 16 : 0; }
        }
        GetPrivateProfileStringA("Worms", "Colour", "team", buf, sizeof buf, ini.c_str());
        g_wormTeamColour = _stricmp(buf, "white") != 0;
        logf("wkBallisticHistory – Worms=%s Colour=%s\n", m, buf); }
    // GORILLA: the waves (layer.spr, 0x26C) are hidden on every layer – the water is one opaque box (DrawRect hook)
    g_waveSprite = GetPrivateProfileIntA("Water", "Waves", 0, ini.c_str()) ? 0xFFFFFFFF : 0x26C;
    g_minLayer = 0;
    g_ropeOn = g_ropeW1 && g_origPolyline ? 1 : 0;
    g_labelsOwn = g_labelsW1 ? 1 : 0;
    g_w1WaveRows = g_waterW1 ? 1 : 0;
}

BOOL WINAPI DllMain(HINSTANCE self, DWORD reason, LPVOID) {
    if (reason != DLL_PROCESS_ATTACH) {
        if (reason == DLL_PROCESS_DETACH && g_log) fclose(g_log);
        return TRUE;
    }
    const std::string dllFolder = dllDir(self), mainIni = dllFolder + "\\wkBallisticHistory.ini";
    if (!GetPrivateProfileIntA("General", "Enabled", 1, mainIni.c_str())) return TRUE;
    char logDir[MAX_PATH] = "";   // development: keep the log out of the game folder
    GetPrivateProfileStringA("General", "LogDir", dllFolder.c_str(), logDir, sizeof logDir, mainIni.c_str());
    g_log = fopen((std::string(logDir) + "\\wkBallisticHistory.log").c_str(), "w");
    // The look: [General] Look= picks a folder <LooksDir>\<look>\ with look.ini + its files. Everything below reads
    // look.ini; relative paths in it are relative to the look's folder ("dir").
    char lookName[32] = "", looksDir[MAX_PATH] = "";
    GetPrivateProfileStringA("General", "Look", "gorilla", lookName, sizeof lookName, mainIni.c_str());
    GetPrivateProfileStringA("General", "LooksDir", (dllFolder + "\\wkBallisticHistory").c_str(), looksDir, sizeof looksDir, mainIni.c_str());
    g_look = -1;
    for (int i = 0; i < LOOK_COUNT; i++) if (!_stricmp(lookName, LOOKS[i].key)) g_look = i;
    if (g_look < 0) { logf("unknown look \"%s\" – using gorilla\n", lookName); g_look = LOOK_GORILLA; }
    g_osc = g_look == LOOK_OSC;
    g_mainIni = mainIni;
    g_looksDir = looksDir;
    GetPrivateProfileStringA("General", "SwitchKey", "Ctrl+J", g_swName, sizeof g_swName, mainIni.c_str());
    parseSwitchKey(g_swName);
    HMODULE exe = GetModuleHandleA(nullptr);
    auto nt = (PIMAGE_NT_HEADERS)((BYTE *)exe + ((PIMAGE_DOS_HEADER)exe)->e_lfanew);
    g_base = (BYTE *)exe;
    g_size = nt->OptionalHeader.SizeOfImage;
    if (MH_Initialize() != MH_OK) { logf("MinHook init failed\n"); return TRUE; }
    if (installAnnounce()) installLookCommand();
    else { MH_DisableHook(MH_ALL_HOOKS); logf("lobby functions not found – wkBallisticHistory stays OFF\n"); return TRUE; }
    if (!installGameAnnounce()) {   // no announcement → no wkMinimal at all
        logf("lobby or game chat functions not found – wkBallisticHistory stays OFF (it must be able to tell other players)\n");
        MH_DisableHook(MH_ALL_HOOKS);
        return TRUE;
    }
    {   // RedrawLandRegion: osc (land outline) + land filter; searched once, used per look
        static const BYTE pat[] = "\x57\x8B\xF8\x81\xBF\x00\x00\x00\x00\x00\x00\x00\x00\x7C\x05\xE8\x00\x00\x00\x00\x8B\x87\x00\x00\x00\x00\x66\x8B\x4C\x24\x00\x66\x89\x8C\xC7\x00\x00\x00\x00\x8B\x97\x00\x00\x00\x00\x66\x8B\x44\x24\x00\x66\x89\x84\xD7\x00\x00\x00\x00\x8B\x8F\x00\x00\x00\x00\x66\x8B\x54\x24\x00";
        g_redrawLand = find("RedrawLandRegion", pat, "?????????????xxx????xx????xxxx?xxxx????xx????xxxx?xxxx????xx????xxxx?");
    }
    loadLook(g_look);
    const std::string ini = g_looksDir + "\\" + LOOKS[g_look].key + "\\look.ini";   // research switches
    install();
    g_research = GetPrivateProfileIntA("Research", "Objects", 0, ini.c_str());
    g_researchHud = GetPrivateProfileIntA("Research", "Hud", 0, ini.c_str());
    // All hooks, always: each asks the current look at run time (the look can change in a lobby, see loadLook).
    installResearch();   // worm hook: finds DDGame (land classes) + research log
    installDrawRect();
    installRope();
    installLabels();
    installTexts();
    installWaterRemap();
    installDrawLocal();   // DrawRect also drives the land colour (once per frame)
    installSpriteHooks();   // sprite loaders give the display
    g_ropeOn = !g_off && g_ropeW1 && g_origPolyline ? 1 : 0;   // the rope hook exists only now
    return TRUE;
}

/* CollectMoney.asi - GTA San Andreas 1.0 US
 * Press a function key (default F7) for a mouse menu that collects the cash
 * waiting at every property you own. Follows the game's own payout code
 * (CPickup::Update, 0x457410 / 0x45809E). */
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define U8(a)  (*(volatile uint8_t  *)(a))
#define I16(a) (*(volatile int16_t  *)(a))
#define I32(a) (*(volatile int32_t  *)(a))
#define U32(a) (*(volatile uint32_t *)(a))
#define F32(a) (*(volatile float    *)(a))

/* ---- game data ---- */
typedef struct {
    float    revenue;      /* 00 cash waiting */
    void    *object;       /* 04 */
    int32_t  limit;        /* 08 most it can hold */
    uint32_t lastUpdate;   /* 0C game time income was last added */
    int16_t  pos[3];       /* 10 */
    uint16_t perDay;       /* 16 income per game day */
    int16_t  model;        /* 18 */
    uint16_t ref;          /* 1A */
    uint8_t  type;         /* 1C */
    uint8_t  flags;        /* 1D */
    uint8_t  pad[2];
} Pickup;
_Static_assert(sizeof(Pickup) == 32, "pickup size");

#define PICKUPS       ((Pickup *)0x9788C0)
#define PICKUP_COUNT  620
#define TYPE_ASSET    0x10
#define GAME_TIME     U32(0xB7CB84)
#define PLAYER_PED    U32(0xB7CD98)
#define PLAYER_MONEY  I32(0xB7CE50)
#define MENU_ACTIVE   U8(0xBA67A4)
#define REPLAY_MODE   U8(0xA43088)
#define WIDESCREEN    U8(0xB6F065)      /* cutscene black bars */
#define SCREEN_W      I32(0xC17044)
#define SCREEN_H      I32(0xC17048)
#define KEYS_NEW      0xB73190
#define KEY_ESC       I16(KEYS_NEW + 0x218)
#define MOUSE_NEW     0xB73418          /* +0 left button, +C x, +10 y */
#define PAD0          0xB73458          /* starts with the current controls */
#define MONEY_CAP     999999999.0

/* ---- game functions ---- */
typedef struct { uint8_t r, g, b, a; } Color;
typedef struct { float left, bottom, right, top; } Rect;
#define DrawRect       ((void (__cdecl *)(const Rect *, const Color *))0x727B60)
#define FontScale      ((void (__cdecl *)(float, float))0x719380)
#define FontSlant      ((void (__cdecl *)(float))0x719420)
#define FontColor      ((void (__cdecl *)(Color))0x719430)
#define FontStyle      ((void (__cdecl *)(int))0x719490)
#define FontWrap       ((void (__cdecl *)(float))0x7194D0)
#define FontCentreSize ((void (__cdecl *)(float))0x7194E0)
#define FontFade       ((void (__cdecl *)(float))0x719500)
#define FontDropColor  ((void (__cdecl *)(Color))0x719510)
#define FontEdge       ((void (__cdecl *)(int))0x719590)
#define FontProp       ((void (__cdecl *)(int))0x7195B0)
#define FontBackground ((void (__cdecl *)(int, int))0x7195C0)
#define FontJustify    ((void (__cdecl *)(int))0x719600)
#define FontOrient     ((void (__cdecl *)(int))0x719610)
#define FontPrint      ((void (__cdecl *)(float, float, const char *))0x71A700)
#define FontFlush      ((void (__cdecl *)(void))0x71A210)
#define PlaySoundFE    ((void (__fastcall *)(void *, int, int, float, float))0x506EA0)

/* ---- state ---- */
static int   g_key = 7;
static int   g_open, g_keyWas, g_lmbWas, g_eatInput;
static float g_mx, g_my;
static int   g_collected = -1;           /* last amount, -1 = none yet */

typedef void (__cdecl *VoidFn)(void);
typedef void (__fastcall *ThisFn)(void *, int);
static VoidFn g_origHud;
static ThisFn g_origAfterPads;

/* ---- property money ---- */
static double Waiting(const Pickup *p)
{
    /* The game only adds income while a property is near you, then catches up
     * on arrival. Do the same catch-up here so distant ones pay in full. */
    uint32_t now = GAME_TIME;
    double v = p->revenue;
    if (now > p->lastUpdate)
        v += (double)(now - p->lastUpdate) * p->perDay / 1440000.0;
    if (v > p->limit) v = p->limit;
    return v > 0 ? v : 0;
}

static int Total(int *count)
{
    double sum = 0;
    int n = 0;
    for (int i = 0; i < PICKUP_COUNT; i++)
        if (PICKUPS[i].type == TYPE_ASSET) { sum += Waiting(&PICKUPS[i]); n++; }
    if (count) *count = n;
    return (int)(sum > MONEY_CAP ? MONEY_CAP : sum);
}

static void Collect(void)
{
    int total = Total(NULL);
    if (total < 1) return;
    double cash = (double)PLAYER_MONEY + total;
    PLAYER_MONEY = (int32_t)(cash > MONEY_CAP ? MONEY_CAP : cash);
    for (int i = 0; i < PICKUP_COUNT; i++)
        if (PICKUPS[i].type == TYPE_ASSET) {
            PICKUPS[i].revenue = 0;
            PICKUPS[i].lastUpdate = GAME_TIME;
        }
    g_collected = total;
    PlaySoundFE((void *)0xB6BC90, 0, 7, 0.0f, 1.0f);   /* cash pickup sound */
}

/* ---- layout, in units of 1/448 of the screen height ---- */
#define PANEL_W 270.0f
#define PANEL_H 176.0f
typedef struct { float x, y, w, h; } Box;
static float Unit(void) { return SCREEN_H / 448.0f; }
static Box Panel(void)
{
    float u = Unit();
    Box b = { (SCREEN_W - PANEL_W * u) / 2, (SCREEN_H - PANEL_H * u) / 2, PANEL_W * u, PANEL_H * u };
    return b;
}
static Box Button(int i)
{
    float u = Unit();
    Box p = Panel(), b = { p.x + 20 * u, p.y + (92 + i * 38) * u, p.w - 40 * u, 30 * u };
    return b;
}
static int Hover(Box b) { return g_mx >= b.x && g_mx < b.x + b.w && g_my >= b.y && g_my < b.y + b.h; }

/* ---- input: runs right after the game has read keyboard, mouse and pad ---- */
static int Playable(void)
{
    return PLAYER_PED && !MENU_ACTIVE && REPLAY_MODE != 1 && !WIDESCREEN;
}

static void Input(void)
{
    int key = I16(KEYS_NEW + (g_key - 1) * 2) != 0;
    int lmb = U8(MOUSE_NEW) != 0;
    int esc = KEY_ESC != 0;
    int pressed = key && !g_keyWas, clicked = lmb && !g_lmbWas;
    g_keyWas = key;
    g_lmbWas = lmb;

    if (g_open && !Playable()) g_open = 0;
    else if (pressed && (g_open || Playable())) {
        g_open = !g_open;
        g_collected = -1;
        g_mx = SCREEN_W / 2.0f;
        g_my = SCREEN_H / 2.0f;
        clicked = 0;
        if (!g_open) g_eatInput = 1;
    }

    if (g_open) {
        float s = SCREEN_H / 900.0f;
        /* undo the game's camera inversion so the pointer moves naturally */
        g_mx += F32(MOUSE_NEW + 0xC)  * s * (U8(0xBA6744) ? -1 : 1);
        g_my += F32(MOUSE_NEW + 0x10) * s * (U8(0xBA6745) ? -1 : 1);
        if (g_mx < 0) g_mx = 0;
        if (g_my < 0) g_my = 0;
        if (g_mx > SCREEN_W - 1) g_mx = SCREEN_W - 1.0f;
        if (g_my > SCREEN_H - 1) g_my = SCREEN_H - 1.0f;
        if (clicked && Hover(Button(0))) Collect();
        if (esc || (clicked && Hover(Button(1)))) { g_open = 0; g_eatInput = 1; }
    }

    if (g_open || g_eatInput) {
        /* keep CJ still, and don't let the closing click or Esc reach the game */
        if (!g_open && !lmb && !esc) g_eatInput = 0;
        memset((void *)MOUSE_NEW, 0, 0x14);
        memset((void *)PAD0, 0, 0x30);
        KEY_ESC = 0;
    }
}

/* ---- drawing: runs right after the HUD ---- */
static void Fill(float x, float y, float w, float h, Color c)
{
    Rect r = { x, y + h, x + w, y };
    DrawRect(&r, &c);
}
static void Text(float cx, float y, float sx, float sy, int style, Color c, const char *s)
{
    float u = Unit();
    Color black = { 0, 0, 0, 255 };
    FontFade(-1.0f);
    FontSlant(0.0f);
    FontProp(1);
    FontBackground(0, 0);
    FontJustify(0);
    FontOrient(0);                       /* centred */
    FontCentreSize(PANEL_W * u);
    FontWrap((float)SCREEN_W);
    FontStyle(style);
    FontScale(sx * u, sy * u);
    FontColor(c);
    FontDropColor(black);
    FontEdge(1);
    FontPrint(cx, y, s);
}
static void Money(char *out, int v)
{
    char d[16];
    int n = sprintf(d, "%d", v), o = 0;
    out[o++] = '$';
    for (int i = 0; i < n; i++) {
        if (i && (n - i) % 3 == 0) out[o++] = ',';
        out[o++] = d[i];
    }
    out[o] = 0;
}
static void BlendStates(void)
{
    typedef int (__cdecl *SetState)(int, int);
    SetState set = *(SetState *)(U32(0xC97B24) + 0x20);
    set(12, 1); set(10, 5); set(11, 6);  /* normal alpha blending */
}

static void Draw(void)
{
    static const Color back = { 0, 0, 0, 205 }, bar = { 54, 104, 44, 255 }, btn = { 40, 46, 54, 235 },
        hot = { 74, 140, 60, 255 }, white = { 235, 235, 235, 255 }, grey = { 130, 130, 130, 255 },
        green = { 100, 200, 90, 255 }, black = { 0, 0, 0, 255 };
    float u = Unit();
    Box p = Panel(), a = Button(0), b = Button(1);
    float cx = p.x + p.w / 2;
    char cash[24], line[80];
    int count, total = Total(&count);

    FontFlush();                         /* finish HUD text so we sit on top */
    BlendStates();
    Fill(p.x, p.y, p.w, p.h, back);
    Fill(p.x, p.y, p.w, 28 * u, bar);
    Fill(a.x, a.y, a.w, a.h, total > 0 && Hover(a) ? hot : btn);
    Fill(b.x, b.y, b.w, b.h, Hover(b) ? hot : btn);

    Text(cx, p.y + 6 * u, 0.42f, 0.95f, 2, white, "PROPERTY MONEY");
    if (g_collected >= 0) { Money(cash, g_collected); sprintf(line, "Collected %s", cash); }
    else if (!count) strcpy(line, "You don't own any paying properties yet");
    else sprintf(line, "Waiting at %d propert%s", count, count == 1 ? "y" : "ies");
    Text(cx, p.y + 35 * u, 0.32f, 0.8f, 1, white, line);
    Money(cash, total);
    Text(cx, p.y + 54 * u, 0.62f, 1.5f, 3, green, cash);
    Text(cx, a.y + 7 * u, 0.36f, 0.85f, 1, total > 0 ? white : grey, "Collect all property money");
    Text(cx, b.y + 7 * u, 0.36f, 0.85f, 1, white, "Close");
    FontFlush();
    BlendStates();

    /* arrow pointer */
    for (int i = 0; i < 12; i++) Fill(g_mx - u, g_my + (i - 1) * u, (i * 0.72f + 2.6f) * u, 1.6f * u, black);
    for (int i = 0; i < 10; i++) Fill(g_mx, g_my + i * u, (i * 0.72f + 0.8f) * u, 1.1f * u, white);
}

/* ---- hooks ---- */
static void __cdecl HudHook(void)
{
    g_origHud();
    if (g_open && Playable()) Draw();
}
static void __fastcall AfterPadsHook(void *self, int edx)
{
    Input();
    g_origAfterPads(self, edx);
}
static void *HookCall(uintptr_t at, void *to)
{
    DWORD old;
    void *prev = (void *)(at + 5 + I32(at + 1));
    VirtualProtect((void *)at, 5, PAGE_EXECUTE_READWRITE, &old);
    I32(at + 1) = (int32_t)((uintptr_t)to - at - 5);
    VirtualProtect((void *)at, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), (void *)at, 5);
    return prev;
}

BOOL WINAPI DllMain(HINSTANCE dll, DWORD why, LPVOID reserved)
{
    (void)reserved;
    if (why != DLL_PROCESS_ATTACH) return TRUE;
    DisableThreadLibraryCalls(dll);

    /* only the 1.0 US exe has this layout; do nothing on any other */
    MEMORY_BASIC_INFORMATION m;
    if (!VirtualQuery((void *)0x82457C, &m, sizeof m) || m.State != MEM_COMMIT) return TRUE;
    if (U32(0x82457C) != 0x94BF || U8(0x53E4FF) != 0xE8 || U8(0x53BEF0) != 0xE8) {
        MessageBoxA(NULL, "CollectMoney needs the 1.0 US version of gta_sa.exe, so it is switched off.",
                    "CollectMoney", MB_ICONWARNING);
        return TRUE;
    }

    char ini[MAX_PATH];
    DWORD n = GetModuleFileNameA(dll, ini, sizeof ini);
    if (n > 4 && n < sizeof ini) {
        strcpy(ini + n - 3, "ini");
        int k = GetPrivateProfileIntA("CollectMoney", "FKey", 7, ini);
        if (k >= 1 && k <= 12) g_key = k;
    }
    g_origHud = (VoidFn)HookCall(0x53E4FF, HudHook);
    g_origAfterPads = (ThisFn)HookCall(0x53BEF0, AfterPadsHook);
    return TRUE;
}

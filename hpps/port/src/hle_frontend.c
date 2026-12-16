#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define RECOMP_GENERATED_CODE
#include "recomp/gen/recomp_types.h"
#include "edition.h"

#define ARG(i) MEM32(g_esp + 4 + 4 * (i))

enum {
    kRow = 0x325334, kRows = 4, kQuitRow = 4, kMode = 0x32E210, kBusy = 0x32536D,
    kPadState = 0x325364, kDown = 0x356BD0, kStickY = 0x356BA8, kUp = 0x356BB0, kConfirmA = 0x356C14,
    kConfirmB = 0x356BE4, kBack = 0x356C74, kSndMove = 0x322DA0, kSndConfirm = 0x322D9C, kSndBack = 0x322DA4,
    kFrameTime = 0x322D48, kKeyYes = 0x1FB580, kKeyNo = 0x1FB578,
    kPState = 0x32E638, kPList = 2, kPSure = 0x10, kPRow = 0x32E644, kPYes = 0x32E7F8, kPDt = 0x32E62C,
    kPRows = 10, kPPcRow = 10, kPQuitRow = 11, kPStep = 0x1FB530, kKeySelect = 0x2118E0,
    kScreenNow = 0x325344, kOptScreen = 0, kOptRows = 8, kTransIn = 0x32536C, kOptStep = 0x1FB5C4, kOptY0 = 0x1FB5C0,
    kLeft = 0x356CA4, kRight = 0x356C18, kStickX = 0x356C6C,
};
static const float kPStepPx = 28.0f;
static const float kOStepPx = 32.0f, kOY0Px = 146.0f;

extern void sub_0001F200_gen(void);
extern void sub_0001C380_gen(void);
extern void sub_000307F0_gen(void);
extern void sub_00030F00_gen(void);
extern void sub_00168D70_gen(void);
extern void sub_00169A40_gen(void);
extern void sub_00030510_gen(void);
extern void sub_00169F70_gen(void);
extern void sub_0001F5D0_gen(void);
extern void sub_0001FEB0_gen(void);
extern void sub_00168D90(void);
extern void sub_00168E60(void);
extern void sub_00168DC0(void);
extern void sub_00168DF0(void);
extern void sub_00163AF0(void);
extern void sub_00163BF0(void);
extern void sub_0002A7C0(void);
extern void sub_0002A9F0(void);
extern void sub_000306C0(void);
extern void sub_00030510(void);
extern void sub_00153FC4(void);
extern void xbox_HalReturnToFirmware(uint32_t routine);
uint32_t xbox_HeapAlloc(uint32_t size, uint32_t alignment);

static int g_in_menu;
static float g_col[4] = {0.2f, 0.64f, 0.99f, 0.95f}, g_scale = 1.0f;
static int g_ask, g_ask_yes;
static float g_ask_col[2][4] = {{0.2f, 0.64f, 0.99f, 0.95f}, {0.2f, 0.64f, 0.99f, 0.95f}}, g_ask_scale[2] = {1, 1};
static ULONGLONG g_title_ms;
static ULONGLONG g_menu_ms;
static int g_pause_draw;
static int g_pause_ask;
static int g_pause_hint;
static float g_pscale[2] = {1.0f, 1.0f};
enum { kPSlots = 12 };
static float g_vcol[kPSlots][4];
static int g_vcol_init;
static float g_last_x, g_last_y;
static int g_opt_draw;

enum { kPcClosed = -2, kPcList = -1 };
enum { kDdMax = 130, kDdChars = 40 };
typedef struct {
    int open, row, n, sel, top;
    char items[kDdMax][kDdChars];
} PcDrop;
typedef struct {
    int page, sel, top, list_sel;
    int in_pause;
    PcDrop dd;
    int hint_page, hint_row, hint_list;
} PcMenu;
static PcMenu g_opm = {kPcClosed, 0, 0, 0, 0, {0}, -9, -1, 0}, g_ppm = {kPcClosed, 0, 0, 0, 1, {0}, -9, -1, 0};
static int g_opt_entered;
static int settings_on(void);

static int enabled(void)
{
    static int on = -1;
    if (on < 0) {
        const char *e = getenv("RECOMP_QUIT_ITEM");
        on = !(e && *e == '0');
    }
    return on;
}

static uint32_t call_guest(void (*fn)(void), int n, const uint32_t *args)
{
    uint32_t s_esp = g_esp, s_ebx = g_ebx, s_esi = g_esi, s_edi = g_edi, s_ebp = g_ebp;
    uint32_t sp = s_esp;
    for (int i = n; i-- > 0;) {
        sp -= 4;
        MEM32(sp) = args[i];
    }
    sp -= 4;
    MEM32(sp) = 0;
    g_esp = sp;
    fn();
    g_esp = s_esp, g_ebx = s_ebx, g_esi = s_esi, g_edi = s_edi, g_ebp = s_ebp;
    return g_eax;
}

static uint32_t fb(float f)
{
    uint32_t u;
    memcpy(&u, &f, 4);
    return u;
}

static float bf(uint32_t u)
{
    float f;
    memcpy(&f, &u, 4);
    return f;
}

static int16_t pad(uint32_t index_var)
{
    uint32_t tbl = MEM32(MEM32(kPadState) + 0x10);
    return (int16_t)MEM16(tbl + MEM32(index_var) * 24 + 0x10);
}

static int pressed_down(void) { return pad(kDown) != 0 || pad(kStickY) == -1; }
static int pressed_up(void) { return pad(kUp) != 0 || pad(kStickY) == 1; }
static int pressed_confirm(void) { return pad(kConfirmA) != 0 || pad(kConfirmB) != 0; }

static void sound(uint32_t var)
{
    uint32_t a[2] = {MEM32(var), 0};
    call_guest(sub_00163BF0, 1, a);
    call_guest(sub_00163AF0, 2, a);
}

static void quit_to_desktop(void)
{
    fprintf(stderr, "[MENU] Quit To Desktop\n");
    uint32_t a[2] = {0, 0};
    call_guest(sub_00153FC4, 2, a);
    xbox_HalReturnToFirmware(2);
}

static int wide_mode(void) { return MEM32(kMode) == 2 || MEM32(kMode) == 11; }
static float row_step(void) { return wide_mode() ? 33.0f : 37.0f; }
static const float kRowStepX = 15.0f;
static const float kRowsRight = 30.0f;
enum { kNoHit = -1000 };
static int ptr_frame(int kind, int *moved);

static uint32_t guest_text(const char *s, uint32_t *va)
{
    if (!*va) {
        size_t n = strlen(s) + 1;
        *va = xbox_HeapAlloc((uint32_t)n, 16);
        if (*va) memcpy((void *)XBOX_PTR(*va), s, n);
    }
    return *va;
}

static uint32_t quit_text(void)
{
    static uint32_t va;
    return guest_text("Quit To Desktop", &va);
}

static uint32_t ask_text(void)
{
    static uint32_t va;
    return guest_text("Quit To Desktop?", &va);
}

static uint32_t game_text(uint32_t key)
{
    uint32_t a[1] = {key};
    return call_guest(sub_0002A9F0, 1, a);
}

static float ease(float cur, float target)
{
    if (cur < target) return cur + 0.04f > target ? target : cur + 0.04f;
    if (cur > target) return cur - 0.02f < target ? target : cur - 0.02f;
    return cur;
}

static void set_align(uint32_t a0, uint32_t a1)
{
    uint32_t align[4] = {a0, a1, 0, 0};
    call_guest(sub_00168DC0, 4, align);
}

static const uint32_t kTextState[] = {
    0x0036CBECu, 0x0036CBF0u,
    0x0036A8DCu,
    0x0036CBF8u, 0x0036CBFCu,
    0x0036A888u, 0x0036A88Cu, 0x0036A890u, 0x0036A8A0u, 0x0036A8B0u,
    0x0036A8B4u, 0x0036A8B8u, 0x0036A8CCu, 0x0036A8D0u, 0x0036A8D4u,
    0x0031CDE8u, 0x0031CDECu,
};
#define TEXT_STATE_N (sizeof kTextState / sizeof kTextState[0])
static void text_state(uint32_t s[], int back)
{
    for (unsigned k = 0; k < TEXT_STATE_N; k++) {
        if (back) MEM32(kTextState[k]) = s[k];
        else s[k] = MEM32(kTextState[k]);
    }
    if (back) MEM8(0x0031CDFCu) = (uint8_t)s[TEXT_STATE_N], MEM8(0x0036CC00u) = (uint8_t)s[TEXT_STATE_N + 1];
    else s[TEXT_STATE_N] = MEM8(0x0031CDFCu), s[TEXT_STATE_N + 1] = MEM8(0x0036CC00u);
}

enum { kVtxCursor = 0x35CDD0, kVtxStride = 32 };
static uint32_t g_last_tex;
extern void sub_0015CCA0_gen(void);
void sub_0015CCA0(void)
{
    g_last_tex = ARG(0);
    sub_0015CCA0_gen();
}
static float g_tb_last[4];
static int g_tb_ok;
static int g_tb_on, g_tb_calls;
static float g_tb_r[4];
static void tb_take(uint32_t p)
{
    const float x = MEMF(p), y = MEMF(p + 4);
    if (!(x > -2000.0f && x < 4000.0f && y > -2000.0f && y < 4000.0f)) return;
    if (x < g_tb_r[0]) g_tb_r[0] = x;
    if (y < g_tb_r[1]) g_tb_r[1] = y;
    if (x > g_tb_r[2]) g_tb_r[2] = x;
    if (y > g_tb_r[3]) g_tb_r[3] = y;
}
extern void sub_00165740_gen(void);
static uint32_t g_vtx_calls;
void sub_00165740(void)
{
    if (MEM32(kScreenNow) == 3) g_vtx_calls++;
    if (g_tb_on && g_tb_calls++ > 0) tb_take(MEM32(kVtxCursor));
    sub_00165740_gen();
}
static void tb_begin(void)
{
    g_tb_on = 1, g_tb_calls = 0;
    g_tb_r[0] = g_tb_r[1] = 1e9f, g_tb_r[2] = g_tb_r[3] = -1e9f;
}
static int tb_end(float r[4])
{
    if (g_tb_on && g_tb_calls > 0) tb_take(MEM32(kVtxCursor));
    g_tb_on = 0;
    memcpy(r, g_tb_r, sizeof g_tb_r);
    return r[2] > r[0] && r[3] > r[1];
}
enum { kHitMain = 1, kHitOpt, kHitPause, kHitPc, kHitDrop, kHitPromptA, kHitPromptB, kHitArrowL, kHitArrowR, kHitAsk, kHitLang, kHitLoad, kHitAccept, kHitSave, kHitChoice,
       kHitSlot, kHitInvL, kHitInvR, kHitCard, kHitTrade };
static int g_close_book;
static int g_close_rem;
static int g_scr_draw;
typedef struct {
    int kind, index, title;
    float r[4];
    ULONGLONG ms;
} HitBox;
enum { kHitMax = 96 };
static HitBox g_hits[kHitMax];
static void hit_add(int kind, int index, int title, const float r[4])
{
    const ULONGLONG now = GetTickCount64();
    int free_i = -1, old_i = 0;
    for (int i = 0; i < kHitMax; i++) {
        HitBox *h = &g_hits[i];
        if (h->kind == kind && h->index == index) {
            if (now - h->ms < 12) {
                for (int k = 0; k < 2; k++) h->r[k] = r[k] < h->r[k] ? r[k] : h->r[k];
                for (int k = 2; k < 4; k++) h->r[k] = r[k] > h->r[k] ? r[k] : h->r[k];
            } else {
                memcpy(h->r, r, sizeof h->r);
            }
            h->ms = now, h->title = title;
            return;
        }
        if (!h->kind && free_i < 0) free_i = i;
        if (g_hits[i].ms < g_hits[old_i].ms) old_i = i;
    }
    HitBox *h = &g_hits[free_i >= 0 ? free_i : old_i];
    h->kind = kind, h->index = index, h->title = title, h->ms = now;
    memcpy(h->r, r, sizeof h->r);
    static int told;
    if (told++ < 3)
        fprintf(stderr, "[MENUMOUSE] text box: kind %d index %d at %.0f %.0f - %.0f %.0f (text units)\n", kind, index,
                r[0], r[1], r[2], r[3]);
}
extern int app_MenuSqueeze(void);
static float hit_fx(float x, int title)
{
    if (title || !app_MenuSqueeze()) return x / 640.0f;
    return 0.5f + (x - 320.0f) * 0.75f / 640.0f;
}
static int hit_find(int kind, float fx, float fy)
{
    const ULONGLONG now = GetTickCount64();
    const float m = 3.0f;
    ULONGLONG newest = 0;
    for (int i = 0; i < kHitMax; i++)
        if (g_hits[i].kind == kind && g_hits[i].ms > newest) newest = g_hits[i].ms;
    if (!newest || now - newest > 150) return kNoHit;
    int best = kNoHit;
    float best_d = 1e9f;
    for (int i = 0; i < kHitMax; i++) {
        const HitBox *h = &g_hits[i];
        if (h->kind != kind || newest - h->ms > 25) continue;
        const float right = h->title && app_MenuSqueeze() ? h->r[0] + (h->r[2] - h->r[0]) * 0.75f : h->r[2];
        const float x0 = hit_fx(h->r[0] - m, h->title), x1 = hit_fx(right + m, h->title);
        const float y0 = (14.0f + 0.9417f * (h->r[1] - m)) / 480.0f, y1 = (14.0f + 0.9417f * (h->r[3] + m)) / 480.0f;
        const int line = kind == kHitPc || kind == kHitOpt || kind == kHitDrop;
        if (!(fy >= y0 && fy <= y1) || (line ? !(fx >= 0.05f && fx <= 0.95f) : !(fx >= x0 && fx <= x1))) continue;
        const float d = fabsf(fy - (y0 + y1) * 0.5f);
        if (d < best_d) best_d = d, best = h->index;
    }
    return best;
}
static void draw_text(const float col[4], float scale, float x, float y, uint32_t text)
{
    uint32_t c[4] = {fb(col[0]), fb(col[1]), fb(col[2]), fb(col[3])};
    call_guest(sub_00168D90, 4, c);
    uint32_t sc[1] = {fb(scale)};
    call_guest(sub_00168E60, 1, sc);
    uint32_t pos[2] = {fb(x), fb(y)};
    call_guest(sub_00168D70_gen, 2, pos);
    uint32_t t[1] = {text};
    tb_begin();
    call_guest(sub_00169A40_gen, 1, t);
    g_tb_ok = tb_end(g_tb_last);
}

void sub_0001F200(void)
{
    g_opt_entered = 0;
    if (!enabled()) {
        sub_0001F200_gen();
        return;
    }
    if (g_ask) {
        {
            int moved = 0;
            const int a = ptr_frame(kHitAsk, &moved);
            if (moved && a != kNoHit && a != g_ask_yes) {
                g_ask_yes = a;
                sound(kSndMove);
            }
        }
        if (pressed_down() || pressed_up()) {
            g_ask_yes = !g_ask_yes;
            sound(kSndMove);
        } else if (pressed_confirm() && !MEM8(kBusy)) {
            sound(kSndConfirm);
            if (g_ask_yes) quit_to_desktop();
            g_ask = 0;
        } else if (pad(kBack) != 0) {
            sound(kSndBack);
            g_ask = 0;
        }
        g_esp += 4;
        return;
    }
    {
        int moved = 0;
        const int r = ptr_frame(kHitMain, &moved);
        if (moved && r != kNoHit && r >= 0 && (int32_t)MEM32(kRow) != r && !MEM8(kBusy)) {
            MEM32(kRow) = (uint32_t)r;
            sound(kSndMove);
        }
    }
    if ((int32_t)MEM32(kRow) != kQuitRow) {
        int before = (int32_t)MEM32(kRow), down = pressed_down(), up = pressed_up();
        sub_0001F200_gen();
        int after = (int32_t)MEM32(kRow);
        if ((down && before == kRows - 1 && after == 0) || (up && !down && before == 0 && after == kRows - 1))
            MEM32(kRow) = kQuitRow;
        return;
    }
    if (pressed_down()) {
        MEM32(kRow) = 0;
        sound(kSndMove);
    } else if (pressed_up()) {
        MEM32(kRow) = kRows - 1;
        sound(kSndMove);
    } else if (pressed_confirm() && !MEM8(kBusy)) {
        sound(kSndConfirm);
        g_ask = 1;
        g_ask_yes = 0;
    }
    g_esp += 4;
}

static int pause_rows_drawing(void)
{
    return g_pause_draw && MEM32(kPState) == kPList && (g_last_x == 90.0f || g_last_x == 128.0f);
}

static int pause_row_at(float y)
{
    for (int i = 0; i < kPRows; i++)
        if (y == 90.0f + kPStepPx * (float)i) return i;
    return -1;
}

static int pause_slot(int r)
{
    if (!settings_on()) return r == kPQuitRow ? kPRows : r;
    if (r == kPPcRow) return 2;
    if (r == kPQuitRow) return kPQuitRow;
    return r >= 2 ? r + 1 : r;
}

extern int app_MenuPointer(float *fx, float *fy, uint32_t *seq);
extern int app_PauseHoverSound(void);
extern int app_MenuWheelTake(void);
static uint32_t g_ptr_seq;
static int g_ptr_target;
static ULONGLONG g_ptr_target_ms, g_ptr_menu_ms;
static int hit_find(int kind, float fx, float fy);
static int ptr_frame(int kind, int *moved)
{
    float fx = 0, fy = 0;
    uint32_t seq = 0;
    *moved = 0;
    g_ptr_menu_ms = GetTickCount64();
    g_ptr_target = 0, g_ptr_target_ms = g_ptr_menu_ms;
    if (!app_MenuPointer(&fx, &fy, &seq)) return kNoHit;
    if (seq != g_ptr_seq) g_ptr_seq = seq, *moved = 1;
    const int i = kind ? hit_find(kind, fx, fy) : kNoHit;
    static int last[16] = {kNoHit, kNoHit, kNoHit, kNoHit, kNoHit, kNoHit, kNoHit, kNoHit,
                           kNoHit, kNoHit, kNoHit, kNoHit, kNoHit, kNoHit, kNoHit, kNoHit};
    if (kind > 0 && kind < 16) {
        if (i != last[kind]) *moved = 1;
        last[kind] = i;
    }
    if (hit_find(kHitInvL, fx, fy) != kNoHit) g_ptr_target = 5;
    else if (hit_find(kHitInvR, fx, fy) != kNoHit) g_ptr_target = 6;
    else if (hit_find(kHitArrowL, fx, fy) != kNoHit) g_ptr_target = 3;
    else if (hit_find(kHitArrowR, fx, fy) != kNoHit) g_ptr_target = 4;
    else if ((i != kNoHit && kind != kHitSlot && kind != kHitCard) || hit_find(kHitPromptA, fx, fy) != kNoHit)
        g_ptr_target = 1;
    else if (hit_find(kHitPromptB, fx, fy) != kNoHit) g_ptr_target = 2;
    return i;
}
int hpps_MenuPointerTarget(void) { return GetTickCount64() - g_ptr_target_ms < 150 ? g_ptr_target : 0; }
int hpps_PointerMenuUp(void) { return GetTickCount64() - g_ptr_menu_ms < 200; }
int hpps_FrontEnd(void) { return MEM32(0x00356CC4u) == 2; }
int hpps_GameMenuUp(void);
int hpps_MenuKeys(void) { return hpps_FrontEnd() || hpps_GameMenuUp(); }
static uint32_t g_frame, g_pause_frame = 0xFFFFFFF0u;
void hpps_FramePresented(void) { g_frame++; }
int hpps_PromptMenuKeys(void) { return hpps_FrontEnd() || g_pause_frame == g_frame; }
static struct { int up, down; float fx, fy; ULONGLONG ms; } g_scroll;
int hpps_MenuScroll(int *up, int *down, float *fx, float *fy)
{
    if (GetTickCount64() - g_scroll.ms > 150 || !(g_scroll.up || g_scroll.down)) return 0;
    *up = g_scroll.up, *down = g_scroll.down, *fx = g_scroll.fx, *fy = g_scroll.fy;
    return 1;
}
static int pause_row_of_slot(int slot)
{
    for (int r = 0; r <= kPQuitRow; r++)
        if ((r < kPRows || (r == kPPcRow && settings_on()) || r == kPQuitRow) && pause_slot(r) == slot) return r;
    return -1;
}

static const float *pause_ease_col(int slot)
{
    if (!g_vcol_init) {
        for (int i = 0; i < kPSlots; i++)
            g_vcol[i][0] = 0.2f, g_vcol[i][1] = 0.64f, g_vcol[i][2] = 0.99f, g_vcol[i][3] = 0.95f;
        g_vcol_init = 1;
    }
    int sel = pause_slot((int32_t)MEM32(kPRow)), lit = sel == slot;
    float d = (float)(sel > slot ? sel - slot : slot - sel);
    float target[4] = {0.2f - d / 60.0f, 0.64f - d * 0.05f, 0.99f - d * 0.04f, 0.95f - d * 0.05f};
    float *c = g_vcol[slot];
    for (int k = 0; k < 4; k++) {
        float t = lit ? 1.0f : target[k];
        if (t < 0.1f) t = 0.1f;
        if (c[k] < t) c[k] = c[k] + 0.04f > t ? t : c[k] + 0.04f;
        else if (c[k] > t) c[k] = c[k] - 0.04f < t ? t : c[k] - 0.04f;
    }
    return c;
}

extern int hpps_ALabelCentred(void);

extern int app_PromptsKbm(void);
extern int app_PadIcons(void);
extern void sub_00150110_gen(void);
void sub_00150110(void)
{
    if (MEM8(0x3578C0) && (app_PromptsKbm() || app_PadIcons())) {
        MEM8(0x3578C0) = 0;
        static int told;
        if (told++ < 3) fprintf(stderr, "[HUD] the button flip left out (our button pictures are on)\n");
    }
    sub_00150110_gen();
}
#define A_LABEL_RET   0x00151121u
#define A_LABEL_SHIFT 4.0f

void sub_00168D70(void)
{
    float x = bf(ARG(0)), y = bf(ARG(1));
    if (MEM32(g_esp) == A_LABEL_RET && hpps_ALabelCentred()) {
        static int told;
        if (!told++) fprintf(stderr, "[HUD] the A label centred under the button: x %.1f -> %.1f\n", x, x - A_LABEL_SHIFT);
        ARG(0) = fb(x - A_LABEL_SHIFT);
        sub_00168D70_gen();
        return;
    }
    g_last_x = x, g_last_y = y;
    if (g_in_menu && !(x == 320.0f && y == 423.0f)) ARG(0) = fb(x + kRowStepX + kRowsRight), ARG(1) = fb(y - row_step());
    if (g_pause_draw && x == 320.0f && y == 416.0f) ARG(1) = fb(430.0f);
    if (pause_rows_drawing() && settings_on() && g_ppm.page == kPcClosed) {
        int i = pause_row_at(y);
        if (i >= 2) ARG(1) = fb(y + kPStepPx);
    }
    sub_00168D70_gen();
}

void sub_00030510(void)
{
    g_pause_hint = g_pause_draw;
    sub_00030510_gen();
    g_pause_hint = 0;
}

void sub_00169F70(void)
{
    if (g_pause_hint) {
        ARG(1) = fb(bf(ARG(1)) + 14.0f);
        ARG(3) = fb(bf(ARG(3)) + 14.0f);
    }
    {
        const uint32_t ret = MEM32(g_esp);
        const float rr[4] = {bf(ARG(0)), bf(ARG(1)), bf(ARG(2)), bf(ARG(3))};
        static const struct { uint32_t ret; int first, n; } kRows[] = {
            {0x0003ECDEu, 0, 6}, {0x0003ED3Eu, 6, 6}, {0x0003F780u, 0, 7}, {0x0003F7DEu, 7, 6}, {0x0003F83Eu, 13, 3},
            {0x0003DDB3u, 0, 3}, {0x0003DE0Eu, 3, 3}};
        static unsigned turn[7];
        for (int k = 0; k < 7; k++)
            if (ret == kRows[k].ret) hit_add(kHitSlot, kRows[k].first + (int)(turn[k]++ % (unsigned)kRows[k].n), 0, rr);
        if (ret == 0x0003874Eu || ret == 0x000388D5u || ret == 0x00038A0Eu) {
            const int n = (int)floorf((rr[0] - 50.0f) / 48.0f + 0.5f);
            if (n >= 0 && n < 5) hit_add(kHitCard, (ret == 0x000388D5u ? 5 : 0) + n, 0, rr);
        }
        if (g_last_tex == 0x00330134u || g_last_tex == 0x0033024Cu) hit_add(kHitInvL, 0, 0, rr);
        if (g_last_tex == 0x003301C0u || g_last_tex == 0x003302D8u) hit_add(kHitInvR, 0, 0, rr);
    }
    {
        const uint32_t from = MEM32(g_esp);
        if (from == 0x00020804u || from == 0x000208A0u) {
            static float dx;
            if (from == 0x00020804u) {
                dx = 0.0f;
                const ULONGLONG now = GetTickCount64();
                const float ay = (bf(ARG(1)) + bf(ARG(3))) * 0.5f;
                for (int i = 0; i < kHitMax; i++) {
                    const HitBox *h = &g_hits[i];
                    if (h->kind == kHitOpt && now - h->ms < 100 && ay >= h->r[1] - 8.0f && ay <= h->r[3] + 8.0f) {
                        const float end = app_MenuSqueeze() ? h->r[0] + (h->r[2] - h->r[0]) * 0.75f : h->r[2];
                        dx = end + 14.0f - bf(ARG(0));
                        break;
                    }
                }
                static int told;
                if (told++ < 2)
                    fprintf(stderr, "[MENUMOUSE] volume arrows: at x %.0f y %.0f, moved %.0f (to the row's words)\n",
                            bf(ARG(0)), ay, dx);
            }
            if (dx != 0.0f) {
                ARG(0) = fb(bf(ARG(0)) + dx);
                ARG(2) = fb(bf(ARG(2)) + dx);
            }
        }
        if (app_MenuSqueeze() && from != 0x00020804u && from != 0x000208A0u && from != 0x00031911u && from != 0x000319AEu) {
            const float x0 = bf(ARG(0)), y0 = bf(ARG(1)), x1 = bf(ARG(2)), y1 = bf(ARG(3));
            if (y0 >= 370.0f && x1 > x0 && y1 > y0 && x1 - x0 < 120.0f && (g_pause_draw || g_in_menu || g_opt_draw)) {
                const float d = g_pause_draw ? 6.7f : 0.19f * (x1 - x0);
                ARG(0) = fb(x0 + d), ARG(2) = fb(x1 + d);
                static int told;
                if (told++ < 2)
                    fprintf(stderr, "[MENUMOUSE] prompt icon at x %.0f moved %.1f closer to its words (%s)\n", x0, d,
                            g_pause_draw ? "pause" : "title");
            }
        }
        const float r[4] = {bf(ARG(0)), bf(ARG(1)), bf(ARG(2)), bf(ARG(3))};
        if (from == 0x00020804u || from == 0x00031911u) hit_add(kHitArrowL, 0, from == 0x00020804u, r);
        else if (from == 0x000208A0u || from == 0x000319AEu) hit_add(kHitArrowR, 0, from == 0x000208A0u, r);
        else if (r[1] >= 370.0f && r[2] > r[0] && r[3] > r[1] && r[2] - r[0] < 120.0f) {
            if (g_pause_draw) hit_add(kHitPromptA, 0, 0, r);
            else if ((g_in_menu || g_opt_draw) && r[0] < 320.0f) hit_add(kHitPromptA, 0, 1, r);
            else if (g_in_menu || g_opt_draw) hit_add(kHitPromptB, 0, 1, r);
            else if (g_scr_draw) hit_add(r[0] < 320.0f ? kHitPromptA : kHitPromptB, 0, 0, r);
        }
    }
    const uint32_t ret = MEM32(g_esp);
    if (g_pause_draw && (ret == 0x00031911u || ret == 0x000319AEu) && settings_on() && g_ppm.page == kPcClosed &&
        MEM32(kPState) == kPList) {
        ARG(1) = fb(bf(ARG(1)) + kPStepPx);
        ARG(3) = fb(bf(ARG(3)) + kPStepPx);
    }
    sub_00169F70_gen();
}

static void pause_row(void);
static void options_rows(float last_x);

static int on_row(float y, float y0, float step, int n)
{
    for (int i = 0; i < n; i++)
        if (y == y0 + step * (float)i) return 1;
    return 0;
}

static uint32_t g_text_arg[2];
static uint32_t g_opt_text[3];
static ULONGLONG g_opt_ms;
static int g_opt_n;
static int g_cur_opt = -1;
static void choice_hit(const float r[4])
{
    if (GetTickCount64() - g_opt_ms > 100) return;
    if (g_cur_opt >= 0) {
        hit_add(kHitChoice, g_cur_opt, 0, r);
        static uint32_t told[3];
        if (told[g_cur_opt] != g_opt_text[g_cur_opt]) {
            told[g_cur_opt] = g_opt_text[g_cur_opt];
            fprintf(stderr, "[MENUMOUSE] box option %d drawn at %.0f %.0f - %.0f %.0f\n", g_cur_opt, r[0], r[1], r[2], r[3]);
        }
        return;
    }
    for (int k = 0; k < 3; k++)
        if (g_opt_text[k] && (g_text_arg[0] == g_opt_text[k] || g_text_arg[1] == g_opt_text[k])) {
            hit_add(kHitChoice, k, 0, r);
            static uint32_t told[3];
            if (told[k] != g_opt_text[k]) {
                told[k] = g_opt_text[k];
                fprintf(stderr, "[MENUMOUSE] choice %d drawn at %.0f %.0f - %.0f %.0f\n", k, r[0], r[1], r[2], r[3]);
            }
        }
}
static int g_scr_draw;
static int g_accept_n;
static int g_load_texts, g_load_boxes;
static int g_lang_n;
static uint32_t g_text_from;
enum { kLoadLines = 32 };
static struct { float r[4]; uint32_t colour; } g_load[kLoadLines];
static int g_load_n;
static ULONGLONG g_load_ms;
static void game_text_hit(void)
{
    float r[4];
    if (!tb_end(r)) return;
    choice_hit(r);
    if (g_scr_draw == 2 && g_text_from == 0x00021191u) hit_add(kHitLang, g_lang_n++, 0, r);
    if (g_scr_draw == 6 && g_text_from == 0x00020D16u) hit_add(kHitAccept, g_accept_n++, 0, r);
    if (g_scr_draw == 3) g_load_boxes++;
    if (g_close_book) hit_add(kHitPromptA, 0, 0, r);
    if (g_text_from == 0x00039390u || g_text_from == 0x00039567u) hit_add(kHitTrade, 1, 0, r);
    if (g_text_from == 0x00039402u || g_text_from == 0x000395D9u) hit_add(kHitTrade, 0, 0, r);
    if (g_close_rem) hit_add(kHitPromptB, 0, 0, r);
    if (g_scr_draw && g_last_y >= 380.0f) {
        if (g_last_x < 250.0f) hit_add(kHitPromptA, 0, 0, r);
        else if (g_last_x > 400.0f) hit_add(kHitPromptB, 0, 0, r);
    }
    if ((g_scr_draw == 3 || g_scr_draw == 4) && g_load_n < kLoadLines) {
        memcpy(g_load[g_load_n].r, r, sizeof r);
        g_load[g_load_n++].colour = MEM32(0x0036A8DCu);
    }
    if (g_pause_draw && MEM32(kPState) == kPSure) {
        static uint32_t yes, no;
        if (!yes) yes = game_text(kKeyYes), no = game_text(kKeyNo);
        for (int k = 0; k < 2; k++) {
            if (yes && g_text_arg[k] == yes) hit_add(kHitAsk, 1, 0, r);
            if (no && g_text_arg[k] == no) hit_add(kHitAsk, 0, 0, r);
        }
    }
    if (g_in_menu && !g_ask) {
        const float k = (g_last_y - (wide_mode() ? 310.0f : 295.0f)) / row_step();
        const int i = (int)floorf(k + 0.5f);
        if (fabsf(k - (float)i) < 0.01f && i >= 0 && i < kRows) hit_add(kHitMain, i, 1, r);
    }
    if (pause_rows_drawing() && g_ppm.page == kPcClosed) {
        const int i = pause_row_at(g_last_y);
        if (i >= 0) hit_add(kHitPause, pause_slot(i), 0, r);
    }
    if (g_opt_draw && g_opm.page == kPcClosed && on_row(g_last_y, kOY0Px, kOStepPx, kOptRows))
        hit_add(kHitOpt, (int)floorf((g_last_y - kOY0Px) / kOStepPx + 0.5f), 1, r);
    if (g_last_y >= 380.0f) {
        if (g_pause_draw) hit_add(kHitPromptA, 0, 0, r);
        else if ((g_in_menu || g_opt_draw) && g_last_x < 250.0f) hit_add(kHitPromptA, 0, 1, r);
        else if ((g_in_menu || g_opt_draw) && g_last_x > 400.0f) hit_add(kHitPromptB, 0, 1, r);
    }
}
void sub_00169A40(void)
{
    if (g_in_menu && g_ask && !(g_last_x == 320.0f && g_last_y == 423.0f)) {
        g_esp += 4;
        return;
    }
    if (g_pause_draw && g_pause_ask && g_last_x == 320.0f && g_last_y == 200.0f)
        ARG(0) = ask_text();
    if (pause_rows_drawing() && settings_on() && g_ppm.page == kPcClosed) {
        int i = pause_row_at(g_last_y);
        if (i >= 0) {
            const float *c = pause_ease_col(pause_slot(i));
            uint32_t a[4] = {fb(c[0]), fb(c[1]), fb(c[2]), fb(c[3])};
            call_guest(sub_00168D90, 4, a);
        }
    }
    int pause_last = g_pause_draw && MEM32(kPState) == kPList && g_last_y == 90.0f + kPStepPx * (kPRows - 1) &&
                     (g_last_x == 90.0f || g_last_x == 128.0f);
    int opt_last = g_opt_draw && g_last_y == kOY0Px + kOStepPx * (kOptRows - 1);
    int hide = (g_pause_draw && g_ppm.page != kPcClosed && MEM32(kPState) == kPList &&
                (g_last_x == 90.0f || g_last_x == 128.0f) && on_row(g_last_y, 90.0f, kPStepPx, kPRows)) ||
               (g_opt_draw && g_opm.page != kPcClosed && on_row(g_last_y, kOY0Px, kOStepPx, kOptRows));
    if (pause_last || opt_last) {
        float x = g_last_x;
        uint32_t s_esp = g_esp;
        if (!hide) {
            g_text_arg[0] = ARG(0), g_text_arg[1] = ARG(1);
            tb_begin();
            sub_00169A40_gen();
            game_text_hit();
        } else {
            g_esp += 4;
        }
        uint32_t ret_esp = g_esp;
        g_esp = s_esp;
        g_last_x = x;
        uint32_t state[TEXT_STATE_N + 2];
        text_state(state, 0);
        if (pause_last) pause_row();
        else options_rows(x);
        text_state(state, 1);
        g_esp = ret_esp;
        return;
    }
    if (hide) {
        g_esp += 4;
        return;
    }
    g_text_arg[0] = ARG(0), g_text_arg[1] = ARG(1), g_text_from = MEM32(g_esp);
    if (g_scr_draw == 3) g_load_texts++;
    tb_begin();
    sub_00169A40_gen();
    game_text_hit();
}

static void ptr_diag(int kind, const char *name)
{
    static ULONGLONG lasts[32];
    static uint32_t seqs[32];
    ULONGLONG *last = &lasts[kind & 31];
    uint32_t *last_seq = &seqs[kind & 31];
    float fx = 0, fy = 0;
    uint32_t seq = 0;
    const ULONGLONG now = GetTickCount64();
    if (now - *last < 1000 || !app_MenuPointer(&fx, &fy, &seq) || seq == *last_seq) return;
    *last = now, *last_seq = seq;
    char boxes[256];
    int n = 0, k = 0;
    boxes[0] = 0;
    for (int i = 0; i < kHitMax && k < 3; i++) {
        const HitBox *h = &g_hits[i];
        if (h->kind != kind || now - h->ms > 150) continue;
        k++;
        n += snprintf(boxes + n, sizeof boxes - (size_t)n, " [%d: units %.0f-%.0f x %.0f-%.0f, frame x %.3f-%.3f y %.3f-%.3f]",
                      h->index, h->r[0], h->r[2], h->r[1], h->r[3], hit_fx(h->r[0], h->title), hit_fx(h->r[2], h->title),
                      (14.0f + 0.9417f * h->r[1]) / 480.0f, (14.0f + 0.9417f * h->r[3]) / 480.0f);
        if (n >= (int)sizeof boxes) break;
    }
    fprintf(stderr, "[MENUMOUSE] %s: pointer at frame %.3f %.3f;%s\n", name, fx, fy, k ? boxes : " no boxes");
}

extern void sub_00169630_gen(void);
void sub_00169630(void)
{
    const uint32_t from = MEM32(g_esp);
    if ((from == 0x00022A54u || from == 0x00022AB7u) && !g_tb_on) {
        const int slot = (int)g_ebp;
        float r[4];
        tb_begin();
        sub_00169630_gen();
        if (tb_end(r) && slot >= 0 && slot < 3) {
            hit_add(kHitSave, slot, 0, r);
            static int told[3];
            if (!told[slot]++)
                fprintf(stderr, "[MENUMOUSE] save slot %d drawn at %.0f %.0f - %.0f %.0f\n", slot, r[0], r[1], r[2], r[3]);
        }
        return;
    }
    sub_00169630_gen();
}

extern void sub_00020E00_gen(void);
void sub_00020E00(void)
{
    g_menu_ms = GetTickCount64();
    g_scr_draw = 2, g_lang_n = 0;
    sub_00020E00_gen();
    g_scr_draw = 0;
    {
        static ULONGLONG last;
        const ULONGLONG now = GetTickCount64();
        if (now - last > 1000)
            fprintf(stderr, "[MENUMOUSE] languages: %d rows with boxes, %u languages, chosen %d\n", g_lang_n,
                    MEM32(0x003253A0u), (int32_t)MEM32(0x00322DCCu));
        last = now;
    }
    ptr_diag(kHitLang, "languages");
    int moved = 0;
    const int a = ptr_frame(kHitLang, &moved);
    if (moved && a != kNoHit && a >= 0 && (uint32_t)a < MEM32(0x003253A0u) && (int32_t)MEM32(0x00322DCCu) != a) {
        MEM32(0x00322DCCu) = (uint32_t)a;
        MEMF(0x00322DB0u) = MEMF(0x001FB5A0u);
        sound(kSndMove);
        fprintf(stderr, "[MENUMOUSE] language %d picked with the pointer\n", a);
    }
}

extern void sub_00020900_gen(void);
void sub_00020900(void)
{
    g_menu_ms = GetTickCount64();
    g_scr_draw = 6, g_accept_n = 0;
    sub_00020900_gen();
    g_scr_draw = 0;
    ptr_diag(kHitAccept, "accept changes");
    int moved = 0;
    const int a = ptr_frame(kHitAccept, &moved);
    if (moved && a != kNoHit && a >= 0 && a < g_accept_n && (int32_t)MEM32(0x00325338u) != a) {
        MEM32(0x00325338u) = (uint32_t)a;
        sound(kSndMove);
    }
}

extern void sub_0001D610_gen(void);
void sub_0001D610(void)
{
    g_opt_text[0] = ARG(1), g_opt_text[1] = ARG(2), g_opt_text[2] = ARG(3), g_opt_ms = GetTickCount64();
    g_opt_n = !g_opt_text[0] ? 0 : !g_opt_text[1] ? 1 : !g_opt_text[2] ? 2 : 3;
    sub_0001D610_gen();
}
extern void sub_00050550_gen(void);
void sub_00050550(void)
{
    const uint32_t words = ARG(0);
    int k = -1;
    if (GetTickCount64() - g_opt_ms < 100)
        for (int i = 0; i < 3; i++)
            if (g_opt_text[i] && words == g_opt_text[i]) k = i;
    {
        static ULONGLONG last;
        if (g_opt_n > 0 && GetTickCount64() - g_opt_ms < 100 && GetTickCount64() - last > 2000) {
            last = GetTickCount64();
            fprintf(stderr, "[MENUMOUSE] message box words %08X: option %d\n", words, k);
        }
    }
    const int was = g_cur_opt;
    g_cur_opt = k;
    sub_00050550_gen();
    g_cur_opt = was;
}
extern void sub_000F11D0_gen(void);
void sub_000F11D0(void)
{
    g_opt_text[0] = ARG(1), g_opt_text[1] = ARG(2), g_opt_text[2] = ARG(3), g_opt_ms = GetTickCount64();
    g_opt_n = !g_opt_text[0] ? 0 : !g_opt_text[1] ? 1 : !g_opt_text[2] ? 2 : 3;
    {
        static ULONGLONG last;
        if (GetTickCount64() - last > 2000) {
            last = GetTickCount64();
            fprintf(stderr, "[MENUMOUSE] message box: options %08X %08X %08X, [0x325380] %d\n", g_opt_text[0],
                    g_opt_text[1], g_opt_text[2], (int32_t)MEM32(0x00325380u));
        }
    }
    sub_000F11D0_gen();
}
static void screen_choices_pointer(const char *what)
{
    ptr_diag(kHitSave, what);
    ptr_diag(kHitChoice, what);
    int moved = 0, moved2 = 0;
    const int slot = ptr_frame(kHitSave, &moved);
    if (slot != kNoHit) {
        const int sel = (int32_t)MEM32(0x00325370u);
        if (moved && slot >= 0 && slot < 3 && slot != sel) {
            MEM32(0x00325370u) = (uint32_t)slot;
            sound(kSndMove);
            fprintf(stderr, "[MENUMOUSE] %s: save [0x325370] %d -> %d with the pointer\n", what, sel, slot);
        }
        return;
    }
    const int h = ptr_frame(kHitChoice, &moved2);
    const int sel = (int32_t)MEM32(0x00325380u);
    if (moved2 && h != kNoHit && h >= 0 && h < g_opt_n && h != sel) {
        MEM32(0x00325380u) = (uint32_t)h;
        sound(kSndMove);
        fprintf(stderr, "[MENUMOUSE] %s: option [0x325380] %d -> %d with the pointer\n", what, sel, h);
    }
}

static int g_choice_n;
__attribute__((unused)) static void line_choices(const char *what)
{
    const int sel = (int32_t)MEM32(0x00325380u);
    int cand[kLoadLines], nc = 0;
    float hmin = 1e9f;
    for (int i = 0; i < g_load_n; i++) {
        const float h = g_load[i].r[3] - g_load[i].r[1];
        if (h > 0 && h < hmin) hmin = h;
    }
    for (int i = 0; i < g_load_n; i++)
        if (g_load[i].r[3] - g_load[i].r[1] >= hmin * 1.4f && g_load[i].r[2] - g_load[i].r[0] >= 12.0f) cand[nc++] = i;
    if (nc == 0)
        for (int i = 0; i < g_load_n; i++)
            if (g_load[i].r[2] - g_load[i].r[0] >= 12.0f) cand[nc++] = i;
    int lit = -1, lit_sum = -1;
    for (int a = 0; a < nc; a++) {
        const uint32_t c = g_load[cand[a]].colour;
        const int sum = (int)(c & 0xFF) + (int)(c >> 8 & 0xFF) + (int)(c >> 16 & 0xFF) + (int)(c >> 24 & 0xFF);
        if (sum > lit_sum) lit_sum = sum, lit = cand[a];
    }
    uint32_t common = 0;
    int common_n = 0;
    for (int a = 0; a < nc; a++) {
        if (cand[a] == lit) continue;
        int c = 0;
        for (int b = 0; b < nc; b++) c += cand[b] != lit && g_load[cand[b]].colour == g_load[cand[a]].colour;
        if (c > common_n) common_n = c, common = g_load[cand[a]].colour;
    }
    int rows[kLoadLines], nr = 0;
    for (int a = 0; a < nc; a++)
        if (cand[a] == lit || (common_n > 0 && g_load[cand[a]].colour == common)) rows[nr++] = cand[a];
    for (int a = 0; a < nr; a++)
        for (int b = a + 1; b < nr; b++) {
            const float *ra = g_load[rows[a]].r, *rb = g_load[rows[b]].r;
            const int same_line = fabsf(ra[1] - rb[1]) < 6.0f;
            if ((same_line && rb[0] < ra[0]) || (!same_line && rb[1] < ra[1])) {
                const int t = rows[a];
                rows[a] = rows[b], rows[b] = t;
            }
        }
    int lit_at = -1;
    for (int a = 0; a < nr; a++)
        if (rows[a] == lit) lit_at = a;
    {
        static int told_n = -1, told_lit = -2;
        if (nr != told_n || lit_at != told_lit) {
            told_n = nr, told_lit = lit_at;
            fprintf(stderr, "[MENUMOUSE] %s: %d lines, %d choices, the chosen one %d of them, [0x325380] %d\n",
                    what, g_load_n, nr, lit_at, sel);
        }
    }
    const int offset = lit_at - sel;
    if (lit_at >= 0 && sel >= 0 && offset >= 0)
        for (int a = offset; a < nr; a++) {
            float r[4];
            memcpy(r, g_load[rows[a]].r, sizeof r);
            for (int i = 0; i < g_load_n; i++) {
                const float *q = g_load[i].r;
                const float next = a + 1 < nr && g_load[rows[a + 1]].r[1] > r[1] + 6.0f ? g_load[rows[a + 1]].r[1] : 1e9f;
                if (q[1] >= r[3] - 2.0f && q[3] <= next && q[1] - r[3] < 30.0f) {
                    if (q[0] < r[0]) r[0] = q[0];
                    if (q[2] > r[2]) r[2] = q[2];
                    if (q[3] > r[3]) r[3] = q[3];
                }
            }
            hit_add(kHitLoad, a - offset, 0, r);
        }
    {
        static ULONGLONG last;
        const ULONGLONG now = GetTickCount64();
        if (now - last > 1000)
            fprintf(stderr, "[MENUMOUSE] %s: text draws %d, boxes %d, vertices %u\n", what, g_load_texts, g_load_boxes,
                    g_vtx_calls);
        last = now;
    }
    g_choice_n = lit_at >= 0 && sel >= 0 && offset >= 0 ? nr - offset : 0;
    g_load_n = 0;
}
__attribute__((unused)) static void line_choices_pointer(const char *what)
{
    ptr_diag(kHitLoad, what);
    int moved = 0;
    const int h = ptr_frame(kHitLoad, &moved);
    const int sel = (int32_t)MEM32(0x00325380u);
    if (moved && h != kNoHit && h >= 0 && h < g_choice_n && h != sel) {
        MEM32(0x00325380u) = (uint32_t)h;
        sound(kSndMove);
    }
}
extern void sub_000213C0_gen(void);
void sub_000213C0(void)
{
    g_menu_ms = g_load_ms = GetTickCount64();
    g_scr_draw = 3;
    sub_000213C0_gen();
    g_scr_draw = 0;
    screen_choices_pointer("load game");
}
extern void sub_0001F010_gen(void);
void sub_0001F010(void)
{
    g_menu_ms = GetTickCount64();
    g_scr_draw = 4;
    sub_0001F010_gen();
    g_scr_draw = 0;
    screen_choices_pointer("accept changes");
}

static void menu_row(int i, uint32_t text, float col[4], float *scale, int lit, float d)
{
    float target[4] = {0.2f - d * 0.02f, 0.64f - d * 0.0833333f, 0.99f - d * 0.0666667f, 0.95f - d * 0.1f};
    for (int k = 0; k < 4; k++) col[k] = ease(col[k], lit ? 1.0f : target[k]);
    float step = bf(MEM32(kFrameTime)) * 0.01f, top = MEM32(kMode) == 2 ? 1.15f : 1.4f;
    *scale += lit ? step : -step;
    if (*scale > top) *scale = top;
    if (*scale < 1.0f) *scale = 1.0f;
    float x = (MEM32(kMode) == 2 ? 392.0f : 400.0f) - kRowStepX * (i - 1) + kRowsRight;
    float y = (wide_mode() ? 310.0f : 295.0f) + row_step() * (i - 1);
    set_align(0, 1);
    draw_text(col, *scale, x, y, text);
    if (i == kQuitRow && !g_ask && g_tb_ok) hit_add(kHitMain, i, 1, g_tb_last);
    if (g_ask && (i == 2 || i == 3) && g_tb_ok) hit_add(kHitAsk, i == 2, 1, g_tb_last);
}

void sub_0001C380(void)
{
    g_menu_ms = g_title_ms = GetTickCount64();
    if (!enabled()) {
        sub_0001C380_gen();
        return;
    }
    uint32_t s_esp = g_esp;
    g_in_menu = 1;
    sub_0001C380_gen();
    g_in_menu = 0;
    uint32_t ret_esp = g_esp;
    g_esp = s_esp;

    int sel = (int32_t)MEM32(kRow);
    uint32_t text = quit_text();
    if (g_ask) {
        static const float white[4] = {1, 1, 1, 1};
        uint32_t q = ask_text(), yes = game_text(kKeyYes), no = game_text(kKeyNo);
        if (q) {
            set_align(0, 1);
            draw_text(white, 1.0f, (MEM32(kMode) == 2 ? 392.0f : 400.0f) + kRowsRight, (wide_mode() ? 310.0f : 295.0f), q);
        }
        if (yes) menu_row(2, yes, g_ask_col[0], &g_ask_scale[0], g_ask_yes, 1);
        if (no) menu_row(3, no, g_ask_col[1], &g_ask_scale[1], !g_ask_yes, 1);
    } else if (text) {
        float d = (float)(sel > kQuitRow ? sel - kQuitRow : kQuitRow - sel);
        menu_row(kQuitRow, text, g_col, &g_scale, sel == kQuitRow, d);
    }
    if (g_ask || text) {
        set_align(1, 0);
        uint32_t col0[4] = {fb(0.75f), fb(0.75f), 0, fb(1.0f)};
        call_guest(sub_00168D90, 4, col0);
        uint32_t sc0[1] = {fb(0.9f)};
        call_guest(sub_00168E60, 1, sc0);
    }
    g_esp = ret_esp;
}

extern int app_GameOptRows(int page);
extern const char *app_GameOptLabel(int page, int row);
extern const char *app_GameOptValue(int page, int row);
extern void app_GameOptStep(int page, int row, int dir);
extern void app_GameOptLeave(int page);
extern int app_GameOptChoices(int page, int row, int *current);
extern const char *app_GameOptChoice(int index);
extern void app_GameOptPick(int page, int row, int index);

static int settings_on(void)
{
    static int on = -1;
    if (on < 0) {
        const char *e = getenv("RECOMP_SETTINGS_ITEM");
        on = !(e && *e == '0');
    }
    return on;
}

static void pc_close(PcMenu *m)
{
    if (m->page >= 0) app_GameOptLeave(m->page);
    m->page = kPcClosed;
    m->sel = m->top = m->list_sel = 0;
    m->dd.open = 0;
}

static void pc_open(PcMenu *m)
{
    m->page = kPcList;
    m->sel = m->top = m->list_sel = 0;
    fprintf(stderr, "[MENU] PC Settings\n");
}

enum { kSlots = 48, kSlotChars = 64 };
static uint32_t g_slot_va[kSlots];
static int g_slot_next;

static uint32_t slot_text(const char *s)
{
    int i = g_slot_next++ % kSlots;
    if (!g_slot_va[i]) g_slot_va[i] = xbox_HeapAlloc(kSlotChars, 16);
    uint32_t va = g_slot_va[i];
    if (!va) return 0;
    int n = 0;
    for (; s && s[n] && n < kSlotChars - 1; n++) MEM8(va + (uint32_t)n) = (uint8_t)s[n];
    MEM8(va + (uint32_t)n) = 0;
    return va;
}

static uint32_t pc_text(void)
{
    static uint32_t va;
    return guest_text("PC Settings", &va);
}

static void draw_words(const float col[4], float scale, float x, float y, uint32_t text)
{
    static uint32_t fmt_va;
    uint32_t fmt = guest_text("%s", &fmt_va);
    if (!fmt || !text) return;
    uint32_t c[4] = {fb(col[0]), fb(col[1]), fb(col[2]), fb(col[3])};
    call_guest(sub_00168D90, 4, c);
    uint32_t sc[1] = {fb(scale)};
    call_guest(sub_00168E60, 1, sc);
    uint32_t pos[2] = {fb(x), fb(y)};
    call_guest(sub_00168D70_gen, 2, pos);
    uint32_t t[2] = {fmt, text};
    tb_begin();
    call_guest(sub_00169A40_gen, 2, t);
    g_tb_ok = tb_end(g_tb_last);
}

static int pressed_left(void) { return pad(kLeft) != 0 || pad(kStickX) == -1; }
static int pressed_right(void) { return pad(kRight) != 0 || pad(kStickX) == 1; }

static void pc_sound(const PcMenu *m, int kind)
{
    if (m->in_pause) {
        uint32_t a[1] = {(uint32_t)kind};
        call_guest(sub_000306C0, 1, a);
        return;
    }
    sound(kind == 0 ? kSndMove : kind == 1 ? kSndConfirm : kSndBack);
}

static void pc_input(PcMenu *m, int shown, float y0, float step)
{
    int n = app_GameOptRows(m->page);
    int down = pressed_down(), up = pressed_up(), left = pressed_left(), right = pressed_right();
    PcDrop *dd = &m->dd;
    {
        int moved = 0;
        const int hit = ptr_frame(dd->open ? kHitDrop : kHitPc, &moved);
        const int wheel = app_MenuWheelTake();
        int *sel = dd->open ? &dd->sel : &m->sel, *top = dd->open ? &dd->top : &m->top;
        const int count = dd->open ? dd->n : n;
        if (wheel && count > shown) {
            *top -= wheel;
            if (*top > count - shown) *top = count - shown;
            if (*top < 0) *top = 0;
            if (*sel < *top) *sel = *top;
            if (*sel > *top + shown - 1) *sel = *top + shown - 1;
        }
        static int resel;
        if (wheel) resel = 4;
        const int again = resel > 0;
        if (resel > 0) resel--;
        if ((moved || again) && hit != kNoHit && hit >= *top && hit < *top + shown && hit < count && hit != *sel) {
            *sel = hit;
            if (!m->in_pause || app_PauseHoverSound()) pc_sound(m, 0);
        }
    }
    if (dd->open) {
        if (up && !down) {
            if (dd->sel > 0) dd->sel--, pc_sound(m, 0);
        } else if (down) {
            if (dd->sel < dd->n - 1) dd->sel++, pc_sound(m, 0);
        }
        if (pad(kConfirmA) != 0) {
            pc_sound(m, 1);
            int cur = 0;
            if (app_GameOptChoices(m->page, dd->row, &cur) == dd->n) app_GameOptPick(m->page, dd->row, dd->sel);
            fprintf(stderr, "[MENU] %s: '%s' chosen from the list (now '%s')\n", app_GameOptLabel(m->page, dd->row),
                    dd->items[dd->sel], app_GameOptValue(m->page, dd->row));
            dd->open = 0;
        } else if (pad(kBack) != 0) {
            pc_sound(m, 2);
            dd->open = 0;
        }
        if (dd->sel < dd->top) dd->top = dd->sel;
        if (dd->sel >= dd->top + shown) dd->top = dd->sel - shown + 1;
        g_scroll.up = dd->open && dd->top > 0, g_scroll.down = dd->open && dd->top + shown < dd->n;
        g_scroll.fy = (14.0f + 0.9417f * (y0 + step * (float)shown + step * 0.6f)) / 480.0f, g_scroll.ms = GetTickCount64();
    g_scroll.fx = m->in_pause ? 0.80f : 0.85f;
        return;
    }
    if (up && !down) {
        if (m->sel > 0) m->sel--, pc_sound(m, 0);
    } else if (down) {
        if (m->sel < n - 1) m->sel++, pc_sound(m, 0);
    }
    if (m->page >= 0 && (left || right) && !(left && right)) {
        char before[kDdChars];
        snprintf(before, sizeof before, "%s", app_GameOptValue(m->page, m->sel));
        app_GameOptStep(m->page, m->sel, left ? -1 : 1);
        pc_sound(m, 0);
        fprintf(stderr, "[MENU] %s: %s (pad left %d right %d stick x %d): '%s' -> '%s'\n",
                app_GameOptLabel(m->page, m->sel), left ? "left" : "right", pad(kLeft), pad(kRight), pad(kStickX),
                before, app_GameOptValue(m->page, m->sel));
    }
    if (pad(kConfirmA) != 0) {
        pc_sound(m, 1);
        if (m->page == kPcList) {
            m->list_sel = m->sel;
            m->page = m->sel;
            m->sel = m->top = 0;
        } else {
            int cur = 0, k = app_GameOptChoices(m->page, m->sel, &cur);
            if (k > 2) {
                dd->open = 1, dd->row = m->sel, dd->n = k > kDdMax ? kDdMax : k;
                dd->sel = cur < dd->n ? cur : 0;
                dd->top = 0;
                for (int i = 0; i < dd->n; i++) snprintf(dd->items[i], kDdChars, "%s", app_GameOptChoice(i));
                if (dd->sel >= dd->top + shown) dd->top = dd->sel - shown + 1;
                fprintf(stderr, "[MENU] %s: the list of its %d choices opened (at '%s')\n",
                        app_GameOptLabel(m->page, m->sel), k, dd->items[dd->sel]);
            } else {
                app_GameOptStep(m->page, m->sel, 1);
            }
        }
    } else if (pad(kBack) != 0) {
        pc_sound(m, 2);
        if (m->page >= 0) {
            app_GameOptLeave(m->page);
            m->page = kPcList;
            m->sel = m->list_sel;
            m->top = 0;
        } else {
            pc_close(m);
            return;
        }
    }
    n = app_GameOptRows(m->page);
    if (m->sel >= n) m->sel = n - 1;
    if (m->sel < 0) m->sel = 0;
    if (m->sel < m->top) m->top = m->sel;
    if (m->sel >= m->top + shown) m->top = m->sel - shown + 1;
    g_scroll.up = m->top > 0, g_scroll.down = m->top + shown < n;
    g_scroll.fy = (14.0f + 0.9417f * (y0 + step * (float)shown + step * 0.6f)) / 480.0f, g_scroll.ms = GetTickCount64();
    g_scroll.fx = m->in_pause ? 0.80f : 0.85f;
    if (m->page >= 0 && (m->hint_page != m->page || m->hint_row != m->sel)) {
        int cur = 0;
        m->hint_page = m->page, m->hint_row = m->sel;
        m->hint_list = app_GameOptChoices(m->page, m->sel, &cur) > 2;
    }
}

typedef struct { float col[4], scale; } Ease;
static void ease_row(Ease *e, int lit, float d, float top)
{
    float target[4] = {0.2f - d * 0.02f, 0.64f - d * 0.0833333f, 0.99f - d * 0.0666667f, 0.95f - d * 0.1f};
    for (int k = 0; k < 4; k++) {
        float t = lit ? 1.0f : target[k];
        if (t < 0.1f) t = 0.1f;
        e->col[k] = ease(e->col[k], t);
    }
    float step = bf(MEM32(kFrameTime)) * 0.01f;
    if (call_guest(sub_0002A7C0, 0, NULL) == 11 && top > 1.15f) top = 1.15f;
    if (step <= 0.0f) step = 0.02f;
    e->scale += lit ? step : -step;
    if (e->scale > top) e->scale = top;
    if (e->scale < 1.0f) e->scale = 1.0f;
}

enum { kValueGap = 300, kPagePullLeft = 24 };
enum { kValueRight = 165, kLabelPullLeft = 32 };
static Ease g_page_ease[2][16];
static void pc_draw(const PcMenu *m, Ease *ease_rows, float x, float vx, float y0, float step, int shown)
{
    static const float head[4] = {1.0f, 0.86f, 0.45f, 1.0f}, note[4] = {0.6f, 0.7f, 0.85f, 0.95f};
    int n = app_GameOptRows(m->page);
    const PcDrop *dd = &m->dd;
    const int right = m->in_pause;
    const float vr = right ? vx + (float)kValueRight : vx;
    if (right) x -= (float)kLabelPullLeft;
    set_align(0, 1);
    uint32_t sh[2] = {4, 5};
    call_guest(sub_00168DF0, 2, sh);
    char title[kSlotChars];
    if (m->page >= 0)
        snprintf(title, sizeof title, "PC Settings: %s", app_GameOptLabel(kPcList, m->page));
    else
        snprintf(title, sizeof title, "PC Settings");
    if (n > shown) {
        size_t l = strlen(title);
        snprintf(title + l, sizeof title - l, "   %d of %d", m->sel + 1, n);
    }
    draw_words(head, 1.0f, x, y0, slot_text(title));
    int restart = 0;
    for (int i = 0; i < shown && m->top + i < n && i < 16; i++) {
        int r = m->top + i;
        Ease *e = &ease_rows[i];
        int d = r > m->sel ? r - m->sel : m->sel - r;
        ease_row(e, r == m->sel, (float)(d > 2 ? 2 : d), 1.2f);
        char words[kSlotChars];
        snprintf(words, sizeof words, "%s", app_GameOptLabel(m->page, r));
        size_t len = strlen(words);
        if (len && words[len - 1] == '*') {
            words[--len] = 0;
            while (len && words[len - 1] == ' ') words[--len] = 0;
            if (r == m->sel) restart = 1;
        }
        float y = y0 + step * (float)(i + 1);
        draw_words(e->col, e->scale, x, y, slot_text(words));
        if (g_tb_ok && !dd->open) hit_add(kHitPc, r, !m->in_pause, g_tb_last);
        if (m->page >= 0 && !dd->open) {
            set_align(right ? 2 : 0, 1);
            draw_words(e->col, e->scale, vr, y, slot_text(app_GameOptValue(m->page, r)));
            if (g_tb_ok) hit_add(kHitPc, r, !m->in_pause, g_tb_last);
            set_align(0, 1);
        }
    }
    if (m->page >= 0 && dd->open) {
        set_align(right ? 2 : 0, 1);
        for (int i = 0; i < shown && dd->top + i < dd->n; i++) {
            const int c = dd->top + i, d = c > dd->sel ? c - dd->sel : dd->sel - c;
            const float dc = (float)(d > 2 ? 2 : d);
            float col[4] = {0.2f - dc * 0.02f, 0.64f - dc * 0.0833333f, 0.99f - dc * 0.0666667f, 0.95f - dc * 0.1f};
            if (!d) col[0] = col[1] = col[2] = col[3] = 1.0f;
            draw_words(col, d ? 1.0f : 1.2f, vr, y0 + step * (float)(i + 1), slot_text(dd->items[c]));
            if (g_tb_ok) hit_add(kHitDrop, c, !m->in_pause, g_tb_last);
        }
        set_align(0, 1);
    }
    int notes = 0;
    if (restart) {
        float y = y0 + step * (float)(shown + 1 + notes++);
        draw_words(note, 0.85f, x, y, slot_text("Takes effect the next time the game starts"));
    }
}

void sub_0001F5D0(void)
{
    if (!settings_on()) {
        sub_0001F5D0_gen();
        return;
    }
    if (!g_opt_entered) {
        g_opt_entered = 1;
        pc_close(&g_opm);
        MEM32(kRow) = (uint32_t)-1;
    }
    int idle = !MEM8(kTransIn) && !MEM8(kBusy);
    if (g_opm.page != kPcClosed) {
        if (idle) pc_input(&g_opm, kOptRows, 114.0f, kOStepPx);
        if (g_opm.page == kPcClosed) MEM32(kRow) = (uint32_t)-1;
        g_esp += 4;
        return;
    }
    if (idle) {
        int moved = 0, r = ptr_frame(kHitOpt, &moved);
        if (moved && r != kNoHit && r >= -1 && (int32_t)MEM32(kRow) != r) {
            MEM32(kRow) = (uint32_t)r;
            sound(kSndMove);
        }
    }
    if ((int32_t)MEM32(kRow) == -1 && idle && pad(kConfirmA) != 0) {
        sound(kSndConfirm);
        pc_open(&g_opm);
        g_esp += 4;
        return;
    }
    int before = (int32_t)MEM32(kRow), down = pressed_down(), up = pressed_up();
    sub_0001F5D0_gen();
    int after = (int32_t)MEM32(kRow);
    if (MEM32(kScreenNow) == kOptScreen && before >= 0 &&
        ((down && before == kOptRows - 1 && after == 0) || (up && !down && before == 0 && after == kOptRows - 1)))
        MEM32(kRow) = (uint32_t)-1;
}

static int g_opt_lines;
int hpps_TitleOptionsDrawing(void) { return g_opt_lines; }
static void sub_0001FEB0_body(void);
void sub_0001FEB0(void)
{
    g_opt_lines = 1;
    sub_0001FEB0_body();
    g_opt_lines = 0;
}
static void sub_0001FEB0_body(void)
{
    g_menu_ms = g_title_ms = GetTickCount64();
    if (!settings_on()) {
        sub_0001FEB0_gen();
        return;
    }
    uint32_t step = MEM32(kOptStep), y0 = MEM32(kOptY0);
    MEM32(kOptStep) = fb(kOStepPx);
    MEM32(kOptY0) = fb(kOY0Px);
    g_opt_draw = 1;
    g_slot_next = 0;
    sub_0001FEB0_gen();
    g_opt_draw = 0;
    MEM32(kOptStep) = step;
    MEM32(kOptY0) = y0;
}

static Ease g_opt_pc_ease = {{0.2f, 0.64f, 0.99f, 0.95f}, 1.0f};
static void options_rows(float last_x)
{
    float x0 = 120.0f - (last_x == 130.0f ? 12.0f : 0.0f);
    if (g_opm.page != kPcClosed) {
        pc_draw(&g_opm, g_page_ease[0], 90.0f, 90.0f + kValueGap, 114.0f, kOStepPx, kOptRows);
        return;
    }
    int sel = (int32_t)MEM32(kRow);
    ease_row(&g_opt_pc_ease, sel == -1, (float)(sel + 1), 1.4f);
    set_align(0, 1);
    uint32_t sh[2] = {4, 5};
    call_guest(sub_00168DF0, 2, sh);
    draw_text(g_opt_pc_ease.col, g_opt_pc_ease.scale, x0, 114.0f, pc_text());
    if (g_tb_ok) hit_add(kHitOpt, -1, 1, g_tb_last);
}

void sub_000307F0(void)
{
    if (!enabled()) {
        sub_000307F0_gen();
        return;
    }
    uint32_t state = MEM32(kPState);
    if (state != kPList && g_ppm.page != kPcClosed) pc_close(&g_ppm);
    if (state == kPList && g_ppm.page != kPcClosed) {
        pc_input(&g_ppm, kPQuitRow, 90.0f, kPStepPx);
        if (g_ppm.page == kPcClosed) MEM32(kPRow) = kPPcRow;
        g_esp += 4;
        return;
    }
    if (state == kPList) {
        int moved = 0;
        const int slot = ptr_frame(kHitPause, &moved);
        const int r = slot != kNoHit && slot >= 0 ? pause_row_of_slot(slot) : -1;
        if (moved && r >= 0 && (int32_t)MEM32(kPRow) != r) {
            MEM32(kPRow) = (uint32_t)r;
            if (app_PauseHoverSound()) pc_sound(&g_ppm, 0);
        }
    }
    int row = (int32_t)MEM32(kPRow);
    if (state != kPSure) g_pause_ask = 0;
    if (state == kPSure) {
        int moved = 0;
        const int a = ptr_frame(kHitAsk, &moved);
        if (moved && a != kNoHit && (int32_t)MEM32(kPYes) != a) {
            MEM32(kPYes) = (uint32_t)a;
            if (app_PauseHoverSound()) pc_sound(&g_ppm, 0);
        }
    }
    int confirm = pad(kConfirmA) != 0, down = pressed_down(), up = pressed_up();
    if (state == kPSure && g_pause_ask && confirm && MEM32(kPYes) == 1) {
        uint32_t a[1] = {1};
        call_guest(sub_000306C0, 1, a);
        quit_to_desktop();
    }
    if (state == kPList && row == kPPcRow && confirm && settings_on()) {
        uint32_t a[1] = {1};
        call_guest(sub_000306C0, 1, a);
        pc_open(&g_ppm);
        g_esp += 4;
        return;
    }
    sub_000307F0_gen();
    if (state != kPList || MEM32(kPState) != kPList) return;
    int after = (int32_t)MEM32(kPRow);
    if (row == kPQuitRow) {
        if (confirm) {
            MEM32(kPYes) = 0;
            MEM32(kPState) = kPSure;
            g_pause_ask = 1;
        } else if (after == kPQuitRow + 1) {
            MEM32(kPRow) = 0;
        } else if (after == kPPcRow) {
            MEM32(kPRow) = kPRows - 1;
        }
    } else if (row == kPPcRow) {
        if (after == kPPcRow + 1) MEM32(kPRow) = 2;
        else if (after == kPPcRow - 1) MEM32(kPRow) = 1;
    } else if (settings_on() && !confirm && ((row == 1 && after == 2) || (row == 2 && after == 1))) {
        MEM32(kPRow) = kPPcRow;
    } else if (!confirm && ((up && row == 0 && after == kPRows - 1) || (down && !up && row == kPRows - 1 && after == 0))) {
        MEM32(kPRow) = kPQuitRow;
    }
}

void sub_00030F00(void)
{
    g_pause_frame = g_frame;
    g_menu_ms = GetTickCount64();
    if (!enabled()) {
        sub_00030F00_gen();
        return;
    }
    uint32_t step = MEM32(kPStep), row = MEM32(kPRow);
    MEM32(kPStep) = fb(kPStepPx);
    if (g_ppm.page != kPcClosed) MEM32(kPRow) = (uint32_t)-1;
    g_pause_draw = 1;
    g_slot_next = 0;
    sub_00030F00_gen();
    g_pause_draw = 0;
    MEM32(kPStep) = step;
    MEM32(kPRow) = row;
}

static void pause_one(int r, uint32_t text)
{
    int k = r - kPPcRow, sel = (int32_t)MEM32(kPRow), lit = sel == r, slot = pause_slot(r);
    const float *col = pause_ease_col(slot);
    float dt = bf(MEM32(kPDt));
    if (dt == 0.0f) dt = 1.0f / 30.0f;
    float top = call_guest(sub_0002A7C0, 0, NULL) == 11 ? 1.2f : 1.4f;
    g_pscale[k] += lit ? dt * 4.0f : -dt * 4.0f;
    if (g_pscale[k] > top) g_pscale[k] = top;
    if (g_pscale[k] < 1.0f) g_pscale[k] = 1.0f;
    if (!text) return;
    set_align(0, 1);
    uint32_t sh[2] = {4, 5};
    call_guest(sub_00168DF0, 2, sh);
    draw_text(col, g_pscale[k], g_last_x, 90.0f + kPStepPx * (float)slot, text);
    if (g_tb_ok) hit_add(kHitPause, slot, 0, g_tb_last);
    if (lit) {
        static const float hint[4] = {0.183f, 0.596f, 0.85f, 1.0f};
        set_align(0, 1);
        uint32_t c[4] = {fb(hint[0]), fb(hint[1]), fb(hint[2]), fb(hint[3])};
        call_guest(sub_00168D90, 4, c);
        uint32_t sc[1] = {fb(1.0f)};
        call_guest(sub_00168E60, 1, sc);
        call_guest(sub_00030510, 0, NULL);
        uint32_t pos[2] = {fb(320.0f), fb(430.0f)};
        call_guest(sub_00168D70_gen, 2, pos);
        uint32_t t[1] = {game_text(kKeySelect)};
        if (t[0]) call_guest(sub_00169A40_gen, 1, t);
    }
}

static void pause_row(void)
{
    if (g_ppm.page != kPcClosed) {
        float x = g_last_x - kPagePullLeft;
        pc_draw(&g_ppm, g_page_ease[1], x, x + kValueGap, 90.0f, kPStepPx, kPQuitRow);
        return;
    }
    if (settings_on()) pause_one(kPPcRow, pc_text());
    pause_one(kPQuitRow, quit_text());
}

extern void sub_0002A790_gen(void);
void sub_0002A790(void)
{
#if HPPS_NTSC
    static const char *const names[] = {"english", "spanish"};
    static const uint32_t index[] = {0, 4};
#else
    static const char *const names[] = {"english", "french", "german", "spanish", "italian", "dutch", "swedish"};
    static const uint32_t index[] = {1, 2, 3, 4, 5, 6, 7};
#endif
    const char *e = getenv("RECOMP_LANGUAGE");
    if (MEM32(g_esp) == 0x00151D15u && e && *e) {
        for (uint32_t i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
            const char *a = e, *b = names[i];
            while (*a && (*a | 0x20) == *b) a++, b++;
            if (!*a && !*b) {
                fprintf(stderr, "[PORT] language: %s (index %u, the console's gave %u)\n", names[i], index[i],
                        MEM32(g_esp + 4));
                MEM32(g_esp + 4) = index[i];
                break;
            }
        }
    }
    sub_0002A790_gen();
}

extern int app_PromptsKbm(void);
extern const char *app_ButtonKeyLabel(int pad_input);

enum { kLabelMax = 16, kPromptCopies = 256, kQuoted = kLabelMax + 2 };

static const struct { const char *tag; int input, icon; } kPromptTags[] = {
    {"[[CROSS ICON]]", 0, 1},  {"[[CIRCLE ICON]]", 1, 1}, {"[[SQUARE ICON]]", 2, 1}, {"[[TRIANGLE ICON]]", 3, 1},
    {"[[R1 ICON]]", 7, 0},     {"[[L1 ICON]]", 4, 0},     {"[[R2 ICON]]", 5, 0},     {"[[SELECT ICON]]", 13, 1},
    {"[[START ICON]]", 12, 0},
};
static const struct { const char *word; int input; } kPromptWords[] = {
    {"A", 0}, {"B", 1}, {"X", 2}, {"Y", 3}, {"START", 12}, {"BACK", 13},
};

static struct { uint32_t src, copy, cap; char *orig; } g_prompt[kPromptCopies];
static int g_prompt_n, g_prompt_next;
static char g_prompt_sig[256];

static int lower_c(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
static int alnum_c(int c) { return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'); }

static int ends_with_word(const char *out, size_t m, const char *w)
{
    size_t l = strlen(w);
    if (m < l) return 0;
    for (size_t k = 0; k < l; k++)
        if (lower_c((unsigned char)out[m - l + k]) != w[k]) return 0;
    return m == l || !alnum_c((unsigned char)out[m - l - 1]);
}

static int prompt_tag(const char *s, size_t *len)
{
    if (s[0] != '[' || s[1] != '[') return -1;
    for (int t = 0; t < (int)(sizeof(kPromptTags) / sizeof(kPromptTags[0])); t++) {
        size_t l = strlen(kPromptTags[t].tag);
        if (!strncmp(s, kPromptTags[t].tag, l)) return *len = l, t;
    }
    return -1;
}

static int prompt_legend(const char *s)
{
    while (*s == ' ') s++;
    return s[0] == '[' && s[1] == '[';
}

static int prompt_rewrite(const char *src, char *out, size_t cap, int keys)
{
    int upper = 1, buttons = 0, named = 0;
    for (const char *p = src; *p; p++)
        if (*p >= 'a' && *p <= 'z') upper = 0;
    const int legend = prompt_legend(src);
    size_t m = 0;
    for (size_t i = 0; src[i];) {
        int input = -1, keep = 0;
        size_t len = 0;
        int t = prompt_tag(src + i, &len);
        if (t >= 0) {
            input = kPromptTags[t].input;
            keep = kPromptTags[t].icon || legend;
        } else if (i == 0 || !alnum_c((unsigned char)src[i - 1])) {
            for (unsigned w = 0; w < sizeof(kPromptWords) / sizeof(kPromptWords[0]); w++) {
                size_t l = strlen(kPromptWords[w].word);
                if (strncmp(src + i, kPromptWords[w].word, l) || alnum_c((unsigned char)src[i + l])) continue;
                if (ends_with_word(out, m, "press ") || ends_with_word(out, m, "pressing ") ||
                    (named && ends_with_word(out, m, "or "))) {
                    input = kPromptWords[w].input;
                    len = l;
                }
                break;
            }
        }
        if (input < 0) {
            if (m + 1 < cap) out[m++] = src[i];
            i++;
            continue;
        }
        buttons++;
        const char *name = keys && !keep ? app_ButtonKeyLabel(input) : "";
        if (!*name) {
            for (size_t k = 0; k < len && m + 1 < cap; k++) out[m++] = src[i + k];
        } else {
            if (m + 1 < cap) out[m++] = '\'';
            for (int k = 0; name[k] && k < kLabelMax && m + 1 < cap; k++)
                out[m++] = (char)(upper && name[k] >= 'a' && name[k] <= 'z' ? name[k] - 32 : name[k]);
            if (m + 1 < cap) out[m++] = '\'';
        }
        named = 1;
        i += len;
    }
    out[m] = 0;
    return buttons;
}

static void prompt_sig(char *sig, size_t size)
{
    static const int kInputs[] = {0, 1, 2, 3, 4, 5, 7, 12, 13};
    if (!app_PromptsKbm()) {
        snprintf(sig, size, "pad");
        return;
    }
    int sl = snprintf(sig, size, "keys|");
    for (unsigned b = 0; b < sizeof(kInputs) / sizeof(kInputs[0]) && sl < (int)size; b++)
        sl += snprintf(sig + sl, size - (size_t)sl, "%s|", app_ButtonKeyLabel(kInputs[b]));
}

static void prompt_write(int slot, int keys)
{
    char buf[4096];
    uint32_t cap = g_prompt[slot].cap < sizeof(buf) ? g_prompt[slot].cap : (uint32_t)sizeof(buf);
    prompt_rewrite(g_prompt[slot].orig, buf, cap, keys);
    memcpy((void *)XBOX_PTR(g_prompt[slot].copy), buf, strlen(buf) + 1);
}

void hpps_PromptRefresh(void)
{
    char sig[256];
    prompt_sig(sig, sizeof(sig));
    if (!strcmp(sig, g_prompt_sig)) return;
    snprintf(g_prompt_sig, sizeof(g_prompt_sig), "%s", sig);
    int keys = strcmp(sig, "pad") != 0;
    for (int i = 0; i < g_prompt_n; i++) prompt_write(i, keys);
    fprintf(stderr, "[PROMPTS] %d texts now %s\n", g_prompt_n, keys ? "name the keys" : "show the buttons");
}

static uint32_t prompt_text(uint32_t text)
{
    if (!text) return text;
    const char *s = (const char *)XBOX_PTR(text);
    size_t n = strnlen(s, 2048);
    if (n >= 2048) return text;
    char probe[4096];
    int buttons = prompt_rewrite(s, probe, sizeof(probe), 0);
    if (!buttons) return text;
    hpps_PromptRefresh();
    for (int i = 0; i < g_prompt_n; i++)
        if (g_prompt[i].src == text && !strcmp(g_prompt[i].orig, s)) return g_prompt[i].copy;
    uint32_t cap = (uint32_t)(n + (size_t)buttons * kQuoted + 1);
    uint32_t copy = xbox_HeapAlloc(cap, 16);
    char *orig = (char *)malloc(n + 1);
    if (!copy || !orig) return free(orig), text;
    memcpy(orig, s, n + 1);
    int slot = g_prompt_n < kPromptCopies ? g_prompt_n++ : (g_prompt_next++ % kPromptCopies);
    free(g_prompt[slot].orig);
    g_prompt[slot].src = text;
    g_prompt[slot].copy = copy;
    g_prompt[slot].cap = cap;
    g_prompt[slot].orig = orig;
    prompt_write(slot, strcmp(g_prompt_sig, "pad") != 0);
    return copy;
}

extern void sub_0002A9F0_gen(void);
void sub_0002A9F0(void)
{
    static int off = -1;
    if (off < 0) off = getenv("RECOMP_KEY_TEXT") && getenv("RECOMP_KEY_TEXT")[0] == '0';
    sub_0002A9F0_gen();
    if (!off) g_eax = prompt_text(g_eax);
}

extern void sub_000EDC00_gen(void);
extern uint32_t hpps_FpsLimit(void);
enum { kFogPhase = 0x34E634, kFogWisps = 50 };
static const float kFogStep = 0.05f;

void sub_000EDC00(void)
{
    static LARGE_INTEGER freq, last;
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    if (!freq.QuadPart) QueryPerformanceFrequency(&freq);
    const double dt = last.QuadPart ? (double)(now.QuadPart - last.QuadPart) / (double)freq.QuadPart : 0.0;
    last = now;
    if (hpps_FpsLimit() == 0 || !(dt > 0.0) || dt > 0.25) {
        sub_000EDC00_gen();
        return;
    }
    float before[kFogWisps];
    for (int i = 0; i < kFogWisps; i++) before[i] = MEMF(kFogPhase + 16 * i);
    sub_000EDC00_gen();
    const float k = (float)(dt * 59.94);
    for (int i = 0; i < kFogWisps; i++) {
        float d = MEMF(kFogPhase + 16 * i) - before[i];
        if (d < 0.0f) d += 1.0f;
        if (fabsf(d - kFogStep) > 1e-4f) continue;
        float p = before[i] + kFogStep * k;
        p -= floorf(p);
        MEMF(kFogPhase + 16 * i) = p;
    }
}

extern void sub_0001D420_gen(void);
extern void xfront_native_layer(int on);

void sub_0001D420(void)
{
    xfront_native_layer(1);
    sub_0001D420_gen();
    xfront_native_layer(0);
}

extern void sub_00036A10_gen(void);

static ULONGLONG g_inv_ms;
extern void sub_00037AC0_gen(void);
void sub_00037AC0(void)
{
    g_close_rem = 1;
    sub_00037AC0_gen();
    g_close_rem = 0;
}
extern void sub_00037A00_gen(void);
void sub_00037A00(void)
{
    g_close_book = 1;
    sub_00037A00_gen();
    g_close_book = 0;
}
extern void sub_0004F5F0(void);
extern void sub_000340F0(void);
static void folio_card(int slot)
{
    if ((int16_t)MEM16(0x0033079Au) != 2) return;
    const int page = (int16_t)MEM16(0x00330798u);
    if (page >= 10 && slot > 0) return;
    if (MEM32(0x00331770u)) {
        if (!MEM8(0x00330AE4u)) return;
        call_guest(sub_0004F5F0, 0, NULL);
    }
    MEM8(0x0032E972u) = (uint8_t)slot;
    MEM32(0x00331030u) = MEM32(0x001FAA0Cu);
    MEM8(0x0033094Au) = 0;
    MEM8(0x00330AE4u) = 0;
    const int card = slot + page * 10;
    if ((int16_t)MEM16(0x00329BD4u + 2u * (uint32_t)card) > 0) {
        uint32_t a[1] = {(uint32_t)card};
        call_guest(sub_000340F0, 1, a);
    }
}
static int book_asks(void)
{
    const int st = (int16_t)MEM16(0x0033079Au);
    return MEM32(0x0032E974u) == 6 && (st == 4 || st == 5);
}
static int book_trading(void)
{
    return MEM32(0x0032E974u) == 6 && (int16_t)MEM16(0x0033079Au) == 2 && (int16_t)MEM16(0x0033079Cu) == 1;
}
static volatile uint32_t g_act_var;
static volatile int g_act_no;
static uint32_t g_act_rec;
static uint16_t g_act_old;
void hpps_InventoryActApply(int after)
{
    if (after) {
        if (g_act_rec) MEM16(g_act_rec) = g_act_old, g_act_rec = 0;
        return;
    }
    const uint32_t var = g_act_var;
    if (!var) return;
    g_act_var = 0;
    if (g_act_no) MEM8(0x003307AAu) = 0, g_act_no = 0;
    const uint32_t base = MEM32(0x00356520u) ? MEM32(MEM32(0x00356520u) + 0x10u) : 0;
    if (!base) return;
    g_act_rec = base + MEM32(var) * 24u + 0x10u;
    g_act_old = MEM16(g_act_rec);
    MEM16(g_act_rec) = 1;
}
int hpps_BookEsc(int check)
{
    if (book_asks()) {
        if (!check) g_act_no = 1, g_act_var = 0x00356C14u;
        return 1;
    }
    if (book_trading()) {
        if (!check) g_act_var = 0x00356CC8u;
        return 1;
    }
    return 0;
}
int hpps_BookEnter(int check)
{
    if (!book_asks() && !book_trading()) return 0;
    if (!check) g_act_var = 0x00356C14u;
    return 1;
}
extern int app_KbmOn(void);
int hpps_BookKeys(void) { return app_KbmOn() && (book_asks() || book_trading()); }
void hpps_BookCardClick(void)
{
    if (book_trading()) g_act_var = 0x00356C14u;
}
int hpps_BookAsks(void) { return book_asks(); }
int hpps_InventoryScreen(void) { return (int)MEM32(0x0032E974u); }
static void inventory_pointer(void)
{
    const uint32_t screen = MEM32(0x0032E974u);
    ptr_diag(kHitSlot, "inventory slots");
    ptr_diag(kHitInvL, "inventory L");
    ptr_diag(kHitInvR, "inventory R");
    ptr_diag(kHitPromptA, "inventory close book");
    ptr_diag(kHitPromptB, "inventory exit");
    ptr_diag(kHitCard, "folio cards");
    ptr_diag(kHitTrade, "card question");
    int moved = 0;
    if (screen == 6 && book_asks()) {
        const int a = ptr_frame(kHitTrade, &moved);
        if (moved && a != kNoHit && a >= 0 && (int8_t)MEM8(0x003307AAu) != a) MEM8(0x003307AAu) = (uint8_t)a;
        return;
    }
    const int slot = ptr_frame(screen == 2 || screen == 3 || screen == 12 ? kHitSlot : screen == 6 ? kHitCard : 0, &moved);
    if (slot != kNoHit && slot >= 0 && !g_ptr_target && (screen == 3 || screen == 12)) g_ptr_target = 1;
    if (slot != kNoHit && slot >= 0 && !g_ptr_target && screen == 6) g_ptr_target = book_trading() ? 8 : 7;
    if (!moved || slot == kNoHit || slot < 0) return;
    if (screen == 2 && slot < 12 && (int8_t)MEM8(0x0032E970u) != slot) MEM8(0x0032E970u) = (uint8_t)slot;
    if (screen == 3 && slot < 16 && (int8_t)MEM8(0x0032E971u) != slot) MEM8(0x0032E971u) = (uint8_t)slot;
    if (screen == 12 && slot < 6 && (int8_t)MEM8(0x0032E973u) != slot) MEM8(0x0032E973u) = (uint8_t)slot;
    if (screen == 6 && slot < 10 && (int8_t)MEM8(0x0032E972u) != slot) folio_card(slot);
}
int hpps_InventoryUp(void) { return GetTickCount64() - g_inv_ms < 200; }
void sub_00036A10(void)
{
    g_inv_ms = GetTickCount64();
    inventory_pointer();
    xfront_native_layer(1);
    sub_00036A10_gen();
    xfront_native_layer(0);
}

int hpps_GameMenuUp(void)
{
    static uint32_t mode = 0xFFFFFFFFu;
    uint32_t m = MEM32(kMode);
    if (m != mode) {
        fprintf(stderr, "[MENUMODE] screen mode %u (main/pause menu drawn %s)\n", m,
                GetTickCount64() - g_menu_ms < 200 ? "now" : "not now");
        mode = m;
    }
    return GetTickCount64() - g_menu_ms < 200;
}

void hpps_TitleFrame(void) { g_title_ms = GetTickCount64(); }
int hpps_TitleMenuUp(void) { return GetTickCount64() - g_title_ms < 200; }

extern int hpps_VolumeZero(void);
static uint32_t g_vol_zero;
void hpps_VolumeFloorBefore(uint32_t addr)
{
    float v = MEMF(addr);
    g_vol_zero = hpps_VolumeZero() && v < 0.0999f && !(v >= 0.0f && v < 0.05f) ? addr : 0;
}
void hpps_VolumeFloorAfter(uint32_t addr)
{
    if (g_vol_zero != addr) return;
    g_vol_zero = 0;
    MEMF(addr) = 0.0f;
    static int told;
    if (told++ < 4) fprintf(stderr, "[VOLUME] %08X down to 0 (the game's floor is 0.1)\n", addr);
}

extern int hpps_ShowHints(void);
extern void sub_00029180_gen(void);
void sub_00029180(void)
{
    const int id = (int16_t)(ARG(0) & 0xFFFF);
    if (!hpps_ShowHints() && id >= 0 && id < 0x27 && !MEM8(0x00329C9Eu + id)) {
        fprintf(stderr, "[HINT] hint %d not opened (Show hints off), marked shown, from %08X\n", id, MEM32(g_esp));
        MEM8(0x00329C9Eu + id) = 1;
        g_esp += 4;
        return;
    }
    sub_00029180_gen();
}

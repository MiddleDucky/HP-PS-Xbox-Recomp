#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#define RECOMP_GENERATED_CODE
#include "recomp/gen/recomp_types.h"

#include "input/xinput_xbox.h"
#include "pad/pad.h"
#include "xapi_pad/xapi_pad.h"

#define ARG(i)  MEM32(g_esp + 4 + 4 * (i))

#define XPP_GAMEPAD_TYPE 0x001F422Cu
#define XPP_TYPES_BEGIN  0x001F4204u
#define XPP_TYPES_END    0x001F420Cu

_Static_assert(sizeof(pad_state) == sizeof(XBOX_GAMEPAD), "pad_state and XBOX_GAMEPAD differ");
_Static_assert(offsetof(pad_state, analog) == offsetof(XBOX_GAMEPAD, bAnalogButtons), "analog");
_Static_assert(offsetof(pad_state, lx) == offsetof(XBOX_GAMEPAD, sThumbLX), "thumbs");
static XBOX_GAMEPAD *as_gamepad(pad_state *s) { return (XBOX_GAMEPAD *)(void *)s; }

static int trace_on(void)
{
    static int on = -1;
    if (on < 0) {
        const char *t = getenv("RECOMP_PAD_TRACE");
        on = t && *t && *t != '0';
    }
    return on;
}

extern int app_KbmOn(void);
extern void app_InputPad0Present(int present);
extern int hpps_MenuOpen(void);
extern void app_InputPad(int port, XBOX_GAMEPAD *g);
extern void app_InputRumble(uint16_t *left, uint16_t *right);
extern int hpps_CameraGuardPress(void);
extern uint8_t hpps_LookWhite(uint8_t white);

int hpps_HarryPace(void)
{
    uint32_t player = MEM32(0x3565B0), ctrl;
    if (player < 0x80000000u || player >= 0x84000000u) return -1;
    ctrl = MEM32(player + 0xDC);
    if (ctrl < 0x80000000u || ctrl >= 0x84000000u) return -1;
    return (int)MEM32(ctrl + 0x2574);
}

static int ps_read(int port, pad_state *s)
{
    int ok = pad_read(port, s, NULL);
    if (port == 0) app_InputPad0Present(ok);
    if (!ok) memset(s, 0, sizeof *s);
    return ok || (port == 0 && app_KbmOn());
}

static float stick_range(void)
{
    static float r = -1.0f;
    if (r < 0.0f) {
        const char *e = getenv("RECOMP_STICK_RANGE");
        r = e && *e ? (float)atof(e) : 0.65f;
        if (r <= 0.05f || r > 1.0f) r = 1.0f;
    }
    return r;
}

static void stick_compensate(int16_t *x, int16_t *y)
{
    float r = stick_range();
    if (r >= 1.0f) return;
    float fx = *x / 32767.0f, fy = *y / 32767.0f;
    float m = sqrtf(fx * fx + fy * fy);
    if (m <= 0.0f) return;
    float k = 1.0f / r;
    if (m * k > 1.0f) k = 1.0f / m;
    fx *= k; fy *= k;
    if (fx > 1.0f) fx = 1.0f; else if (fx < -1.0f) fx = -1.0f;
    if (fy > 1.0f) fy = 1.0f; else if (fy < -1.0f) fy = -1.0f;
    *x = (int16_t)lrintf(fx * 32767.0f);
    *y = (int16_t)lrintf(fy * 32767.0f);
}

XBOX_GAMEPAD hpps_last_pad;

static void ps_filter(int port, pad_state *s)
{
    if (hpps_MenuOpen()) memset(s, 0, sizeof *s);
    app_InputPad(port, as_gamepad(s));
    stick_compensate(&s->lx, &s->ly);
    stick_compensate(&s->rx, &s->ry);
    if (port == 0) {
        if (hpps_CameraGuardPress()) s->analog[PAD_BLACK] = 255;
        s->analog[PAD_WHITE] = hpps_LookWhite(s->analog[PAD_WHITE]);
    }
    memcpy(&hpps_last_pad, s, sizeof hpps_last_pad);
}

static void ps_rumble_filter(int port, uint16_t *heavy, uint16_t *light)
{
    (void)port;
    app_InputRumble(heavy, light);
}

static void setup_once(void)
{
    static int done;
    xapi_pad_config cfg;
    if (done) return;
    done = 1;
    memset(&cfg, 0, sizeof cfg);
    cfg.gamepad_type = XPP_GAMEPAD_TYPE;
    cfg.types_begin = XPP_TYPES_BEGIN;
    cfg.types_end = XPP_TYPES_END;
    cfg.read = ps_read;
    cfg.filter = ps_filter;
    cfg.rumble_filter = ps_rumble_filter;
    xapi_pad_setup(&cfg);
}

extern void sub_001F4543_gen(void);
void sub_001F4543(void)
{
    if (!xapi_pad_enabled()) {
        sub_001F4543_gen();
        return;
    }
    setup_once();
    xapi_pad_init_devices();
    g_esp += 4 + 8;
}

extern void sub_001F4FE2_gen(void);
void sub_001F4FE2(void)
{
    if (!xapi_pad_enabled()) {
        sub_001F4FE2_gen();
        return;
    }
    g_eax = xapi_pad_open(ARG(0), ARG(1), ARG(2));
    g_esp += 4 + 16;
}

extern void sub_001F5038_gen(void);
void sub_001F5038(void)
{
    if (!xapi_pad_enabled()) {
        sub_001F5038_gen();
        return;
    }
    xapi_pad_close(ARG(0));
    g_esp += 4 + 4;
}

extern void sub_001F5044_gen(void);
void sub_001F5044(void)
{
    if (!xapi_pad_enabled()) {
        sub_001F5044_gen();
        return;
    }
    g_eax = xapi_pad_get_capabilities(ARG(0), ARG(1));
    g_esp += 4 + 8;
}

extern void sub_001F521C_gen(void);
void sub_001F521C(void)
{
    if (!xapi_pad_enabled()) {
        sub_001F521C_gen();
        return;
    }
    g_eax = xapi_pad_get_state(ARG(0), ARG(1));
    g_esp += 4 + 8;
}

extern void sub_001F530B_gen(void);
void sub_001F530B(void)
{
    uint32_t type = ARG(0), ins = ARG(1), rem = ARG(2);
    sub_001F530B_gen();
    if (trace_on() && g_eax)
        fprintf(stderr, "[PADTRACE] XGetDeviceChanges(type %08X): insertions %08X removals %08X\n",
                type, ins ? MEM32(ins) : 0, rem ? MEM32(rem) : 0);
}

extern void sub_001F52E9_gen(void);
void sub_001F52E9(void)
{
    uint32_t type = ARG(0);
    sub_001F52E9_gen();
    if (trace_on())
        fprintf(stderr, "[PADTRACE] XGetDevices(type %08X) = %08X\n", type, g_eax);
}

void sub_001F528F(void)
{
    setup_once();
    g_eax = xapi_pad_set_state(ARG(0), xapi_pad_enabled() ? -1 : 0, ARG(1), MEM32(g_esp));
    g_esp += 4 + 8;
}

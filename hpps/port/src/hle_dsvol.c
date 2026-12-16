#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "recomp/gen/recomp_types.h"

static void vol_note(const char *name)
{
    static int on = -1;
    static struct { uint32_t obj; int32_t vol; } seen[128];
    if (on < 0) {
        const char *e = getenv("RECOMP_DSOUND_VOLUME");
        on = !(e && *e == '0');
        if (on) fprintf(stderr, "[DSVOL] trace on (RECOMP_DSOUND_VOLUME=0 turns it off)\n");
    }
    if (!on) return;
    const uint32_t obj = MEM32(g_esp + 4), caller = MEM32(g_esp);
    const int32_t vol = (int32_t)MEM32(g_esp + 8);
    int i, free_slot = -1;
    for (i = 0; i < 128; i++) {
        if (seen[i].obj == obj) break;
        if (!seen[i].obj && free_slot < 0) free_slot = i;
    }
    if (i == 128) {
        if (free_slot < 0) return;
        seen[free_slot].obj = obj, seen[free_slot].vol = vol;
        fprintf(stderr, "[DSVOL] %s %08X first: %d from %08X\n", name, obj, vol, caller);
        return;
    }
    const int32_t was = seen[i].vol;
    const int silent = vol <= -9000, was_silent = was <= -9000;
    if (silent != was_silent || vol - was >= 600 || was - vol >= 600) {
        fprintf(stderr, "[DSVOL] %s %08X %d -> %d from %08X%s\n", name, obj, was, vol, caller,
                silent && !was_silent ? " SILENT" : !silent && was_silent ? " heard again" : "");
        seen[i].vol = vol;
    }
}

extern void sub_001A6D27_gen(void);
void sub_001A6D27(void) { vol_note("Stream_SetVolume"); sub_001A6D27_gen(); }
extern void sub_001A6E0A_gen(void);
void sub_001A6E0A(void) { vol_note("Buffer_SetVolume"); sub_001A6E0A_gen(); }
extern void sub_001A6EBA_gen(void);
void sub_001A6EBA(void) { vol_note("IDirectSoundStream_SetVolume"); sub_001A6EBA_gen(); }

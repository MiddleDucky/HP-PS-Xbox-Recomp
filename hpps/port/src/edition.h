#ifndef HPPS_EDITION_H
#define HPPS_EDITION_H

#ifndef HPPS_NTSC
#define HPPS_NTSC 0
#endif

#if HPPS_NTSC
#define HPPS_GAME_TITLE "Harry Potter and the Sorcerer's Stone"
#define HPPS_EDITION_NAME "NTSC-US"
#else
#define HPPS_GAME_TITLE "Harry Potter and the Philosopher's Stone"
#define HPPS_EDITION_NAME "PAL"
#endif
#ifdef HPPS_LAUNCHER
#undef HPPS_GAME_TITLE
#define HPPS_GAME_TITLE "Harry Potter"
#endif
#define HPPS_WIDEN2(s) L##s
#define HPPS_WIDEN(s) HPPS_WIDEN2(s)
#define HPPS_GAME_TITLE_W HPPS_WIDEN(HPPS_GAME_TITLE)

#endif

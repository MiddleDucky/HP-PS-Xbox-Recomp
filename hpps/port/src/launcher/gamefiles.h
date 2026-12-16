#pragma once
#include "win32_posix.h"

#ifdef __cplusplus
extern "C" {
#endif

enum { GAMEFILE_OK, GAMEFILE_MISSING, GAMEFILE_SIZE, GAMEFILE_CONTENT };

enum { GAME_EDITION_NONE, GAME_EDITION_OTHER, GAME_EDITION_PAL, GAME_EDITION_NTSC };

int gamefiles_DetectEdition(const WCHAR* dir);
void gamefiles_SetEdition(int edition);
int gamefiles_Edition(void);

#define GAMEFILES_LISTED 32

typedef struct {
    volatile LONG64 done;
    LONG64 total;
    volatile LONG cancel;
    volatile LONG current;
    int missing, wrong_size, wrong_content;
    int listed;
    int index[GAMEFILES_LISTED];
    int kind[GAMEFILES_LISTED];
    WCHAR error[320];
} GameCheck;

int gamefiles_Count(void);
const char* gamefiles_Name(int i);
DWORD gamefiles_ListId(void);

BOOL gamefiles_Check(const WCHAR* dir, BOOL contents, GameCheck* c);

int gamefiles_Find(const char* name);

void gamefiles_AddResult(GameCheck* c, int i, int kind);

void gamefiles_RemoveDamaged(const WCHAR* dir, const GameCheck* c);

#ifdef __cplusplus
}
#endif

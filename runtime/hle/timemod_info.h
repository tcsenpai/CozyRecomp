// Time Flow (the time mod, runtime/hle/timemod.c) as the menu sees it: plain numbers copied on the game's main thread,
// read by the menu on the render thread. No guest pointers cross over.
#pragma once
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

enum { TIMEMOD_OFF = 0, TIMEMOD_MINUTES = 1 };  // (days while playing; away days come at launch)

typedef struct {
    bool in_game;            // a save is running: the rest is valid
    int campaign_day;        // the game's own day count ("Day N")
    long long extra_days;    // N: days the mod has added to this save's clock
    long long game_date;     // the game's Now as Unix seconds (its clock is local time presented as UTC: format with gmtime)
    long long real_date;     // the same minus the extra days
    int mode, every;         // TIMEMOD_*: every M minutes of play
    long long next_s;        // seconds of play to the next new day the mod brings, -1: none
    int away_h;              // while away: one day per this many closed hours (0: off)
    long long away_left_s;   // closed time still needed for the next away day, -1: off
    bool day_changing;       // the game's day change is pending or running
    bool day_requested;      // "New day now" asked, not done yet
} TimemodInfo;

void timemod_info(TimemodInfo *out);
// "New day now": one extra day, added by the game's main thread as soon as no day change is pending or running.
void timemod_request_day(void);

#ifdef __cplusplus
}
#endif

// Time mod "extra days" (Cozy Grove): whole game days added to the game's clock while playing, so day-gated progress
// (regrowth, daily resets, campaign days, quests) comes faster while the time of day, lighting and the HUD clock stay
// on real time. Called from patches in the recompiled game code (tools/patches.py) and from runtime/services/fs.c.
#pragma once
#include <stdint.h>

#include "../cpu.h"

// TimeController.Update entry (x0 = the TimeController): the per-frame scheduler. Leaves every register alone.
RT_API void timemod_tick(Cpu *c);
// TimeController.CheckForGameDayChange entry (x0 = the TimeController): the launch guard. Leaves every register alone.
RT_API void timemod_guard(Cpu *c);
// The extra days of this save as DateTime ticks: added to DateTime.Now when the game's clock starts (ResetToLocal).
RT_API int64_t timemod_offset_ticks(void);
// What the HUD date and the calendar schedules subtract from the game's Now: the offset with time_real_date on, else 0.
RT_API int64_t timemod_date_offset_ticks(void);
// A save was imported over this save dir (fs.c): its own clock never had extra days, so N starts again from 0.
void timemod_on_import(void);

// runtime/services/fs.c: the host directory of the save data ("save", or a test run's EOWRECOMP_SAVE_DIR), known
// before the game mounts it (the time mod keys its per-save state by it)
const char *fs_save_dir(void);

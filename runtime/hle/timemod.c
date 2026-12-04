// Time mod "extra days" (Cozy Grove). The game has one gameplay clock, TimeController: it reads the wall clock once
// (ResetToLocal, at Awake) and then runs "launch time + monotonic seconds". Every gameplay timer compares absolute
// timestamps with it, and the day change (campaign day, world regeneration, narrative cycle, shops, letters) fires when
// its game day passes the highest one the save has seen. So adding whole days to its epoch makes all of that come due,
// while the time of day (lighting, colour grading, the HUD clock, night schedules) does not move at all.
//
// One day at a time, and only once the game has finished the previous day change: the game adds exactly one campaign
// day per crossing, so two days at once would lose one. N (the extra days so far) belongs to the save: it is kept in
// a sidecar file per save dir, and the save itself stores the virtual time, so turning the mod off keeps N (removing it
// would put the clock behind the save: no new day and no regrowth until N real days pass).
//
// Two schedules, independent and combinable: while playing (time_extra_day_minutes: one day per M minutes of play,
// added one at a time) and while away (time_reset_hours: one day per H hours the game was closed, the closed time
// adding up across closes, added at once when the clock starts, optionally merged: time_merge_hours). Real midnights
// crossed while away already give their days (the game's clock follows the real date), so they count towards the away
// days. Every new day, whatever brought it (either schedule, "New day now", a real midnight), starts both counters
// again from zero: no short day right after another.
//
// Patches (tools/patches.py): TimeController.Update entry -> timemod_tick, CheckForGameDayChange entry -> timemod_guard; ResetToLocal adds the offset to
// DateTime.Now; the HUD date and ScheduleController.Update subtract it again (time_real_date).
#include "timemod.h"
#include "timemod_info.h"

#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "../hle.h"
#include "../settings.h"

#define DAY_TICKS 864000000000ll            // one day of .NET DateTime ticks (100 ns)
#define TICKS_MASK 0x3FFFFFFFFFFFFFFFull     // DateTime.dateData: ticks below the two Kind bits
#define UNIX_EPOCH_TICKS 621355968000000000ll

// TimeController fields (il2cpp dump of the pinned build)
#define TC_EPOCH_TICKS 0x20  // long epochGameTicks: DateTime.Now.Ticks at launch
#define TC_CACHED_NOW 0x40   // DateTime cachedNow (the game's Now, set by UpdateNow)
#define TC_CACHED_SHIFTED_NOW 0x48  // DateTime cachedShiftedNow (Now - dayStartHour)
#define TC_CACHED_TIMESTAMP 0x50    // double cachedTimestamp (Unix seconds of Now)
#define TC_HAS_STARTED 0x60  // bool hasStarted
#define TC_PENDING_DAY 0x61  // bool hasPendingDayChange
#define TC_ONGOING_DAY 0x68  // IEnumerator ongoingDayChange (the day-change coroutine while it runs)
// TimeState (GameState +0x60, saved with the game)
#define TS_LAST_GAME_TIME 0x28
#define TS_MAX_SEEN 0x30     // DateTime maxSeenGameTime: the latest game Now this save has seen
#define TS_CAMPAIGN_DAY 0x38 // int campaignDay
// SingletonBehaviour<Main>_TypeInfo slot in main's data -> Il2CppClass -> static fields (+0xB8) -> s_instance;
// Main +0xF8 GameState, GameState +0x60 TimeState (docs: the dual-screen study's object graph)
#define MAIN_TYPEINFO_SLOT 0x4a32948
#define TEST_REPEAT_S 120  // EOWRECOMP_TIMEMOD_TEST: the extra days after the first one
#define MAX_LAUNCH_CREDIT 30  // days for time away added at one launch at most (the rest is dropped)

static bool g_loaded;
static int64_t g_n;         // extra days applied to this save's clock
static double g_play_s;     // play time towards the next extra day (kept in the sidecar: short sessions add up)
static double g_last_mono, g_last_saved_play;
static int g_skips;         // extra days added this session
static int g_last_campaign_day = -1;
static uint64_t g_main_klass;
static char g_sidecar[300];
// time_reset_hours: when the game last ran this save (wall clock, Unix s; 0: not tracked, e.g. away days were off)
static long long g_last_seen;
static double g_last_seen_mono;
static double g_away_s;  // closed time since the last new day (seconds), towards the next away day
static int g_prev_busy = -1;  // the game's day change last frame (-1: not seen yet this session)
static uint64_t g_loaded_ts;  // the TimeState last logged at load (a new one: another save started)
// The menu's view (render thread): copied under the lock every frame; the request comes back the other way.
static pthread_mutex_t g_info_lock = PTHREAD_MUTEX_INITIALIZER;
static TimemodInfo g_info;
static atomic_bool g_req_day;

RT_ON_RESET(timemod_reset) {
    g_loaded = false, g_n = 0, g_play_s = 0, g_last_mono = g_last_saved_play = 0, g_skips = 0;
    g_last_campaign_day = -1, g_main_klass = 0;
    g_last_seen = 0, g_last_seen_mono = 0, g_away_s = 0, g_prev_busy = -1, g_loaded_ts = 0;
    atomic_store(&g_req_day, false);
    pthread_mutex_lock(&g_info_lock);
    g_info = (TimemodInfo){0};
    pthread_mutex_unlock(&g_info_lock);
}

void timemod_info(TimemodInfo *out) {
    pthread_mutex_lock(&g_info_lock);
    *out = g_info;
    pthread_mutex_unlock(&g_info_lock);
    out->day_requested = atomic_load(&g_req_day);
}

void timemod_request_day(void) { atomic_store(&g_req_day, true); }

static bool ptr_ok(uint64_t p) { return p >= GUEST_LO && p < GUEST_HI && !(p & 7); }

static double mono_s(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec * 1e-9;
}

// "2026-12-02 14:05" from DateTime ticks (for the log)
static const char *fmt_ticks(int64_t ticks, char *buf, size_t n) {
    time_t t = (time_t)((ticks - UNIX_EPOCH_TICKS) / 10000000);
    struct tm tm;
    gmtime_r(&t, &tm);
    strftime(buf, n, "%Y-%m-%d %H:%M", &tm);
    return buf;
}

// Next to the settings file (the app's files dir), one per save dir: the offset belongs to that save's data.
static void load_once(void) {
    if (g_loaded) return;
    g_loaded = true;
    char key[128];
    snprintf(key, sizeof key, "%s", fs_save_dir());
    for (char *p = key; *p; p++)
        if (!((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9') || *p == '-')) *p = '_';
    snprintf(g_sidecar, sizeof g_sidecar, "timemod_%s.txt", key);
    FILE *f = fopen(g_sidecar, "r");
    if (f) {
        char line[128];
        while (fgets(line, sizeof line, f)) {
            long long v;
            double d;
            if (sscanf(line, " extra_days = %lld", &v) == 1 && v >= 0) g_n = v;
            else if (sscanf(line, " play_seconds = %lf", &d) == 1 && d >= 0) g_play_s = d;
            else if (sscanf(line, " last_seen_unix = %lld", &v) == 1 && v > 0) g_last_seen = v;
            else if (sscanf(line, " away_seconds = %lf", &d) == 1 && d >= 0) g_away_s = d;
        }
        fclose(f);
    }
    g_last_saved_play = g_play_s;
    LOG("[timemod] %s: extra_days=%lld play_seconds=%.0f last_seen %lld (playing %d min, away %d h, merge %d h, real date %d)\n",
        g_sidecar, (long long)g_n, g_play_s, g_last_seen, g_settings.time_extra_day_minutes, g_settings.time_reset_hours,
        g_settings.time_merge_hours, g_settings.time_real_date);
}

// Written whole to a temporary file and renamed, so a crash never leaves a half-written N.
static void save_sidecar(void) {
    char tmp[320];
    snprintf(tmp, sizeof tmp, "%s.tmp", g_sidecar);
    FILE *f = fopen(tmp, "w");
    if (!f) { LOG("[timemod] cannot write %s\n", tmp); return; }
    fprintf(f, "# CozyRecomp time mod: extra game days on this save's clock. Do not lower it: the save would be ahead of "
               "the clock (no new days until it catches up).\nextra_days = %lld\nplay_seconds = %.0f\n",
            (long long)g_n, g_play_s);
    if (g_last_seen) fprintf(f, "last_seen_unix = %lld\naway_seconds = %.0f\n", g_last_seen, g_away_s);
    fclose(f);
    if (rename(tmp, g_sidecar)) LOG("[timemod] cannot replace %s\n", g_sidecar);
    g_last_saved_play = g_play_s;
}

// time_reset_hours, 1..23 (anything else: off)
static int reset_hours(void) {
    int h = g_settings.time_reset_hours;
    return h > 0 && h < 24 ? h : 0;
}

// Seconds per hour of the away days: EOWRECOMP_TIMEMOD_RESET_TEST=<s> makes an hour last s seconds (tests).
static double hour_s(void) {
    const char *t = ENV("EOWRECOMP_TIMEMOD_RESET_TEST");
    return t && *t && atof(t) > 0 ? atof(t) : 3600;
}

// Whole local days between two wall-clock times: the midnights the real calendar crosses, which give game days by
// themselves (the game's clock follows the real date).
static long long local_days(time_t a, time_t b) {
    struct tm ta, tb;
    localtime_r(&a, &ta), localtime_r(&b, &tb);
    struct tm da = {.tm_year = ta.tm_year, .tm_mon = ta.tm_mon, .tm_mday = ta.tm_mday};
    struct tm db = {.tm_year = tb.tm_year, .tm_mon = tb.tm_mon, .tm_mday = tb.tm_mday};
    return ((long long)timegm(&db) - (long long)timegm(&da)) / 86400;
}

// The days the closed time since the last new day is worth: one per H hours, merged to one per M hours
// (time_merge_hours; -1: at most one), minus the real midnights of this last close (those come by themselves).
static long long away_days(double away_s, long long closed_s, long long now, long long *days_out, long long *midnights_out) {
    int h = reset_hours(), m = g_settings.time_merge_hours;
    long long days = (long long)(away_s / (h * hour_s()));
    if (days > 0 && m == -1) days = 1;
    else if (days > 0 && m > 0) {
        long long merged = (long long)(away_s / (m * hour_s()));
        if (merged < 1) merged = 1;
        if (days > merged) days = merged;
    }
    long long d = local_days((time_t)(now - closed_s), (time_t)now);
    *days_out = days, *midnights_out = d;
    return days > d ? days - d : 0;
}

int64_t timemod_offset_ticks(void) {
    load_once();
    // Time away: its days are added before the clock is built, so the game sees one jump and does its single day change
    // at start, as after real days away. EOWRECOMP_TIMEMOD_AWAY=<hours> adds that much (test-hour) time away.
    long long now = (long long)time(NULL);
    if (reset_hours()) {
        const char *fake = ENV("EOWRECOMP_TIMEMOD_AWAY");
        long long closed = (g_last_seen && now >= g_last_seen ? now - g_last_seen : 0) +
                           (fake && *fake ? (long long)(atof(fake) * hour_s()) : 0);
        g_away_s += closed;  // (adds up across closes until a new day)
        if (closed > 0) {
            long long days, midnights, extra = away_days(g_away_s, closed, now, &days, &midnights);
            long long credit = extra > MAX_LAUNCH_CREDIT ? MAX_LAUNCH_CREDIT : extra;
            LOG("[timemod] away %.1f h, %.1f h since the last new day (every %d h, merge %d h): %lld days, %lld real "
                "midnights -> +%lld days\n", closed / hour_s(), g_away_s / hour_s(), reset_hours(),
                g_settings.time_merge_hours, days, midnights, credit);
            g_n += credit;
            // a new day comes at start (ours or a real midnight's): both counters start again now (the day-change
            // watch in the tick would see it too, but this way a credit is never counted twice)
            if (days > 0 || midnights > 0) g_away_s = 0, g_play_s = 0;
        } else if (!g_last_seen) LOG("[timemod] away days on: counting from now\n");
        g_last_seen = now;
        save_sidecar();
    } else if (g_last_seen || g_away_s) {  // (away days off: stop tracking, so turning them on later starts from then)
        g_last_seen = 0, g_away_s = 0;
        save_sidecar();
    }
    if (g_n) LOG("[timemod] game clock starts %lld days ahead\n", (long long)g_n);
    return g_n * DAY_TICKS;
}

int64_t timemod_date_offset_ticks(void) {
    return g_settings.time_real_date ? g_n * DAY_TICKS : 0;
}

void timemod_on_import(void) {
    load_once();
    LOG("[timemod] save imported: extra_days %lld -> 0\n", (long long)g_n);
    g_n = 0, g_play_s = 0, g_last_seen = 0, g_away_s = 0;
    save_sidecar();
}

// The save's TimeState, or 0 (title screen, loading, or a layout this code doesn't know: then the mod does nothing).
static uint64_t time_state(void) {
    if (!g_main_klass) {
        uint64_t k = LD64(GUEST(0x7000000000ull) + MAIN_TYPEINFO_SLOT);  // (filled lazily by IL2CPP)
        if (!ptr_ok(k)) return 0;
        uint64_t name = LD64(k + 0x10);
        if (!name || name < GUEST_LO || memcmp((const void *)(uintptr_t)name, "SingletonBehaviour`1", 21)) return 0;
        g_main_klass = k;
    }
    uint64_t statics = LD64(g_main_klass + 0xB8);
    if (!ptr_ok(statics)) return 0;
    uint64_t main = LD64(statics);
    if (!ptr_ok(main)) return 0;
    uint64_t gs = LD64(main + 0xF8);
    if (!ptr_ok(gs)) return 0;
    uint64_t ts = LD64(gs + 0x60);
    return ptr_ok(ts) ? ts : 0;
}

// The game's own Update runs UpdateNow a few instructions after this, so the new epoch is this frame's Now.
// The cached Now values move too: the guard runs after this frame's UpdateNow (in Update the next UpdateNow recomputes
// them anyway).
static void add_days(uint64_t tc, int64_t days) {
    ST64(tc + TC_EPOCH_TICKS, (int64_t)LD64(tc + TC_EPOCH_TICKS) + days * DAY_TICKS);
    ST64(tc + TC_CACHED_NOW, LD64(tc + TC_CACHED_NOW) + days * DAY_TICKS);
    ST64(tc + TC_CACHED_SHIFTED_NOW, LD64(tc + TC_CACHED_SHIFTED_NOW) + days * DAY_TICKS);
    double ts;
    memcpy(&ts, (const void *)(uintptr_t)(tc + TC_CACHED_TIMESTAMP), 8);
    ts += days * 86400.0;
    memcpy((void *)(uintptr_t)(tc + TC_CACHED_TIMESTAMP), &ts, 8);
    g_n += days;
    save_sidecar();
}

// Seconds of play per extra day: the setting, or the test override (first after T s, then every 2 min); 0 = off.
static double interval_s(void) {
    const char *t = ENV("EOWRECOMP_TIMEMOD_TEST");
    if (t && *t) return g_skips ? TEST_REPEAT_S : atof(t);
    return g_settings.time_extra_day_minutes * 60.0;
}

// The menu's snapshot (every frame: a few loads and an uncontended lock).
static void publish(uint64_t tc, uint64_t ts, double every, int h) {
    TimemodInfo i = {0};
    if (ts) {
        int64_t now = (int64_t)(LD64(tc + TC_CACHED_NOW) & TICKS_MASK);
        i.in_game = true;
        i.campaign_day = (int)LD32(ts + TS_CAMPAIGN_DAY);
        i.extra_days = g_n;
        i.game_date = (now - UNIX_EPOCH_TICKS) / 10000000;
        i.real_date = i.game_date - g_n * 86400;
        i.day_changing = LD8(tc + TC_PENDING_DAY) || LD64(tc + TC_ONGOING_DAY);
        i.next_s = -1;
        if (every > 0) {
            i.mode = TIMEMOD_MINUTES, i.every = (int)(every / 60 + 0.5);
            i.next_s = (long long)(every > g_play_s ? every - g_play_s : 0);
        }
        i.away_h = h;
        i.away_left_s = h ? (long long)(h * hour_s() > g_away_s ? h * hour_s() - g_away_s : 0) : -1;
    }
    pthread_mutex_lock(&g_info_lock);
    g_info = i;
    pthread_mutex_unlock(&g_info_lock);
}

// CheckForGameDayChange entry (x0 = the TimeController): the clock must never be behind the save (sidecar lost, an
// older copy of the save restored...): whole days, so the time of day stays right. Here and not in Update: the game
// also checks for a day change when a save starts running, before its first Update, and a check with the clock behind
// would set the save's lastGameTime back and queue a day change that brings no campaign day.
void timemod_guard(Cpu *c) {
    uint64_t tc = c->x[0];
    if (!ptr_ok(tc)) return;
    load_once();
    uint64_t ts = time_state();
    if (!ts) return;
    if (ts != g_loaded_ts) {  // (the save's own values, before this session's first day check changes them)
        char a[32], b[32];
        g_loaded_ts = ts;
        LOG("[timemod] save running: campaignDay=%d maxSeen %s lastGameTime %s, N=%lld\n", (int)LD32(ts + TS_CAMPAIGN_DAY),
            fmt_ticks((int64_t)(LD64(ts + TS_MAX_SEEN) & TICKS_MASK), a, sizeof a),
            fmt_ticks((int64_t)(LD64(ts + TS_LAST_GAME_TIME) & TICKS_MASK), b, sizeof b), (long long)g_n);
    }
    if (interval_s() <= 0 && !reset_hours() && !g_n) return;  // off, and never used on this save
    int64_t now = (int64_t)(LD64(tc + TC_CACHED_NOW) & TICKS_MASK), max_seen = (int64_t)(LD64(ts + TS_MAX_SEEN) & TICKS_MASK);
    if (now && max_seen > now) {
        char a[32], b[32];
        int64_t days = (max_seen - now + DAY_TICKS - 1) / DAY_TICKS;
        LOG("[timemod] guard: game now %s is behind the save's max seen %s: +%lld days\n", fmt_ticks(now, a, sizeof a),
            fmt_ticks(max_seen, b, sizeof b), (long long)days);
        add_days(tc, days);
    }
}

void timemod_tick(Cpu *c) {
    uint64_t tc = c->x[0];
    if (!ptr_ok(tc) || !LD8(tc + TC_HAS_STARTED)) return;
    load_once();
    int h = reset_hours();
    double every = interval_s();
    uint64_t ts = time_state();
    publish(tc, ts, every, h);
    if (h && ts) {  // away days: when the game last ran, kept a minute fresh
        double t = mono_s();
        if (t - g_last_seen_mono >= 60) g_last_seen_mono = t, g_last_seen = (long long)time(NULL), save_sidecar();
    }
    bool req = atomic_load(&g_req_day);
    if (every <= 0 && !h && !g_n && !req) return;  // off, and never used on this save: the clock stays the plain wall clock
    if (!ts) return;
    char a[32], b[32];
    int64_t now = (int64_t)(LD64(tc + TC_CACHED_NOW) & TICKS_MASK), max_seen = (int64_t)(LD64(ts + TS_MAX_SEEN) & TICKS_MASK);
    int cd = (int)LD32(ts + TS_CAMPAIGN_DAY);
    bool busy = LD8(tc + TC_PENDING_DAY) || LD64(tc + TC_ONGOING_DAY);  // the game's day change isn't done yet
    bool new_day = g_prev_busy == 1 && !busy;  // a day change just ended (any cause, a real midnight too)
    if (cd != g_last_campaign_day) {
        LOG("[timemod] campaignDay=%d (N=%lld, lastGameTime %s)\n", cd, (long long)g_n,
            fmt_ticks((int64_t)(LD64(ts + TS_LAST_GAME_TIME) & TICKS_MASK), a, sizeof a));
        if (g_last_campaign_day >= 0) new_day = true;
        g_last_campaign_day = cd;
    }
    g_prev_busy = busy;
    if (new_day && (g_play_s > 0 || g_away_s > 0)) {  // the new morning starts both counters from zero
        LOG("[timemod] new day: play %.0f s and away %.0f s start again from 0\n", g_play_s, g_away_s);
        g_play_s = 0, g_away_s = 0;
        save_sidecar();
    }
    if (req && !busy) {  // "New day now" from the menu: the same one-at-a-time path
        atomic_store(&g_req_day, false);
        add_days(tc, 1);
        LOG("[timemod] +1 day (asked from the menu) N=%lld campaignDay=%d\n", (long long)g_n, cd);
        return;
    }
    if (every <= 0) return;

    // Play time: only frames the game runs (a paused / backgrounded app has no Update), long gaps not counted.
    double t = mono_s(), dt = g_last_mono ? t - g_last_mono : 0;
    g_last_mono = t;
    if (dt < 0 || dt > 1) dt = 0;
    if (g_play_s < every) {  // (stops counting once due: a second day never stacks behind the first)
        if (!busy) g_play_s += dt;  // (not during a day change: the new day starts the count)
        if (g_play_s - g_last_saved_play >= 60) save_sidecar();
        return;
    }
    if (busy) return;
    g_play_s = 0, g_skips++;
    add_days(tc, 1);
    LOG("[timemod] +1 day N=%lld campaignDay=%d now %s maxSeen %s\n", (long long)g_n, cd,
        fmt_ticks(now + DAY_TICKS, a, sizeof a), fmt_ticks(max_seen, b, sizeof b));
}

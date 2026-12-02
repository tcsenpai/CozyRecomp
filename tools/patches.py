"""Per-instruction replacements applied by gen.py (guest address -> function(gen, addr) returning C code).

Every patch checks the original instruction word at its address before replacing it (expect()), so a wrong
address - or a different game build - fails generation loudly instead of miscompiling silently. Addresses are
absolute guest addresses (module base + offset) and valid only for the pinned build of the game (docs/STATUS.md).

Example:
    SITE = 0x7000123456

    def _site(gen, a):
        expect(gen, a, 0xbd400000)  # ldr s0, [x0]
        return '{ ... C replacing the instruction ... }'

    PATCHES[SITE] = _site
"""
import struct

PATCHES = {}


def word_at(gen, a):
    return struct.unpack_from('<I', gen.nso.image, a - gen.base)[0]


def expect(gen, a, want, mask=0xFFFFFFFF):
    """Assert the original instruction at guest address a (under mask) before patching it."""
    w = word_at(gen, a)
    assert (w & mask) == want, f'patch site {a:#x}: found {w:08x}, expected {want:08x} (mask {mask:08x})'
    return w


# --- Cozy Grove (CozyRecomp) ---------------------------------------------------------------------------------------
# main+64f4f0 (a lock-wrapped name/ID registry lookup, fed from a record queue replayed on a worker thread) calls
# f_7000662b80(object, key) with object == NULL after the queue was filled before its owner existed. Hardware does not
# get there; the cause upstream is not found yet (private port notes, crash 5). Skip the lookup for a NULL object so loading
# goes on. REMOVE when the real cause is fixed.
GUEST_SHIFT = 0x6000000000  # (the Android layout; this project only builds for Android)
_NULL_OBJ_LOOKUP = 0x700064f52c


def _null_obj_lookup(gen, a):
    expect(gen, a - GUEST_SHIFT, 0x94004d95)  # bl 0x7000662b80 (patch sites are keyed by the unshifted address, the image is read shifted)
    return 'if (c->x[0]) { c->x[30] = 0x%xull; f_7000662b80(c); }' % (a + 4 - GUEST_SHIFT)


PATCHES[_NULL_OBJ_LOOKUP] = _null_obj_lookup


# Guest memcpy (sdk: f_700c530cb0, the aligning forward copy; ~13% of the main thread in the camp, profiled with simpleperf):
# the recompiled byte/word shuffling loop becomes the host's memmove (a superset of a forward copy: same result for
# non-overlapping buffers, and for the overlapping ones the guest routine's callers rely on being forward-safe).
_GUEST_MEMCPY = 0x700c530cb0


def _guest_memcpy(gen, a):
    expect(gen, a - GUEST_SHIFT, 0xCB0103E8)  # neg x8, x1
    return '{ memmove((void *)(uintptr_t)c->x[0], (void *)(uintptr_t)c->x[1], c->x[2]); return; }'


PATCHES[_GUEST_MEMCPY] = _guest_memcpy


# More of the sdk's libc as host calls (same idea as the memcpy above; the recompiled word/byte loops cost the loading
# bar its time: the 22 s single-frame stall and the bar after it are guest CPU on the main thread). Each keeps the
# routine's ABI: memset/memmove leave x0 (the destination) alone, strlen returns the length, memcmp/strcmp return an int
# in w0 (only the sign is relied on).
def _libc_patch(entry, word, body):
    def p(gen, a):
        expect(gen, a - GUEST_SHIFT, word)
        return '{ ' + body + ' return; }'
    PATCHES[entry] = p


_P = '(void *)(uintptr_t)c->x[%d]'
_libc_patch(0x700c531348, 0xB4000662, 'memset(%s, (int)c->x[1], c->x[2]);' % (_P % 0))                    # memset: cbz x2
_libc_patch(0x700c531068, 0xF81E0FF3, 'memmove(%s, %s, c->x[2]);' % (_P % 0, _P % 1))                     # memmove: str x19, [sp, #-0x20]!
_libc_patch(0x700c5171c0, 0xB4000162, 'c->x[0] = (uint32_t)memcmp(%s, %s, c->x[2]);' % (_P % 0, _P % 1))  # memcmp: cbz x2
_libc_patch(0x700c5553a8, 0xAA0003E8, 'c->x[0] = strlen((const char *)(uintptr_t)c->x[0]);')              # strlen: mov x8, x0
_libc_patch(0x700c5172c0, 0x4A000028, 'c->x[0] = (uint32_t)strcmp((const char *)(uintptr_t)c->x[0], (const char *)(uintptr_t)c->x[1]);')  # strcmp: eor w8, w1, w0


# Time mod "extra days" (runtime/hle/timemod.c): whole days added to the game's one gameplay clock, TimeController
# (its epoch: DateTime.Now ticks at launch + monotonic seconds). The host functions live in the app (libmain), declared
# here at their use since the generated files include only cpu.h. DateTime values travel in x0 as dateData: ticks in the
# low 62 bits, Kind in the top 2; adding or subtracting a few days of ticks leaves the Kind alone.
def _tm_tick(gen, a):  # TimeController.Update entry, every frame on the main thread, x0 = the TimeController
    expect(gen, a - GUEST_SHIFT, 0xD10143FF)  # sub sp, sp, #0x50
    return '{ extern void timemod_tick(Cpu *); timemod_tick(c); c->sp = (uint64_t)(c->sp - 0x50ull); }'


def _tm_launch(gen, a):  # TimeController.ResetToLocal, right after DateTime.get_Now: the epoch starts N days ahead
    expect(gen, a - GUEST_SHIFT, 0xF90007E0)  # str x0, [sp, #8]
    return '{ extern int64_t timemod_offset_ticks(void); c->x[0] += (uint64_t)timemod_offset_ticks(); ST64(c->sp + 8, c->x[0]); }'


def _tm_guard(gen, a):  # TimeController.CheckForGameDayChange entry: the clock never runs behind the save
    expect(gen, a - GUEST_SHIFT, 0xF81C0FF7)  # str x23, [sp, #-0x40]!
    return '{ extern void timemod_guard(Cpu *); timemod_guard(c); uint64_t ea = c->sp - 64; ST64(ea, c->x[23]); c->sp = ea; }'


PATCHES[0x700169ee60] = _tm_tick
PATCHES[0x700169f160] = _tm_guard
PATCHES[0x700169ea14] = _tm_launch


# The same mod, time_real_date: the HUD date (TimeController.Update: Now -> ToLocalizedDate -> GameUI.SetDayText) and the
# calendar schedules (ScheduleController.Update: holidays, seasons, anything active during a schedule) take the game's
# Now minus the extra days, so only gameplay timers and day-gated progress run ahead. Each site is a `bl` to the static
# getter; the call is kept and its result shifted back.
def _tm_real_date(getter, word):
    def p(gen, a):
        expect(gen, a - GUEST_SHIFT, word)
        # (the generator declares only the callees of the instructions it lifts: the getter is declared here)
        return ('{ extern int64_t timemod_date_offset_ticks(void); extern void %s(Cpu *); c->x[30] = 0x%xull; %s(c); '
                'c->x[0] -= (uint64_t)timemod_date_offset_ticks(); }' % (getter, a + 4 - GUEST_SHIFT, getter))
    return p


PATCHES[0x700169f110] = _tm_real_date('f_700169d320', 0x97FFF884)  # HUD date: bl TimeController.get_Now
PATCHES[0x70018acbf8] = _tm_real_date('f_700169d320', 0x97F7C1CA)  # schedules: bl TimeController.get_Now
PATCHES[0x70018acc04] = _tm_real_date('f_700169d410', 0x97F7C203)  # schedules: bl TimeController.get_ShiftedNow

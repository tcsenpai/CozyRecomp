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
# get there; the cause upstream is not found yet (docs/COZY.md, crash 5). Skip the lookup for a NULL object so loading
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

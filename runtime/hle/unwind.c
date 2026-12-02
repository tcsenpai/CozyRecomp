// C++ exceptions for the recompiled game (Unity IL2CPP raises every managed exception as a C++ throw, and DOTween,
// the loaders and the engine itself catch them).
//
// The guest's own libunwind (LLVM, in the SDK) runs recompiled: _Unwind_RaiseException, the two phases, the
// personality routine (__gxx_personality_v0) and __cxa_* all work on the real guest registers and stack. What cannot
// work is its lowest layer: the cursor (unwind tables -> caller registers) and the final jump into a landing pad.
// Those few unw_* entry points are replaced here:
//   - unw_getcontext / unw_init_local / unw_step / unw_get_proc_info / unw_get_reg / unw_set_reg: a cursor holding the
//     guest registers of one frame, stepped with the module's .eh_frame (DWARF CFI, interpreted below);
//   - unw_resume: restores the registers and re-enters the function of the target frame at the landing pad. Such a
//     function (tools/ehpads.py, gen.py) runs inside EH_RUN (runtime/cpu.h): this longjmps to its frame and the body
//     jumps to the pad (Cpu.lp_resume).
// The libunwind unw_proc_info_t / register numbering is the LLVM AArch64 one (x0-x30, sp = 31, pc = 32,
// UNW_REG_IP = -1, UNW_REG_SP = -2).
#include <string.h>

#include "../hle.h"

static int g_eh_log;  // EOWRECOMP_EH_TRACE=1
#define EH_LOG(...) do { if (g_eh_log == 0) g_eh_log = getenv("EOWRECOMP_EH_TRACE") ? 1 : -1; if (g_eh_log > 0) LOG(__VA_ARGS__); } while (0)
#include <stdlib.h>

typedef struct {  // our unw_cursor_t / unw_context_t (the guest only passes the pointers around; both are >= 0x258 bytes)
    uint64_t x[31];
    uint64_t sp, pc;
    uint64_t cfa;      // CFA of this frame (set by unw_get_proc_info)
    int32_t stepped;   // reached by unw_step: pc is a return address (look up pc - 1)
    int32_t pad;
} UCur;

typedef struct {  // unw_proc_info_t
    uint64_t start_ip, end_ip, lsda, handler, gp, flags;
    uint32_t format, unwind_info_size;
    uint64_t unwind_info, extra;
} UProcInfo;

// ------------------------------------------------------------------------------------------------ DWARF reading
static uint64_t uleb(const uint8_t **p) {
    uint64_t v = 0;
    int s = 0;
    uint8_t b;
    do { b = *(*p)++; v |= (uint64_t)(b & 0x7F) << s; s += 7; } while (b & 0x80);
    return v;
}
static int64_t sleb(const uint8_t **p) {
    int64_t v = 0;
    int s = 0;
    uint8_t b;
    do { b = *(*p)++; v |= (int64_t)(b & 0x7F) << s; s += 7; } while (b & 0x80);
    if (s < 64 && (b & 0x40)) v |= -((int64_t)1 << s);
    return v;
}
// DWARF EH pointer (DW_EH_PE_*): pcrel is relative to the field's own address
static uint64_t rd_enc(const uint8_t **p, uint8_t enc, uint64_t datarel) {
    if (enc == 0xFF) return 0;
    const uint8_t *field = *p;
    uint64_t v;
    switch (enc & 0x0F) {
    case 0x00: case 0x04: v = *(const uint64_t *)*p; *p += 8; break;
    case 0x01: v = uleb(p); break;
    case 0x02: v = *(const uint16_t *)*p; *p += 2; break;
    case 0x03: v = *(const uint32_t *)*p; *p += 4; break;
    case 0x09: v = (uint64_t)sleb(p); break;
    case 0x0A: v = (uint64_t)(int64_t)*(const int16_t *)*p; *p += 2; break;
    case 0x0B: v = (uint64_t)(int64_t)*(const int32_t *)*p; *p += 4; break;
    case 0x0C: v = *(const uint64_t *)*p; *p += 8; break;
    default: FATAL("[eh] pointer encoding %#x\n", enc);
    }
    if ((enc & 0x70) == 0x10) v += (uint64_t)(uintptr_t)field;
    else if ((enc & 0x70) == 0x30) v += datarel;
    if (v && (enc & 0x80)) v = *(const uint64_t *)(uintptr_t)v;
    return v;
}

typedef struct {
    uint64_t begin, end, lsda, personality;
    const uint8_t *insn, *insn_end;       // FDE call frame instructions
    const uint8_t *cie_insn, *cie_end;    // CIE initial instructions
    int64_t caf, daf;
    int ra_reg;
} Fde;

static bool find_fde(uint64_t pc, Fde *f) {
    for (int mi = 0; mi < GAME_NMODULES; mi++) {
        Module *m = &g_modules[mi];
        if (pc < m->base || pc >= m->base + m->size || !m->eh_hdr) continue;
        const uint8_t *h = (const uint8_t *)(uintptr_t)m->eh_hdr, *p = h + 4;
        uint8_t ptr_enc = h[1], cnt_enc = h[2], tbl_enc = h[3];
        rd_enc(&p, ptr_enc, (uint64_t)(uintptr_t)h);
        uint64_t n = rd_enc(&p, cnt_enc, (uint64_t)(uintptr_t)h);
        if (tbl_enc != 0x3B) FATAL("[eh] eh_frame_hdr table encoding %#x\n", tbl_enc);
        const int32_t *tab = (const int32_t *)p;  // (initial_loc, fde) pairs, both relative to the header
        uint64_t lo = 0, hi = n;
        while (lo < hi) {  // last entry with initial_loc <= pc
            uint64_t mid = (lo + hi) / 2;
            if ((uint64_t)(uintptr_t)h + tab[mid * 2] <= pc) lo = mid + 1; else hi = mid;
        }
        if (!lo) return false;
        const uint8_t *fde = h + tab[(lo - 1) * 2 + 1];
        uint32_t len = *(const uint32_t *)fde;
        const uint8_t *fend = fde + 4 + len, *q = fde + 8;
        const uint8_t *cie = fde + 4 - *(const uint32_t *)(fde + 4);
        // CIE
        const uint8_t *c = cie + 8;
        uint32_t clen = *(const uint32_t *)cie;
        const uint8_t *cend = cie + 4 + clen;
        uint8_t ver = *c++;
        const char *aug = (const char *)c;
        c += strlen(aug) + 1;
        f->caf = (int64_t)uleb(&c);
        f->daf = sleb(&c);
        f->ra_reg = ver >= 3 ? (int)uleb(&c) : *c++;
        uint8_t r_enc = 0, l_enc = 0xFF;
        f->personality = 0;
        if (aug[0] == 'z') {
            uint64_t alen = uleb(&c);
            const uint8_t *ae = c + alen;
            for (const char *a = aug + 1; *a; a++) {
                if (*a == 'P') { uint8_t pe = *c++; f->personality = rd_enc(&c, pe, (uint64_t)(uintptr_t)h); }
                else if (*a == 'L') l_enc = *c++;
                else if (*a == 'R') r_enc = *c++;
            }
            c = ae;
        }
        f->cie_insn = c;
        f->cie_end = cend;
        // FDE
        f->begin = rd_enc(&q, r_enc, (uint64_t)(uintptr_t)h);
        uint64_t range = rd_enc(&q, r_enc & 0x0F, 0);
        f->end = f->begin + range;
        if (pc < f->begin || pc >= f->end) return false;
        f->lsda = 0;
        if (aug[0] == 'z') {
            uint64_t alen = uleb(&q);
            const uint8_t *ae = q + alen;
            if (l_enc != 0xFF) f->lsda = rd_enc(&q, l_enc, (uint64_t)(uintptr_t)h);
            q = ae;
        }
        f->insn = q;
        f->insn_end = fend;
        return true;
    }
    return false;
}

// ------------------------------------------------------------------------------------------------ CFI interpreter
typedef struct {
    int cfa_reg;
    int64_t cfa_off;
    int64_t off[32];  // saved at CFA + off
    bool has[32];
} Rules;

static void run_cfi(const Fde *f, uint64_t pc, Rules *r) {
    Rules init, stack[8];
    int sp_ = 0;
    memset(r, 0, sizeof *r);
    r->cfa_reg = 31;
    for (int pass = 0; pass < 2; pass++) {
        const uint8_t *p = pass ? f->insn : f->cie_insn, *e = pass ? f->insn_end : f->cie_end;
        uint64_t loc = f->begin;
        if (pass) init = *r;
        while (p < e) {
            uint8_t op = *p++;
            uint8_t hi2 = op & 0xC0, lo6 = op & 0x3F;
            if (hi2 == 0x40) { loc += (uint64_t)lo6 * (uint64_t)f->caf; if (pass && loc > pc) return; continue; }
            if (hi2 == 0x80) { int64_t o = (int64_t)uleb(&p) * f->daf; if (lo6 < 32) { r->off[lo6] = o; r->has[lo6] = true; } continue; }
            if (hi2 == 0xC0) { if (lo6 < 32) { r->has[lo6] = pass ? init.has[lo6] : false; r->off[lo6] = pass ? init.off[lo6] : 0; } continue; }
            switch (op) {
            case 0x00: break;
            case 0x01: p += 8; break;  // set_loc (absolute; not emitted for AArch64)
            case 0x02: loc += (uint64_t)*p++ * (uint64_t)f->caf; if (pass && loc > pc) return; break;
            case 0x03: loc += (uint64_t)*(const uint16_t *)p * (uint64_t)f->caf; p += 2; if (pass && loc > pc) return; break;
            case 0x04: loc += (uint64_t)*(const uint32_t *)p * (uint64_t)f->caf; p += 4; if (pass && loc > pc) return; break;
            case 0x05: { uint64_t reg = uleb(&p); int64_t o = (int64_t)uleb(&p) * f->daf; if (reg < 32) { r->off[reg] = o; r->has[reg] = true; } break; }
            case 0x06: { uint64_t reg = uleb(&p); if (reg < 32) { r->has[reg] = pass ? init.has[reg] : false; r->off[reg] = pass ? init.off[reg] : 0; } break; }
            case 0x07: case 0x08: { uint64_t reg = uleb(&p); if (reg < 32) r->has[reg] = false; break; }  // undefined / same value
            case 0x09: uleb(&p); uleb(&p); break;                                                        // register
            case 0x0A: if (sp_ < 8) stack[sp_++] = *r; break;
            case 0x0B: if (sp_ > 0) *r = stack[--sp_]; break;
            case 0x0C: r->cfa_reg = (int)uleb(&p); r->cfa_off = (int64_t)uleb(&p); break;
            case 0x0D: r->cfa_reg = (int)uleb(&p); break;
            case 0x0E: r->cfa_off = (int64_t)uleb(&p); break;
            case 0x0F: FATAL("[eh] DW_CFA_def_cfa_expression at %llx\n", (unsigned long long)pc);
            case 0x11: { uint64_t reg = uleb(&p); int64_t o = sleb(&p) * f->daf; if (reg < 32) { r->off[reg] = o; r->has[reg] = true; } break; }
            case 0x12: r->cfa_reg = (int)uleb(&p); r->cfa_off = sleb(&p) * f->daf; break;
            case 0x13: r->cfa_off = sleb(&p) * f->daf; break;
            case 0x2D: break;                  // AArch64 negate_ra_state (no pointer authentication here)
            case 0x2E: uleb(&p); break;        // GNU_args_size
            default: FATAL("[eh] CFA opcode %#x at %llx\n", op, (unsigned long long)pc);
            }
        }
    }
}

// ------------------------------------------------------------------------------------------------ cursor API
HLE_FUNC("unw_getcontext", hle_unw_getcontext) {
    EH_LOG("[eh] unw_getcontext \n");
    UCur *u = (UCur *)(uintptr_t)c->x[0];
    memset(u, 0, sizeof *u);
    memcpy(u->x, c->x, 31 * 8);
    u->sp = c->sp;
    u->pc = c->x[30];  // the return address: inside the caller of unw_getcontext
    c->x[0] = 0;
}
HLE_FUNC("unw_init_local", hle_unw_init_local) {
    EH_LOG("[eh] unw_init_local cur %llx a1 %llx\n", (unsigned long long)c->x[0], (unsigned long long)c->x[1]);
    UCur *cur = (UCur *)(uintptr_t)c->x[0];
    const UCur *ctx = (const UCur *)(uintptr_t)c->x[1];
    *cur = *ctx;
    cur->stepped = 0;
    c->x[0] = 0;
}
static uint64_t lookup_pc(const UCur *u) { return u->stepped ? u->pc - 1 : u->pc; }
static uint64_t frame_cfa(const UCur *u, const Rules *r) { return (r->cfa_reg == 31 ? u->sp : u->x[r->cfa_reg]) + (uint64_t)r->cfa_off; }

HLE_FUNC("unw_step", hle_unw_step) {
    EH_LOG("[eh] unw_step cur %llx a1 %llx\n", (unsigned long long)c->x[0], (unsigned long long)c->x[1]);
    UCur *u = (UCur *)(uintptr_t)c->x[0];
    Fde f;
    if (!find_fde(lookup_pc(u), &f)) { c->x[0] = 0; return; }  // no unwind info: end of the stack
    Rules r;
    run_cfi(&f, lookup_pc(u), &r);
    uint64_t cfa = frame_cfa(u, &r);
    UCur n = *u;
    for (int i = 0; i < 31; i++)
        if (r.has[i]) n.x[i] = *(const uint64_t *)(uintptr_t)(cfa + (uint64_t)r.off[i]);
    n.sp = cfa;
    n.pc = n.x[30];
    n.stepped = 1;
    n.cfa = 0;
    *u = n;
    c->x[0] = n.pc ? 1 : 0;
}
HLE_FUNC("unw_get_proc_info", hle_unw_get_proc_info) {
    EH_LOG("[eh] unw_get_proc_info cur %llx a1 %llx\n", (unsigned long long)c->x[0], (unsigned long long)c->x[1]);
    UCur *u = (UCur *)(uintptr_t)c->x[0];
    UProcInfo *pi = (UProcInfo *)(uintptr_t)c->x[1];
    Fde f;
    memset(pi, 0, sizeof *pi);
    if (!find_fde(lookup_pc(u), &f)) { c->x[0] = (uint64_t)(int64_t)-6542; return; }  // UNW_ENOINFO
    Rules r;
    run_cfi(&f, lookup_pc(u), &r);
    u->cfa = frame_cfa(u, &r);
    pi->start_ip = f.begin;
    pi->end_ip = f.end;
    pi->lsda = f.lsda;
    pi->handler = f.personality;
    c->x[0] = 0;
}
HLE_FUNC("unw_get_reg", hle_unw_get_reg) {
    EH_LOG("[eh] unw_get_reg cur %llx a1 %llx\n", (unsigned long long)c->x[0], (unsigned long long)c->x[1]);
    UCur *u = (UCur *)(uintptr_t)c->x[0];
    int64_t reg = (int32_t)c->x[1];
    uint64_t *out = (uint64_t *)(uintptr_t)c->x[2];
    if (reg == -1 || reg == 32) *out = u->pc;
    else if (reg == -2 || reg == 31) *out = u->sp;
    else if (reg >= 0 && reg < 31) *out = u->x[reg];
    else { c->x[0] = (uint64_t)(int64_t)-6542; return; }
    c->x[0] = 0;
}
HLE_FUNC("unw_set_reg", hle_unw_set_reg) {
    EH_LOG("[eh] unw_set_reg cur %llx a1 %llx\n", (unsigned long long)c->x[0], (unsigned long long)c->x[1]);
    UCur *u = (UCur *)(uintptr_t)c->x[0];
    int64_t reg = (int32_t)c->x[1];
    uint64_t v = c->x[2];
    if (reg == -1 || reg == 32) u->pc = v;
    else if (reg == -2 || reg == 31) u->sp = v;
    else if (reg >= 0 && reg < 31) u->x[reg] = v;
    else { c->x[0] = (uint64_t)(int64_t)-6542; return; }
    c->x[0] = 0;
}
HLE_FUNC("unw_resume", hle_unw_resume) {
    EH_LOG("[eh] unw_resume cur %llx a1 %llx\n", (unsigned long long)c->x[0], (unsigned long long)c->x[1]);
    UCur *u = (UCur *)(uintptr_t)c->x[0];
    uint64_t pad = u->pc;
    EhFrame *best = NULL;  // the frame of the function holding the pad: the innermost one entered at or below its CFA
    for (EhFrame *f = (EhFrame *)c->eh_top; f; f = f->prev)
        if (pad >= f->lo && pad < f->hi && f->entry_sp <= u->cfa && (!best || f->entry_sp > best->entry_sp)) best = f;
    if (!best) FATAL("[eh] no frame for landing pad %llx (cfa %llx)\n", (unsigned long long)pad, (unsigned long long)u->cfa);
    memcpy(c->x, u->x, 31 * 8);
    c->sp = u->sp;
    c->lp_resume = pad;
    _longjmp(best->buf, 1);
}

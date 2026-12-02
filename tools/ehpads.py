"""C++ landing pads of a module: every landing-pad address named by the LSDAs of its .eh_frame FDEs.

gen.py gives each function that has pads a resume entry (runtime/hle/unwind.c enters a pad by re-running the function
at that label after the unwinder has restored the guest registers). Addresses are module-relative (image offsets).
"""


def _uleb(img, o):
    v = s = 0
    while True:
        b = img[o]
        o += 1
        v |= (b & 0x7F) << s
        s += 7
        if not b & 0x80:
            return v, o


def _sleb(img, o):
    v = s = 0
    while True:
        b = img[o]
        o += 1
        v |= (b & 0x7F) << s
        s += 7
        if not b & 0x80:
            if b & 0x40:
                v -= 1 << s
            return v, o


def _enc(img, o, enc, datarel=0):
    """DWARF pointer decode at image offset o -> (value, new offset). pcrel is relative to the field's own address
    (== image offset: modules are laid out at base + offset)."""
    if enc == 0xFF:
        return None, o
    start = o
    fmt = enc & 0x0F
    if fmt == 0x00:
        v, o = int.from_bytes(img[o:o + 8], 'little'), o + 8
    elif fmt == 0x01:
        v, o = _uleb(img, o)
    elif fmt == 0x02:
        v, o = int.from_bytes(img[o:o + 2], 'little'), o + 2
    elif fmt == 0x03:
        v, o = int.from_bytes(img[o:o + 4], 'little'), o + 4
    elif fmt == 0x04:
        v, o = int.from_bytes(img[o:o + 8], 'little'), o + 8
    elif fmt == 0x09:
        v, o = _sleb(img, o)
    elif fmt == 0x0A:
        v, o = int.from_bytes(img[o:o + 2], 'little', signed=True), o + 2
    elif fmt == 0x0B:
        v, o = int.from_bytes(img[o:o + 4], 'little', signed=True), o + 4
    elif fmt == 0x0C:
        v, o = int.from_bytes(img[o:o + 8], 'little', signed=True), o + 8
    else:
        raise ValueError(f'pointer encoding {enc:#x}')
    app = enc & 0x70
    if app == 0x10:
        v += start
    elif app == 0x30:
        v += datarel
    return v, o


def landing_pads(n):
    """Sorted module-relative addresses of all landing pads (call-site table entries with a nonzero pad)."""
    img, hdr = n.image, n.eh_start
    if not hdr or hdr >= len(img):
        return []
    _, ptr_enc, cnt_enc, tbl_enc = img[hdr:hdr + 4]
    off = hdr + 4
    _, off = _enc(img, off, ptr_enc, hdr)
    count, off = _enc(img, off, cnt_enc, hdr)
    pads = set()
    cies = {}
    for _ in range(count):
        loc, off = _enc(img, off, tbl_enc, hdr)
        fde, off = _enc(img, off, tbl_enc, hdr)
        o = fde
        length = int.from_bytes(img[o:o + 4], 'little')
        end = o + 4 + length
        cie_ptr = int.from_bytes(img[o + 4:o + 8], 'little')
        cie = o + 4 - cie_ptr
        if cie not in cies:
            c = cie + 8 + 1                           # length, id, version
            aug = bytes(img[c:c + 8]).split(b'\0')[0].decode()
            c += len(aug) + 1
            _, c = _uleb(img, c)                      # code align
            _, c = _sleb(img, c)                      # data align
            _, c = _uleb(img, c) if img[cie + 8] >= 3 else (0, c + 1)  # return address register
            r_enc = l_enc = 0xFF
            if aug.startswith('z'):
                _, c = _uleb(img, c)
                for ch in aug[1:]:
                    if ch == 'P':
                        penc = img[c]
                        _, c = _enc(img, c + 1, penc, hdr)
                    elif ch == 'L':
                        l_enc = img[c]
                        c += 1
                    elif ch == 'R':
                        r_enc = img[c]
                        c += 1
            cies[cie] = (aug, r_enc, l_enc)
        aug, r_enc, l_enc = cies[cie]
        if not aug.startswith('z') or l_enc == 0xFF:
            continue
        p = o + 8
        begin, p = _enc(img, p, r_enc, hdr)
        _, p = _enc(img, p, r_enc & 0x0F, hdr)    # range (no application bits)
        alen, p = _uleb(img, p)
        lsda, _ = _enc(img, p, l_enc, hdr)
        if not lsda:
            continue
        q = lsda
        lp_enc = img[q]
        q += 1
        lpstart = begin
        if lp_enc != 0xFF:
            lpstart, q = _enc(img, q, lp_enc, hdr)
        tt_enc = img[q]
        q += 1
        if tt_enc != 0xFF:
            _, q = _uleb(img, q)
        cs_enc = img[q]
        q += 1
        cs_len, q = _uleb(img, q)
        stop = q + cs_len
        while q < stop:
            _, q = _enc(img, q, cs_enc & 0x0F, hdr)
            _, q = _enc(img, q, cs_enc & 0x0F, hdr)
            lp, q = _enc(img, q, cs_enc & 0x0F, hdr)
            _, q = _uleb(img, q)
            if lp:
                pads.add(lpstart + lp)
    return sorted(pads)

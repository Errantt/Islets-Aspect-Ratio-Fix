"""Minimal PE helpers for offline analysis (read-only)."""
import re
import struct


class Pe:
    def __init__(self, path):
        self.d = open(path, 'rb').read()
        d = self.d
        pe = struct.unpack_from('<I', d, 0x3c)[0]
        ns = struct.unpack_from('<H', d, pe + 6)[0]
        osz = struct.unpack_from('<H', d, pe + 20)[0]
        self.base = struct.unpack_from('<Q', d, pe + 24 + 24)[0]
        so = pe + 24 + osz
        self.secs = []
        for i in range(ns):
            n, vs, va, rs, rp = struct.unpack_from('<8sIIII', d, so + i * 40)[:5]
            self.secs.append((n.rstrip(b'\0').decode(), va, vs, rp, rs))

    def sec(self, name):
        return next(s for s in self.secs if s[0] == name)

    def va2off(self, v):
        for n, va, vs, rp, rs in self.secs:
            if self.base + va <= v < self.base + va + rs:
                return v - self.base - va + rp
        return None

    def off2va(self, o):
        for n, va, vs, rp, rs in self.secs:
            if rp <= o < rp + rs:
                return self.base + va + o - rp
        return None

    def secname(self, v):
        for n, va, vs, rp, rs in self.secs:
            if self.base + va <= v < self.base + va + vs:
                return n
        return None

    def cstr(self, v, maxlen=80):
        o = self.va2off(v)
        if o is None:
            return None
        e = self.d.find(b'\0', o, o + maxlen)
        return self.d[o:e if e >= 0 else o + maxlen].decode('latin1')

    def string_vas(self, s, section='.rdata'):
        """VAs of every NUL-delimited copy of s in the section."""
        n, va, vs, rp, rs = self.sec(section)
        needle = b'\0' + s.encode() + b'\0'
        out, o = [], self.d.find(needle, rp, rp + rs)
        while o >= 0:
            out.append(self.off2va(o + 1))
            o = self.d.find(needle, o + 1, rp + rs)
        return out

    def rip_leas(self):
        """Yield (insn_va, reg, target_va) for every 'lea r64,[rip+disp32]' in .text."""
        n, va, vs, rp, rs = self.sec('.text')
        text = self.d[rp:rp + rs]
        for m in re.finditer(rb'[\x48\x4c]\x8d[\x05\x0d\x15\x1d\x25\x2d\x35\x3d]', text):
            i = m.start()
            if i + 7 > len(text):
                continue
            rex, modrm = text[i], text[i + 2]
            reg = ((modrm >> 3) & 7) | (8 if rex & 4 else 0)
            disp = struct.unpack_from('<i', text, i + 3)[0]
            ivaddr = self.base + va + i
            yield ivaddr, reg, ivaddr + 7 + disp

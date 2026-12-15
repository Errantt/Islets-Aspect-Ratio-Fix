"""Find how the GameMaker runtime registers built-in functions.

For each built-in name: find 'lea reg,[rip+name]' sites in .text, then report the
nearby lea of a .text address (the C function) and the next call target.
Usage: python -I tools/find_builtins.py <Islets.exe> [objdump.exe]
"""
import collections
import os
import struct
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pe import Pe  # noqa: E402

NAMES = ["camera_set_view_size", "camera_set_view_pos", "camera_get_view_width", "camera_get_view_height",
         "view_set_wport", "view_set_hport", "surface_resize", "surface_create", "window_set_size",
         "window_get_width", "window_get_height", "display_get_width", "display_get_height",
         "display_set_gui_size", "display_set_gui_maximize", "display_get_gui_width", "display_get_gui_height",
         "application_surface_draw_enable", "window_set_fullscreen"]
REG = ['rax', 'rcx', 'rdx', 'rbx', 'rsp', 'rbp', 'rsi', 'rdi', 'r8', 'r9', 'r10', 'r11', 'r12', 'r13', 'r14', 'r15']


def main():
    pe = Pe(sys.argv[1])
    objdump = sys.argv[2] if len(sys.argv) > 2 else None
    want = {}
    for n in NAMES:
        vs = pe.string_vas(n)
        print(f'{n:34s} strings {[hex(v) for v in vs] or "NOT FOUND"}')
        for v in vs:
            want[v] = n
    by_name = collections.defaultdict(list)
    leas = list(pe.rip_leas())
    for idx, (ip, reg, tgt) in enumerate(leas):
        if tgt in want:
            by_name[want[tgt]].append((idx, ip, reg))
    print()
    results = {}
    for n in NAMES:
        for idx, ip, reg in by_name.get(n, []):
            # .text leas within 3 instructions-worth of leas before/after this one
            near = [(REG[r], hex(t)) for (_, r, t) in leas[max(0, idx - 3):idx + 4]
                    if pe.secname(t) == '.text']
            # first call after the lea
            o = pe.va2off(ip)
            call = None
            for k in range(o, o + 64):
                if pe.d[k] == 0xE8:
                    rel = struct.unpack_from('<i', pe.d, k + 1)[0]
                    call = (hex(pe.off2va(k)), hex(pe.off2va(k) + 5 + rel))
                    break
            print(f'{n:34s} lea {REG[reg]} @ {hex(ip)}  text-leas nearby {near}  first call {call}')
            if reg == 1 and call:
                # the fn is the closest preceding 'lea rdx,[.text]' (args are set up before the call)
                prev = [t for (_, r, t) in leas[max(0, idx - 3):idx] if r == 2 and pe.secname(t) == '.text']
                fns = [hex(prev[-1])] if prev else []
                results.setdefault(n, []).append((fns[-1] if fns else None, call[1]))
    print('\n=== name -> fn VA (registration call target) ===')
    targets = collections.Counter()
    for n in NAMES:
        for fn, tgt in results.get(n, []):
            targets[tgt] += 1
            print(f'{n:34s} {fn}  via {tgt}')
        if n not in results:
            print(f'{n:34s} NOT REGISTERED VIA LEA')
    print('registration call targets:', dict(targets))
    if objdump and by_name.get(NAMES[0]):
        idx, ip, reg = by_name[NAMES[0]][0]
        out = subprocess.run([objdump, '-d', '-M', 'intel', f'--start-address={ip - 48}',
                              f'--stop-address={ip + 64}', sys.argv[1]], capture_output=True, text=True).stdout
        print('\n--- disassembly around', NAMES[0], '---')
        print('\n'.join(out.splitlines()[6:]))


if __name__ == '__main__':
    main()

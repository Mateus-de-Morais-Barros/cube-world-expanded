#!/usr/bin/env python3
"""Ajudante de engenharia reversa do Cube.exe (xrefs e disassembly).

    python tools/cwre.py Cube.exe xref 0x700ac4
    python tools/cwre.py Cube.exe dis  0x4CE6C0 [linhas]
    python tools/cwre.py Cube.exe func 0x4CE6C0     # acha o inicio da funcao e desmonta
"""
import sys, struct, pefile, capstone
p = pefile.PE(sys.argv[1]); base = p.OPTIONAL_HEADER.ImageBase
img = p.get_memory_mapped_image()
text = [s for s in p.sections if s.Name.startswith(b'.text')][0]
T0 = base + text.VirtualAddress; T1 = T0 + text.Misc_VirtualSize
md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32); md.detail = False
def rd(va, n): o = va - base; return bytes(img[o:o+n])
def xrefs(va):
    out = []
    pat = struct.pack('<I', va)
    d = bytes(img[text.VirtualAddress:text.VirtualAddress+text.Misc_VirtualSize])
    i = d.find(pat)
    while i >= 0:
        out.append(T0 + i); i = d.find(pat, i+1)
    return out
def dis(va, n=60):
    code = rd(va, n*8)
    k = 0
    for ins in md.disasm(code, va):
        print('%08x  %-24s %s %s' % (ins.address, ins.bytes.hex(), ins.mnemonic, ins.op_str))
        k += 1
        if k >= n: break
def func_start(va):
    # procura para tras o padrao de fim de funcao anterior (int3 / ret) seguido de inicio
    o = va
    while o > T0:
        b = rd(o-1, 1)
        if b == b'\xcc' and rd(o, 1) != b'\xcc': return o
        o -= 1
    return va
if __name__ == '__main__':
    cmd = sys.argv[2]; a = int(sys.argv[3], 16)
    if cmd == 'xref':
        for x in xrefs(a): print(hex(x), 'func~', hex(func_start(x)))
    elif cmd == 'dis': dis(a, int(sys.argv[4]) if len(sys.argv) > 4 else 60)
    elif cmd == 'func': s = func_start(a); print('start', hex(s)); dis(s, int(sys.argv[4]) if len(sys.argv) > 4 else 120)

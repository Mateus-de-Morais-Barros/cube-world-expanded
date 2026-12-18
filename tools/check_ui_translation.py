#!/usr/bin/env python3
"""Simula, sem abrir o jogo, o que o carregador faz com um ui.txt.

    python tools/check_ui_translation.py "C:/.../Cube.exe" assets/lang/pt-BR/ui.txt

Mostra quantos usos de cada texto serão trocados e quais ficam em inglês porque a
tradução não cabe na instrução "push <tamanho>" (limite de 127 caracteres).
"""
import re
import struct
import sys

import pefile


def parse_ui(path):
    table = {}
    tok = re.compile(r'"((?:[^"\\]|\\.)*)"')
    unesc = lambda s: re.sub(r'\\(.)', lambda m: {'n': '\n', 't': '\t'}.get(m.group(1), m.group(1)), s)
    for line in open(path, encoding='utf-8-sig'):
        line = line.strip()
        if not line or line.startswith('#') or line.startswith('ansi '):
            continue
        parts = tok.findall(line)
        if len(parts) == 2:
            table[unesc(parts[0])] = unesc(parts[1])
    return table


def main(exe, ui):
    table = parse_ui(ui)
    pe = pefile.PE(exe)
    base = pe.OPTIONAL_HEADER.ImageBase
    img = pe.get_memory_mapped_image()
    sec = {s.Name.rstrip(b'\0').decode(): s for s in pe.sections}
    rd, tx = sec['.rdata'], sec['.text']
    rdlo, rdhi = rd.VirtualAddress, rd.VirtualAddress + rd.Misc_VirtualSize
    txlo, txhi = tx.VirtualAddress, tx.VirtualAddress + tx.Misc_VirtualSize
    found, sites, lenpatch, skipped = set(), 0, 0, []
    for blk in pe.DIRECTORY_ENTRY_BASERELOC:
        for e in blk.entries:
            if e.type != 3:
                continue
            v = struct.unpack_from('<I', img, e.rva)[0] - base
            if not (rdlo <= v < rdhi) or v & 1:
                continue
            chars = []
            i = v
            while i + 1 < rdhi and len(chars) < 512:
                c = struct.unpack_from('<H', img, i)[0]
                if c == 0:
                    break
                chars.append(chr(c))
                i += 2
            s = ''.join(chars)
            if s not in table:
                continue
            new = table[s]
            r = e.rva
            has_len = txlo <= r - 3 and r < txhi and img[r - 1] == 0x68 and img[r - 3] == 0x6A and img[r - 2] == len(s)
            if has_len and len(new) > 127:
                skipped.append(s)
                continue
            found.add(s)
            sites += 1
            lenpatch += has_len
    print("textos no arquivo: %d | encontrados no exe: %d | usos trocados: %d (com tamanho fixo: %d)" % (len(table), len(found), sites, lenpatch))
    missing = sorted(set(table) - found)
    if missing:
        print("não encontrados:", missing)
    if skipped:
        print("mantidos em inglês (longos demais):", skipped)


if __name__ == '__main__':
    if len(sys.argv) != 3:
        print(__doc__)
        sys.exit(1)
    main(sys.argv[1], sys.argv[2])

#!/usr/bin/env python3
"""Lista os textos UTF-16 do Cube.exe que o código usa (via tabela de relocação).

    pip install pefile
    python tools/find_wide_strings.py "C:/.../Cube World/Cube.exe" textos.json

Saída: JSON com rva, texto e número de usos. Serve para achar textos de interface
para traduzir (assets/lang/<idioma>/ui.txt) e para validar a tradução:
    python tools/ui_ptbr_source.py textos.json
"""
import pefile, struct, sys, json, collections
p=pefile.PE(sys.argv[1]); base=p.OPTIONAL_HEADER.ImageBase
img=p.get_memory_mapped_image()
rd=[s for s in p.sections if s.Name.startswith(b'.rdata')][0]
lo=rd.VirtualAddress; hi=lo+rd.Misc_VirtualSize
refs=collections.defaultdict(list)
for blk in p.DIRECTORY_ENTRY_BASERELOC:
    for e in blk.entries:
        if e.type!=3: continue
        val=struct.unpack_from('<I',img,e.rva)[0]-base
        if lo<=val<hi: refs[val].append(e.rva)
def wstr(rva):
    out=[];i=rva
    while i+1<len(img):
        c=struct.unpack_from('<H',img,i)[0]
        if c==0: break
        out.append(c); i+=2
        if len(out)>400: return None
    try: s=''.join(map(chr,out))
    except: return None
    return s
res=[]
for rva,locs in sorted(refs.items()):
    if rva%2: continue
    s=wstr(rva)
    if not s or len(s)<2: continue
    # printable check
    if not all(32<=ord(ch)<0x250 or ch in '\n\t' for ch in s): continue
    if sum(ch.isalpha() for ch in s)<2: continue
    # ensure preceded by end (not middle of string) - allow
    res.append({'rva':rva,'text':s,'refs':len(locs)})
json.dump(res,open(sys.argv[2],'w'),ensure_ascii=False,indent=0)
print(len(res))

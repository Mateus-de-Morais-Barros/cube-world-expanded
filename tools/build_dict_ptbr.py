# -*- coding: utf-8 -*-
"""Gera assets/lang/pt-BR/dict.xml a partir da estrutura do dict_en.xml original.

Uso:
    python tools/cwdb.py extract "C:/caminho/Cube World/data4.db" extraido/data4
    python tools/build_dict_ptbr.py extraido/data4/dict_en.xml

O dict_en.xml original NÃO vai para o repositório (é arquivo do jogo). Ele só serve
para manter a mesma ordem e as mesmas chaves; todo o texto vem de dict_ptbr_*.py.
"""
import os
import sys
import xml.etree.ElementTree as ET
from xml.sax.saxutils import escape

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from dict_ptbr_names import CREATURES, OBJECTS, ITEMS, MATERIALS, ADJ, LANDSCAPES, SCENERY  # noqa: E402
from dict_ptbr_speech import SPEECH  # noqa: E402

LOCATION_TAGS = {"in", "on", "at", "the", "in2"}


def attr(v):
    return escape(v, {'"': "&quot;"})


def name_entry(key, tags, children):
    t = ' tags="%s"' % attr(tags) if tags else ""
    body = "".join("\n    <%s>%s</%s>" % (c, escape(v), c) for c, v in children)
    return '  <name key="%s"%s>%s\n  </name>' % (attr(key), t, body)


def speech_text(value):
    paras = value if isinstance(value, list) else [value]
    if len(paras) == 1:
        return "\n    " + escape(paras[0]) + "\n  "
    return "\n    " + "\n    %\n    ".join(escape(p) for p in paras) + "\n  "


def build(src):
    root = ET.parse(src).getroot()
    out, missing = [], []
    for e in root:
        key = e.get("key")
        orig_tags = (e.get("tags") or "").split()
        kids = {c.tag: (c.text or "").strip() for c in e}
        if e.tag == "speech":
            if key in SPEECH:
                out.append('  <speech key="%s">%s</speech>' % (attr(key), speech_text(SPEECH[key])))
            else:
                missing.append(("speech", key))
                out.append(ET.tostring(e, encoding="unicode").strip())
            continue
        if e.tag == "landscape":
            if key in LANDSCAPES:
                vals = LANDSCAPES[key]
                names = ["normal", "to", "in", "the"]
                body = "".join("\n    <%s>%s</%s>" % (n, escape(v), n) for n, v in zip(names, vals) if n in kids or n == "normal")
                out.append('  <landscape key="%s">%s\n  </landscape>' % (attr(key), body))
            else:
                missing.append(("landscape", key))
                out.append(ET.tostring(e, encoding="unicode").strip())
            continue

        # <name> entries
        is_scenery = "@" in kids.get("singular", "") or bool(LOCATION_TAGS & set(orig_tags))
        if is_scenery and key in SCENERY:
            tags, sing = SCENERY[key]
            children = [("singular", sing)]
            for extra in ("dativ", "akkusativ"):
                if extra in kids:
                    children.append((extra, sing))
            out.append(name_entry(key, tags, children))
        elif key in ADJ:
            m, f, p = ADJ[key]
            text = kids.get("m", "")
            fmt = "@ {} de #" if "#" in text else "@ {}"
            out.append(name_entry(key, "", [("m", fmt.format(m)), ("f", fmt.format(f)), ("n", fmt.format(m)), ("p", fmt.format(p))]))
        elif key in MATERIALS:
            sing, item = MATERIALS[key]
            out.append(name_entry(key, "", [("singular", sing), ("item", item)]))
        elif key in CREATURES or key in ITEMS:
            tags, sing, plur = CREATURES.get(key) or ITEMS[key]
            children = [("singular", sing)]
            if "plural" in kids:
                children.append(("plural", plur))
            out.append(name_entry(key, tags, children))
        elif key in OBJECTS:
            out.append(name_entry(key, "", [("singular", OBJECTS[key])]))
        else:
            missing.append(("name", key))
            out.append(ET.tostring(e, encoding="unicode").strip())

    xml = '\ufeff<?xml version="1.0" encoding="utf-8"?>\n<!-- Cube World Expanded: tradução PT-BR (gerado por tools/build_dict_ptbr.py) -->\n<root>\n\n'
    xml += "\n\n".join(out) + "\n\n</root>\n"
    return xml, missing


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return 1
    xml, missing = build(sys.argv[1])
    ET.fromstring(xml.lstrip("\ufeff").encode("utf-8"))  # must still be valid XML
    here = os.path.dirname(os.path.abspath(__file__))
    out = os.path.normpath(os.path.join(here, "..", "assets", "lang", "pt-BR", "dict.xml"))
    with open(out, "w", encoding="utf-8", newline="\r\n") as f:
        f.write(xml)
    print("ok:", out)
    if missing:
        print("Sem tradução (mantido o original):", missing)
    return 0


if __name__ == "__main__":
    sys.exit(main())

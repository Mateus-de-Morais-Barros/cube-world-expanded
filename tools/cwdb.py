#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Lê e grava os pacotes de dados do Cube World alpha (data1.db .. data4.db).

    python tools/cwdb.py list    data4.db
    python tools/cwdb.py extract data1.db pasta_saida      # todos os arquivos
    python tools/cwdb.py extract data4.db saida dict_en.xml # só alguns
    python tools/cwdb.py pack    data1.db pasta_com_arquivos  # insere/substitui (edita o .db!)

Cada .db é um SQLite com a tabela blobs(key, value). Os bytes de cada arquivo são
invertidos e embaralhados com uma chave fixa de 44 números (formato documentado por
DRayX no projeto cuwo; esta é uma implementação independente).
Use "pack" só em cópias: o instalador já faz isso sozinho a partir de assets/overrides.
"""
import os
import sqlite3
import sys

KEY = [4242, 9551, 840, 84800, 9242, 9846, 127, 9, 9483, 394, 123, 4834, 32444,
       24355, 2433, 17, 34234, 42342, 4243, 14, 184934, 1987, 3094, 1901, 89409,
       4813, 37, 143, 3490, 19483, 1343, 432, 84732, 9184, 9612, 1233, 3434, 1839,
       2984, 1993, 2984, 4895, 816583, 13]


def decode(data):
    d = bytearray((~b) & 0xFF for b in data)
    n = len(d)
    for i in range(n - 1, -1, -1):
        j = (i + KEY[i % 44]) % n
        d[i], d[j] = d[j], d[i]
    return bytes(d)


def encode(data):
    d = bytearray((~b) & 0xFF for b in data)
    n = len(d)
    for i in range(n):
        j = (i + KEY[i % 44]) % n
        d[i], d[j] = d[j], d[i]
    return bytes(d)


def cmd_list(db):
    con = sqlite3.connect(db)
    for key, size in con.execute("SELECT key, length(value) FROM blobs ORDER BY key"):
        print("%10d  %s" % (size, key))


def cmd_extract(db, out, only):
    os.makedirs(out, exist_ok=True)
    con = sqlite3.connect(db)
    n = 0
    for key, value in con.execute("SELECT key, value FROM blobs"):
        if only and key not in only:
            continue
        with open(os.path.join(out, key), "wb") as f:
            f.write(decode(value))
        n += 1
    print("%d arquivos extraídos para %s" % (n, out))


def cmd_pack(db, folder):
    con = sqlite3.connect(db)
    n = 0
    for name in sorted(os.listdir(folder)):
        path = os.path.join(folder, name)
        if not os.path.isfile(path):
            continue
        with open(path, "rb") as f:
            con.execute("INSERT OR REPLACE INTO blobs(key, value) VALUES(?, ?)", (name, encode(f.read())))
        n += 1
    con.commit()
    print("%d arquivos gravados em %s" % (n, db))


def main(argv):
    if len(argv) < 3:
        print(__doc__)
        return 1
    cmd, db = argv[1], argv[2]
    if cmd == "list":
        cmd_list(db)
    elif cmd == "extract" and len(argv) >= 4:
        cmd_extract(db, argv[3], set(argv[4:]))
    elif cmd == "pack" and len(argv) >= 4:
        cmd_pack(db, argv[3])
    else:
        print(__doc__)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))

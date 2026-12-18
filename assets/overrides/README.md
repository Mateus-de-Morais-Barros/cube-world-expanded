# Assets substituídos

Coloque aqui arquivos que devem substituir (ou se somar a) os do jogo. Use exatamente o
mesmo nome do arquivo original. Rode o instalador de novo para aplicar.

| Pasta | Pacote do jogo | Conteúdo |
|---|---|---|
| `data1/` | data1.db | modelos `.cub` (2857) |
| `data2/` | data2.db | sons `.wav` (93) |
| `data3/` | data3.db | ícones `.png` da interface (104) |
| `data4/` | data4.db | dicionário `.xml` (use `assets/lang` para traduções) |

Para ver os nomes originais, extraia o pacote do seu jogo:

```
python tools/cwdb.py list "C:\...\Cube World\data3.db"
python tools/cwdb.py extract "C:\...\Cube World\data3.db" extraido\data3
```

Não coloque arquivos originais do jogo no repositório, só os que você criou.
O instalador aceita as extensões `.cub`, `.wav`, `.png`, `.xml` e `.ogg`.

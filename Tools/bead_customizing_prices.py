"""Ajusta as duracoes/precos da Customizacao da Perola (S2C 2644, lista 4: {u8 linha, u8 duracao, u16 Gems}).

O seletor do cliente mostra so as duracoes com preco > 0, na ordem da lista; o servidor valida e cobra pela mesma lista
(WorldSvr/BlessingBeadService.c). Linhas 1-6 = Perolas Abencoadas (com percentual); 7-10 = Premium (Superior, Extra, Suprema,
Extrema), mantidas como no oficial. Duracoes = item_duration do caz.enc (1 = 1 h, 8 = 12 h, 9 = 1 dia, 15 = 15 dias, 17 = 30 dias).
Uso: python3 -I bead_customizing_prices.py <entrada oficial .bin> <saida .bin>
"""
import struct, sys

# Pedido do usuario (17/11): 1 h, 12 h, 1 dia, 15 dias, 30 dias nas linhas de baixo, preco crescendo com os dias, igual para todas
PLAN = [(1, 1), (8, 12), (9, 24), (15, 324), (17, 576)]
FILLER = [2, 3, 4, 5, 6, 7, 10, 11, 12, 13, 14, 16]  # duracoes escondidas (preco 0) para completar as 12 posicoes da linha
ROWS = range(1, 7)

# Faixa do seletor de percentual das linhas de baixo (lista 3: {u8 linha, u16 minimo, u16 maximo}); oficial = 30..200
PERCENT_RANGE = (10, 1000)

src, dst = sys.argv[1], sys.argv[2]
b = bytearray(open(src, 'rb').read())
n1, n2, n3 = b[2], b[3], b[4]
off3 = 11 + n1 * 3 + n2 * 3
for i in range(n3):
    row, lo, hi = struct.unpack_from('<BHH', b, off3 + i * 5)
    if row in ROWS and hi > 0:
        struct.pack_into('<BHH', b, off3 + i * 5, row, *PERCENT_RANGE)
n4 = struct.unpack_from('<H', b, 5)[0]
off4 = 11 + n1 * 3 + n2 * 3 + n3 * 5
entries = [list(struct.unpack_from('<BBH', b, off4 + i * 4)) for i in range(n4)]
for row in ROWS:
    slots = [i for i, e in enumerate(entries) if e[0] == row]
    plan = PLAN + [(d, 0) for d in FILLER if d not in {p[0] for p in PLAN}]
    if len(slots) > len(plan): raise SystemExit('linha %d tem %d posicoes' % (row, len(slots)))
    for slot, (duration, price) in zip(slots, plan):
        entries[slot] = [row, duration, price]
for i, e in enumerate(entries):
    struct.pack_into('<BBH', b, off4 + i * 4, *e)
open(dst, 'wb').write(b)
for row in range(1, 11):
    print(row, [(e[1], e[2]) for e in entries if e[0] == row and e[2] > 0])

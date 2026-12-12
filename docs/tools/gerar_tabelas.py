"""Gera docs/CABAL_DADOS.md com tabelas tiradas dos dados do cliente EP42 (somente leitura).

Fonte: XML extraídos dos .enc do cliente EP42 (versão 681) em
reports/cabal-ep42-network-20261028/ep42-data-audit/extracted e o mobserver.dat do cliente.
Uso: py -3 -I docs/tools/gerar_tabelas.py
"""
import re, struct
import xml.etree.ElementTree as E
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
EXTRACTED = Path(r'C:\REA-Workspace\reports\cabal-ep42-network-20261028\ep42-data-audit\extracted')
MOBSERVER = Path(r'D:\Program Files (x86)\CABAL Online (Emulado)\Data\mobserver.dat')
OUT = ROOT / 'docs' / 'CABAL_DADOS.md'

STYLES = {1: 'Guerreiro (WA)', 2: 'Duelista (BL)', 3: 'Mago (WI)', 4: 'Arqueiro Arcano (FA)', 5: 'Guardião Arcano (FS)',
          6: 'Espadachim Arcano (FB)', 7: 'Gladiador (GL)', 8: 'Atirador Arcano (FG)', 9: 'Mago Negro (DM)'}

msg_text = (EXTRACTED / 'Language' / 'Portuguese' / 'cabal_msg.enc.bin').read_bytes().decode('latin-1')
MSG = {m.group(1): m.group(2) for m in re.finditer(r'<msg id="([^"]+)"[^>]*?cont="([^"]*)"', msg_text)}
xml = lambda name: E.parse(EXTRACTED / name).getroot()

L = ['# CABAL EP42 — tabelas dos dados do cliente', '',
     '> Gerado por `docs/tools/gerar_tabelas.py` a partir dos `.enc` do cliente EP42 (versão 681). Não editar à mão;',
     '> rode o script de novo. Nomes vêm do `cabal_msg` em português do próprio cliente.', '']

# Classes: atributos iniciais e ponto de partida
rank = xml('rank.enc.xml')
# Mesmas consultas do emulador: cabal.char_init.init e cabal.initstat.initstat
init = {int(n.get('style')): n.attrib for n in rank.find('char_init').iter('init') if n.get('style')}
stat = {int(n.get('id')): n.attrib for n in rank.find('initstat').iter('initstat') if n.get('id')}
L += ['## Classes (estilos de batalha)', '', '| Estilo | Classe | FOR | DES | INT | HP inicial | MP inicial | Mapa inicial (x,y) |', '|---|---|---|---|---|---|---|---|']
for s in sorted(STYLES):
    i, t = init.get(s, {}), stat.get(s, {})
    world = i.get('world_id', '')
    L.append(f"| {s} | {STYLES[s]} | {t.get('str', '')} | {t.get('dex', '')} | {t.get('int', '')} | {i.get('hp', '')} | {i.get('mp', '')} | "
             f"{MSG.get('world' + world, world)} ({i.get('x', '')},{i.get('y', '')}) |")
L.append('')

# Mapas
cabal = xml('cabal.enc.xml')
maps = {m.get('world_id'): m.attrib for m in cabal.find('map').iter('map_index')}
L += ['## Mapas (mundos)', '', '| ID | Nome | Arquivo do mapa | Tipo | Warp de morte | Warp de retorno |', '|---|---|---|---|---|---|']
for w in sorted(cabal.find('cabal_world').iter('world'), key=lambda w: int(w.get('id'))):
    m = maps.get(w.get('id'), {})
    L.append(f"| {w.get('id')} | {MSG.get('world' + w.get('id'), '')} | {w.get('map_file', '')} | {w.get('type', '')} | "
             f"{m.get('dead_warp', '')} | {m.get('return_warp', '')} |")
L.append('')

# Dungeons
L += ['## Dungeons (cont, cont2, cont3)', '', '| ID | Arquivo | Mapa | Nível mín. | Máx. jogadores | Tipo | Tempo (s) | Item de entrada |', '|---|---|---|---|---|---|---|---|']
for f in ('cont.enc.xml', 'cont2.enc.xml', 'cont3.enc.xml'):
    for d in xml(f).iter('dungeon'):
        if not d.get('id'):
            continue
        L.append(f"| {d.get('id')} | {f.split('.')[0]} | {MSG.get('world' + (d.get('world_id') or ''), d.get('world_id', ''))} | "
                 f"{d.get('enter_cd_level', d.get('level', ''))} | {d.get('max_user', '')} | {d.get('dungeon_type', '')} | "
                 f"{d.get('mission_timeout', '')} | {d.get('enter_cd_item', '')} |")
L.append('')

# Níveis
L += ['## Experiência por nível (level.enc)', '', '| Nível | EXP do nível | EXP acumulada |', '|---|---|---|']
for c in xml('level.enc.xml').find('level_up').iter('con'):
    lv = int(c.get('level'))
    if lv <= 10 or lv % 10 == 0:
        L.append(f"| {lv} | {c.get('exp')} | {c.get('accuexp')} |")
L += ['', 'Tabela completa (200 níveis) no `level.enc`. Mostrados os níveis 1–10 e múltiplos de 10.', '']

# Honra
L += ['## Graus de honra (Const.enc, cabal_reputation)', '', '| Grau | Nome | Honra mínima | Promove em |', '|---|---|---|---|']
for r in xml('Const.enc.xml').find('cabal_reputation').iter('reputation'):
    L.append(f"| {r.get('class')} | {MSG.get(r.get('class_name', ''), r.get('class_name', ''))} | {r.get('min_reputation')} | {r.get('promote_reputation')} |")
L.append('')

# Mobs
if MOBSERVER.exists():
    data = MOBSERVER.read_bytes()
    count = len(data) // 259
    rows = []
    for i in range(count):
        rec = data[i * 259:(i + 1) * 259]
        level = struct.unpack_from('<i', rec, 0)[0]
        hp = struct.unpack_from('<d', rec, 4)[0]
        if level or hp:
            rows.append((i, level, int(hp), struct.unpack_from('<i', rec, 96)[0]))
    L += ['## Monstros (mobserver.dat)', '', f'{len(rows)} espécies com dados. Registro de 259 bytes: nível Int32 +0, HP Float64 +4,',
          'EXP Int32 +96 (ver `WorldSvr/MobServerArchive.h`). Amostra das 40 primeiras:', '',
          '| Espécie | Nome | Nível | HP | EXP |', '|---|---|---|---|---|']
    for i, level, hp, exp in rows[:40]:
        L.append(f"| {i} | {MSG.get('monster%d' % i, '')} | {level} | {hp} | {exp} |")
    L.append('')

OUT.write_text('\n'.join(L) + '\n', encoding='utf-8')
print(OUT, len(L), 'linhas')

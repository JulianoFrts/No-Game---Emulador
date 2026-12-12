"""Alcance real no mapa da instancia: para cada portao preso de um log de bot, diz se o mob que abre (ou o proprio portao)
fica a ate 2 tiles de alguma celula alcancavel a pe a partir de onde o bot parou, com os portoes ainda fechados como parede.
Uso: py -I gate_reach.py <ServerData> <pasta events (world*.jsonl + tiles/)> <bot.log> [...]"""
import collections
import json
import pathlib
import re
import sys

ATTR = re.compile(r'(\w+)="([^"]*)"')
SIZE = 256


def load(path, tag):
    return [dict(ATTR.findall(m.group(1))) for m in
            re.finditer(rf'<{tag}\s([^>]*)/>', pathlib.Path(path).read_text(encoding='utf-8', errors='replace'))]


def plans(events_dir, wanted):
    found = {}
    for path in sorted(pathlib.Path(events_dir).glob('world*.jsonl')):
        for line in path.open(encoding='utf-8', errors='replace'):
            if '"dungeon_plan"' not in line:
                continue
            try:
                event = json.loads(line)
            except ValueError:
                continue
            key = (event.get('dungeon'), event.get('owner'))
            if key in wanted:
                found[key] = event
    return found


def cells_of(text):
    out = []
    for part in text.split(','):
        bits = part.split(':')
        if len(bits) >= 2 and bits[0].isdigit() and bits[1].isdigit():
            out.append((int(bits[0]), int(bits[1])))
    return out


def reachable(blocked, start):
    seen = bytearray(SIZE * SIZE)
    if not (0 <= start[0] < SIZE and 0 <= start[1] < SIZE):
        return seen
    queue = collections.deque([start])
    seen[start[0] + start[1] * SIZE] = 1
    while queue:
        x, y = queue.popleft()
        for dx in (-1, 0, 1):
            for dy in (-1, 0, 1):
                nx, ny = x + dx, y + dy
                if not (dx or dy) or not (0 <= nx < SIZE and 0 <= ny < SIZE):
                    continue
                if blocked[nx + ny * SIZE] or seen[nx + ny * SIZE]:
                    continue
                if dx and dy and (blocked[nx + y * SIZE] or blocked[x + ny * SIZE]):
                    continue
                seen[nx + ny * SIZE] = 1
                queue.append((nx, ny))
    return seen


def near(seen, x, y, reach=2):
    return any(0 <= x + dx < SIZE and 0 <= y + dy < SIZE and seen[x + dx + (y + dy) * SIZE]
               for dx in range(-reach, reach + 1) for dy in range(-reach, reach + 1))


def main():
    sd, events_dir, logs = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2]), sys.argv[3:]
    mobs = load(sd / 'quest_dungeon_mobs.xml', 'mob')
    acts = load(sd / 'quest_dungeon_act_group.xml', 'act')
    trigs = load(sd / 'quest_dungeon_trigger_to_event.xml', 'trigger')
    gates = load(sd / 'quest_dungeon_mission_mobs.xml', 'mob')
    runs = []
    for log in logs:
        text = pathlib.Path(log).read_text(encoding='utf-8', errors='replace')
        events = [json.loads(l.strip()) for l in text.splitlines() if l.strip().startswith('{')]
        start = next((e for e in events if e.get('type') == 'dungeon_start'), None)
        pos = re.search(r'pos=\((\d+),(\d+)\)', text)
        if start and pos:
            runs.append((log, text, events, start, (int(pos.group(1)), int(pos.group(2)))))
    found = plans(events_dir, {(s['dungeon'], s['owner']) for _, _, _, s, _ in runs})
    for log, text, events, start, pos in runs:
        did = start['dungeon']
        plan = found.get((did, start['owner']))
        if not plan:
            print(f'=== {did}: sem dungeon_plan no EventLog')
            continue
        raw = (events_dir / plan['tiles']).read_bytes()
        blocked = bytearray(raw[8:8 + SIZE * SIZE])
        closed = collections.Counter(e['mob'] for e in events if e.get('type') == 'gate_close')
        opened = collections.Counter(e['mob'] for e in events if e.get('type') == 'gate_open')
        stuck = [m for m in closed if closed[m] > opened[m]]
        pm = {int(m['MobIdx']): m for m in mobs if m.get('PPIdx') == str(did)}
        gate_cells = {int(g['MMapidx']): cells_of(g.get('Cells', '')) for g in gates if g.get('QDungeonIdx') == str(did)}
        for g in stuck:
            for x, y in gate_cells.get(g, []):
                if 0 <= x < SIZE and 0 <= y < SIZE:
                    blocked[x + y * SIZE] = 1
        seen = reachable(blocked, pos)
        area = sum(seen)
        print(f'=== {did} parou em {pos} area_alcancavel={area} tiles portoes_presos={stuck}')
        for kind, rows in (('portal', plan.get('portals') or []), ('npc', plan.get('npcs') or [])):
            pts = [(r.get('x'), r.get('y')) for r in rows if isinstance(r, dict) and r.get('x') is not None]
            ok = [p for p in pts if near(seen, p[0], p[1])]
            if pts:
                print(f'  {kind}s alcancaveis {len(ok)}/{len(pts)}: {ok[:6]}')
        for g in stuck:
            m = pm.get(g, {})
            gx, gy = int(m.get('PosX', -9)), int(m.get('PosY', -9))
            rem = [a for a in acts if a.get('QDungeonIdx') == str(did) and a.get('TgtMMapIdx') == str(g)
                   and a.get('TgtAction') in ('2', '4', '7', '9')]
            openers = set()
            for a in rem:
                for t in trigs:
                    if t.get('QDungeonIdx') == str(did) and t.get('EvtActGroupIdx') == a['EvtActGroupIdx']:
                        openers |= {k for k, v in pm.items() if v.get('TrgIdxKill') == t['TrgIdx']}
            print(f'  portao {g} ({gx},{gy}) celulas={len(gate_cells.get(g, []))} portao_ao_alcance={near(seen, gx, gy)} '
                  f'abre_por={"quebra" if not rem else "morte de " + str(sorted(openers)[:8])}')
            for k in sorted(openers)[:8]:
                v = pm[k]
                x, y = int(v['PosX']), int(v['PosY'])
                print(f'    mob {k} esp={v["SpeciesIdx"]} ({x},{y}) SpawnDefault={v["SpawnDefault"]} TrgSpawn={v["TrgIdxSpawn"]} '
                      f'ao_alcance={near(seen, x, y)}')


main()

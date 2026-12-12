"""Junta os logs dos bots de varias rodadas e classifica o que falta em cada dungeon.

Uso: py -I analyze_runs.py <catalogo.csv> <saida_prefixo> <pasta_rodada[:ondas]> [...]
     ondas = lista de ondas validas da rodada (ex.: full_run_20261121_r1:1,2,3,4,5); sem ':' = todas.
Gera <saida_prefixo>.csv (uma linha por dungeon e rodada) e <saida_prefixo>.md (pendencias agrupadas).
"""
import collections
import csv
import json
import pathlib
import re
import sys

RESULT = re.compile(r'^dungeon=(\d+) resultado=(\w+) detalhe="([^"]*)".*?ataques=(\d+) mortes=(\d+) tempo=(\d+)s', re.M)
LOGIN_FAIL = re.compile(r'falha ao entrar no mundo: (\S+)')
NAME = re.compile(r'bot(\d+)_d(\d+)_ch(\d+)\.log$')


def parse_log(path):
    text = path.read_text(encoding='utf-8', errors='replace')
    m = NAME.search(path.name)
    row = {'dungeon': int(m.group(2)), 'canal': int(m.group(3)), 'bot': int(m.group(1))}
    r = RESULT.search(text)
    if r:
        row.update(resultado=r.group(2), detalhe=r.group(3), ataques=int(r.group(4)), mortes=int(r.group(5)), tempo=int(r.group(6)))
    else:
        f = LOGIN_FAIL.search(text)
        row.update(resultado='falha_login' if f else 'sem_resultado', detalhe=f.group(1) if f else 'bot encerrado por tempo ou sem linha final',
                   ataques=0, mortes=0, tempo=0)
    ev = collections.Counter()
    spawned, killed, ignored = set(), set(), collections.Counter()
    species_alive = collections.Counter()
    for line in text.splitlines():
        line = line.strip()
        if not line.startswith('{'):
            continue
        try:
            e = json.loads(line)
        except ValueError:
            continue
        t = e.get('type')
        ev[t] += 1
        if t == 'mob_spawn':
            spawned.add((e.get('inst'), e.get('mob'), e.get('species')))
        elif t == 'mob_kill':
            killed.add((e.get('inst'), e.get('mob'), e.get('species')))
        elif t == 'bot_target_ignored':
            ignored[e.get('species')] += 1
    for key in spawned - killed:
        species_alive[key[2]] += 1
    det = row['detalhe']
    vivos = re.search(r'mobs_vivos=(\d+)', det)
    row.update(
        mobs_vivos=int(vivos.group(1)) if vivos else '',
        nascidos=len(spawned), mortos=len(killed & spawned),
        ignorados=sum(ignored.values()), especies_ignoradas=' '.join(f'{s}x{n}' for s, n in ignored.most_common(5)),
        especies_vivas=' '.join(f'{s}x{n}' for s, n in species_alive.most_common(5)),
        portao_fechou=ev['gate_close'], portao_abriu=ev['gate_open'],
        gatilhos=ev['trigger_fired'], acoes=ev['action_run'], salas=ev['room_change'],
        pq_aberta=ev['party_quest_open'], pq_fechada=ev['party_quest_close'],
        fim=ev['dungeon_end'], conversas_npc=ev['bot_npc'], portal=ev['bot_portal'],
        iniciou=ev['dungeon_start'],
    )
    return row


def classify(row):
    res = row['resultado']
    if res in ('concluida', 'concluida_sem_combate'):
        return 'ok'
    if res == 'falha_login':
        return 'falha_login (canal fora)'
    if res == 'sem_resultado':
        return 'travou na entrada ou laco (encerrado por tempo)' if not row['iniciou'] else 'laco/sem fim (encerrado por tempo)'
    if res in ('entrada_recusada', 'entrada_inexistente', 'sem_plano'):
        return res
    if res == 'desconectado':
        return 'desconectado'
    if res == 'travou':
        if row['portao_fechou'] > row['portao_abriu']:
            return 'travou: portao fechado nao reabriu'
        if row['ignorados'] and row['mobs_vivos'] and row['ignorados'] >= 1 and row['especies_ignoradas']:
            return 'travou: mob que nao morre (30 golpes)'
        if row['pq_aberta'] > row['pq_fechada']:
            return 'travou: quest de grupo nao fechou'
        return 'travou: mobs fora de alcance (caminho/mapa)'
    return res


def main():
    catalog = {}
    with open(sys.argv[1], encoding='utf-8') as f:
        for r in csv.DictReader(f):
            catalog[int(r['id'])] = r['nome']
    out = pathlib.Path(sys.argv[2])
    rows = []
    for spec in sys.argv[3:]:
        folder, _, waves = spec.partition(':')
        allowed = {f'wave_{w}' for w in waves.split(',')} if waves else None
        run = pathlib.Path(folder).name
        for log in sorted(pathlib.Path(folder).glob('wave_*/bot*.log')):
            if allowed and log.parent.name not in allowed:
                continue
            row = parse_log(log)
            row['rodada'] = run
            row['onda'] = log.parent.name
            row['nome'] = catalog.get(row['dungeon'], '?')
            row['classe'] = classify(row)
            rows.append(row)
    fields = ['dungeon', 'nome', 'rodada', 'onda', 'canal', 'resultado', 'classe', 'detalhe', 'tempo', 'ataques', 'nascidos', 'mortos',
              'mobs_vivos', 'especies_vivas', 'ignorados', 'especies_ignoradas', 'portao_fechou', 'portao_abriu', 'gatilhos', 'acoes',
              'salas', 'pq_aberta', 'pq_fechada', 'conversas_npc', 'portal', 'fim', 'iniciou', 'bot', 'mortes']
    with open(out.with_suffix('.csv'), 'w', newline='', encoding='utf-8-sig') as f:
        w = csv.DictWriter(f, fieldnames=fields)
        w.writeheader()
        w.writerows(rows)

    by_dungeon = collections.defaultdict(list)
    for r in rows:
        by_dungeon[r['dungeon']].append(r)
    final = {}
    for did, rs in by_dungeon.items():
        classes = [r['classe'] for r in rs]
        if all(c == 'ok' for c in classes):
            final[did] = 'ok'
        elif any(c == 'ok' for c in classes):
            final[did] = 'instavel (ok numa rodada, falha noutra)'
        else:
            final[did] = collections.Counter(classes).most_common(1)[0][0]
    groups = collections.defaultdict(list)
    for did, c in final.items():
        groups[c].append(did)
    lines = ['# Varredura das dungeons com bots', '',
             f'Rodadas: {", ".join(sys.argv[3:])}. Dungeons vistas: {len(final)}. Registros de bot: {len(rows)}.', '',
             '| Situacao final | Dungeons |', '|---|---:|']
    for c, ids in sorted(groups.items(), key=lambda kv: -len(kv[1])):
        lines.append(f'| {c} | {len(ids)} |')
    for c, ids in sorted(groups.items(), key=lambda kv: -len(kv[1])):
        if c == 'ok':
            continue
        lines += ['', f'## {c} ({len(ids)})', '', '| ID | Dungeon | Rodadas (resultado/detalhe) | Vivos/nascidos | Especies vivas | Ignoradas | Portoes f/a |', '|---:|---|---|---|---|---|---|']
        for did in sorted(ids):
            rs = by_dungeon[did]
            last = rs[-1]
            res = '; '.join(f"{r['rodada'][-3:]}:{r['resultado']}" for r in rs)
            lines.append(f"| {did} | {last['nome']} | {res} | {last['mobs_vivos']}/{last['nascidos']} | {last['especies_vivas']} | "
                         f"{last['especies_ignoradas']} | {last['portao_fechou']}/{last['portao_abriu']} |")
    out.with_suffix('.md').write_text('\n'.join(lines) + '\n', encoding='utf-8')
    for c, ids in sorted(groups.items(), key=lambda kv: -len(kv[1])):
        print(f'{len(ids):4d}  {c}')


main()

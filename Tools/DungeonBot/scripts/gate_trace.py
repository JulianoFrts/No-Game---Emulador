"""Para cada portao que fechou e nao abriu num log de bot, mostra o que no roteiro deveria abri-lo.
Uso: py -I gate_trace.py <ServerData> <bot.log> [...]
Portao = mob com celulas em quest_dungeon_mission_mobs (ou MissionGate=1); abre quando o mob morre ou e removido
(golpe do jogador ou acao KILL=2 / DELETE=4 / SOFT_DELETE=7 de um grupo disparado por gatilho)."""
import collections
import json
import pathlib
import re
import sys

ACTIONS = {1: 'SPAWN', 2: 'KILL', 3: 'REVIVE', 4: 'DELETE', 5: 'CHANGE', 6: 'EVENT_CALL', 7: 'SOFT_DELETE', 9: 'KILL_BY_LINK', 10: 'RANDOM', 11: 'REVIVE_COUNTER'}
ATTR = re.compile(r'(\w+)="([^"]*)"')


def load(path, tag):
    rows = []
    for m in re.finditer(rf'<{tag}\s([^>]*)/>', pathlib.Path(path).read_text(encoding='utf-8', errors='replace')):
        rows.append(dict(ATTR.findall(m.group(1))))
    return rows


def main():
    sd = pathlib.Path(sys.argv[1])
    mobs = load(sd / 'quest_dungeon_mobs.xml', 'mob')
    acts = load(sd / 'quest_dungeon_act_group.xml', 'act')
    trigs = load(sd / 'quest_dungeon_trigger_to_event.xml', 'trigger')
    gates = load(sd / 'quest_dungeon_mission_mobs.xml', 'mob')
    for log in sys.argv[2:]:
        text = pathlib.Path(log).read_text(encoding='utf-8', errors='replace')
        did = int(re.search(r'_d(\d+)_', log).group(1))
        events = [json.loads(l.strip()) for l in text.splitlines() if l.strip().startswith('{')]
        closed = collections.Counter(e['mob'] for e in events if e.get('type') == 'gate_close')
        opened = collections.Counter(e['mob'] for e in events if e.get('type') == 'gate_open')
        fired = collections.Counter(e.get('trigger') for e in events if e.get('type') == 'trigger_fired')
        groups_run = collections.Counter(e.get('group') for e in events if e.get('type') in ('action_run', 'action_group'))
        killed = collections.Counter(e['mob'] for e in events if e.get('type') == 'mob_kill')
        ignored = collections.Counter(e.get('mob') for e in events if e.get('type') == 'bot_target_ignored')
        stuck = [m for m in closed if closed[m] > opened[m]]
        res = re.search(r'resultado=(\w+)', text)
        print(f'=== {did} resultado={res.group(1) if res else "?"} portoes_presos={stuck}')
        pmobs = {int(m['MobIdx']): m for m in mobs if m.get('PPIdx') == str(did)}
        for g in stuck:
            m = pmobs.get(g, {})
            cells = [x['Cells'] for x in gates if x.get('QDungeonIdx') == str(did) and x.get('MMapidx') == str(g)]
            print(f'  portao mob={g} especie={m.get("SpeciesIdx")} SpawnDefault={m.get("SpawnDefault")} TrgSpawn={m.get("TrgIdxSpawn")} '
                  f'TrgKill={m.get("TrgIdxKill")} MissionGate={m.get("MissionGate", "")} celulas={cells[:1]} '
                  f'morto_pelo_bot={killed[g]} ignorado={ignored[g]}')
            removers = [a for a in acts if a.get('QDungeonIdx') == str(did) and a.get('TgtMMapIdx') == str(g)
                        and int(a.get('TgtAction', 0)) in (2, 4, 7, 9)]
            if not removers:
                print('    nenhuma acao do roteiro remove este portao -> so abre quebrando (golpe do jogador)')
            for a in removers:
                grp = a.get('EvtActGroupIdx')
                ts = [t for t in trigs if t.get('QDungeonIdx') == str(did) and t.get('EvtActGroupIdx') == grp]
                for t in ts or [{}]:
                    tid = t.get('TrgIdx')
                    live, dead = t.get('LiveStateMMapIdx', ''), t.get('DeadStateMMapIdx', '')
                    need_dead = [int(x) for x in re.findall(r'\d+', dead)]
                    need_live = [int(x) for x in re.findall(r'\d+', live)]
                    miss_dead = [x for x in need_dead if not killed[x]]
                    who = [k for k, v in pmobs.items() if v.get('TrgIdxKill') == tid or v.get('TrgIdxSpawn') == tid]
                    print(f'    acao {ACTIONS.get(int(a["TgtAction"]), a["TgtAction"])} grupo={grp} rodou={groups_run[int(grp)] if grp and grp.isdigit() else 0} '
                          f'<- gatilho={tid} tipo={t.get("TrgType")} disparou={fired[int(tid)] if tid else 0} npc={t.get("TrgNpcIdx")} '
                          f'exige_mortos={need_dead} faltam={miss_dead} exige_vivos={need_live} mobs_que_disparam={who[:8]}')


main()

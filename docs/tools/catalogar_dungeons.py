"""Cruza os dados extraídos do EP42 com as referências locais, em modo leitura."""
import argparse
from collections import Counter, defaultdict
from hashlib import sha256
import json
from pathlib import Path
import re
from xml.etree import ElementTree as ET


def index(elements, key):
    return {element.attrib[key]: element.attrib for element in elements if key in element.attrib}


def group(elements, key):
    rows = defaultdict(list)
    for element in elements:
        rows[element.attrib[key]].append(element.attrib)
    return rows


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--extracted', type=Path, required=True)
    parser.add_argument('--server', type=Path, required=True)
    parser.add_argument('--breaklee', type=Path, required=True)
    parser.add_argument('--items', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    sources = {}

    def read(path, source):
        data = path.read_bytes()
        sources[f'{source}/{path.name}'] = sha256(data).hexdigest()
        return data

    def client(name):
        return ET.fromstring(read(args.extracted / (name + '.enc.xml'), 'cliente_extraido'))

    def server(name):
        return ET.fromstring(read(args.server / ('quest_dungeon_' + name + '.xml'), 'server_data'))

    messages = read(args.extracted / 'Language/Portuguese/cabal_msg.enc.bin', 'cliente_extraido').decode('latin-1')
    labels = dict(re.findall(r'<msg id="([^"]+)"[^>]*?cont="([^"]*)"', messages))
    item_catalog = json.loads(read(args.items, 'editor'))['items']
    maps = client('cabal')
    worlds = index(maps.findall('cabal_world/world'), 'id')
    map_info = index(maps.findall('map/map_index'), 'world_id')
    warp_points = maps.findall('warp_point/warp_index')
    client_warp_points = client('Warp').findall('warp_point/warp_index')
    portals = defaultdict(list)
    for world in maps.findall('warp_npc/world'):
        for npc in world.findall('npc'):
            for gate in npc.findall('warp_list'):
                if gate.get('type') in ('1', '2'):
                    portals[gate.get('target_id')].append({
                        'world_id': world.get('id'), 'npc_id': npc.get('id'), **gate.attrib,
                    })

    quest = client('quest')
    quest_links = defaultdict(list)
    for node in quest.findall('cabal_quest/quest'):
        for target in node.iter('dungeon'):
            quest_links[target.get('id')].append({
                'quest_id': node.get('quest_id'), 'name_key': node.get('name'),
                'name_pt': labels.get(node.get('name')), **target.attrib,
            })
    mission_flow = {node.get('id'): [
        {'order': step.get('order'), 'series': [
            {**series.attrib, 'missions': [mission.attrib for mission in series.findall('mission')]}
            for series in step.findall('series')
        ]} for step in node.findall('mission_order')
    ] for node in quest.findall('cabal_mission_flow/mission_dungeon')}

    legacy = index(server('list'), 'QDungeonIdx')
    patterns = index(server('pattern_parts'), 'PPIdx')
    spawns = group(server('mobs'), 'PPIdx')
    triggers = group(server('trigger_to_event'), 'QDungeonIdx')
    actions = group(server('act_group'), 'QDungeonIdx')
    timers = group(server('time_controls'), 'Dungeon_Index')
    terrain = group(server('mission_mobs'), 'QDungeonIdx')
    defense = group(server('arena_defense'), 'Dungeon_ID')
    server_dp = index(server('dp'), 'Dungeon_Index')

    archives = {}
    for path in sorted(args.breaklee.glob('Dungeon_*.xml')):
        raw = path.read_bytes()
        root = ET.fromstring(raw)
        key = root.attrib['DungeonIndex']
        if path.stem != 'Dungeon_' + key or key in archives:
            raise ValueError(f'ID inconsistente no Breaklee em {path}')
        archives[key] = {
            'file': path.name, 'sha256': sha256(raw).hexdigest(),
            'sections': dict(Counter(child.tag for child in root)),
        }

    archived_parts = {}
    for path in sorted((args.breaklee / 'PatternPart').glob('PatternPart_*.xml')):
        raw = path.read_bytes()
        root = ET.fromstring(raw)
        key = root.attrib['Index']
        if path.stem != 'PatternPart_' + key or key in archived_parts:
            raise ValueError(f'Parte inconsistente no Breaklee em {path}')
        archived_parts[key] = {
            'file': 'PatternPart/' + path.name, 'sha256': sha256(raw).hexdigest(),
            'sections': dict(Counter(child.tag for child in root)),
            'species_ids': sorted({int(mob.attrib['SpeciesIndex']) for mob in root.findall('Mob')}),
        }

    conts = {name: client(name) for name in ('cont', 'cont2', 'cont3')}
    points = defaultdict(list)
    boost_limits = defaultdict(list)
    for name, document in conts.items():
        for point in document.findall('dungeon_point/md'):
            points[point.get('index')].append({'source': name, **point.attrib})
        for limit in document.findall('dungeon_boost_limit/md'):
            boost_limits[limit.get('index')].append(limit.attrib)
    time_limits = client('dungeon_timelimit')
    time_groups = group(time_limits.findall('dungeon_group/group'), 'dungeonidx')

    records = []
    for source, document in conts.items():
        section = document.find('cabal_quest_dungeon' if source == 'cont' else 'cabal_mission_dungeon')
        local_parts = index(section.findall('pp'), 'id')
        for node in section.findall('dungeon'):
            data = node.attrib
            dungeon_id = data['id']
            world_id = data['world_id']
            part_ids = [part.strip() for part in data['pp_id'].split(',') if part.strip()]
            warp = int(data['enter_warp_id'])
            item = item_catalog.get(data['enter_cd_item'], {})
            records.append({
                'id': int(dungeon_id), 'source': source + '.enc', 'client': data,
                'world_name_pt': labels.get('world' + world_id),
                'world_record': worlds.get(world_id), 'map_record': map_info.get(world_id),
                'max_players': int(data.get('max_user') or data.get('user_count') or '0'),
                'editor_entry_item_label_pt': item.get('name'),
                'entry_warp': warp_points[warp - 1].attrib if 0 < warp <= len(warp_points) else None,
                'warp_enc_same_index': (
                    client_warp_points[warp - 1].attrib if 0 < warp <= len(client_warp_points) else None
                ),
                'portal_candidates': portals[dungeon_id],
                'quest_links': quest_links[dungeon_id], 'mission_flow': mission_flow.get(dungeon_id),
                'client_dp_rows': points[dungeon_id], 'server_legacy_dp': server_dp.get(dungeon_id),
                'time_groups': time_groups[dungeon_id], 'boost_limit_rows': boost_limits[dungeon_id],
                'pattern_parts': [
                    {'id': part, 'client': local_parts.get(part), 'server_legacy': patterns.get(part),
                     'server_spawn_rows': len(spawns[part]),
                     'server_species_ids': sorted({int(mob['SpeciesIdx']) for mob in spawns[part]}),
                     'breaklee': archived_parts.get(part)}
                    for part in part_ids
                ],
                'server_legacy': legacy.get(dungeon_id),
                'server_trigger_rows': len(triggers[dungeon_id]),
                'server_action_rows': len(actions[dungeon_id]),
                'server_time_control_rows': len(timers[dungeon_id]),
                'server_mission_terrain_rows': len(terrain[dungeon_id]),
                'server_arena_defense_rows': len(defense[dungeon_id]),
                'breaklee': archives.get(dungeon_id),
            })

    ids = {str(row['id']) for row in records}
    if len(ids) != len(records):
        raise ValueError('IDs duplicados nas tabelas principais do cliente')
    supplemental = {}
    for name in ('ChallengeDungeon', 'ChallengeMissionData', 'GuildDungeon',
                 'BossArena', 'DungeonBoost', 'Solo_raid'):
        document = client(name)
        supplemental[name + '.enc'] = {
            'sections': {section.tag: len(section) for section in document},
            'dungeon_references': [
                {'tag': node.tag, **node.attrib}
                for node in document.iter()
                if any(key.lower().replace('_', '') in ('dungeonid', 'dungeonidx') for key in node.attrib)
            ],
        }
    stats = {
        'client_ids': len(ids), 'by_source': dict(Counter(row['source'] for row in records)),
        'client_world_ids': len({row['client']['world_id'] for row in records}),
        'legacy_index_overlap': len(ids & legacy.keys()),
        'with_server_spawn_rows': sum(any(part['server_spawn_rows'] for part in row['pattern_parts']) for row in records),
        'with_server_triggers': sum(bool(row['server_trigger_rows']) for row in records),
        'with_quest_links': sum(bool(row['quest_links']) for row in records),
        'with_mission_flow': sum(bool(row['mission_flow']) for row in records),
        'with_client_dp': sum(bool(row['client_dp_rows']) for row in records),
        'with_time_group': sum(bool(row['time_groups']) for row in records),
        'without_main_warp_index': sum(row['entry_warp'] is None for row in records),
        'main_warp_world_mismatches': [
            row['id'] for row in records if row['entry_warp']
            and row['entry_warp']['WorldIdx'] != row['client']['world_id']
        ],
        'breaklee_files': len(archives),
        'breaklee_overlap': len(ids & archives.keys()),
        'breaklee_only_ids': sorted(int(key) for key in archives.keys() - ids),
        'ids_with_both_legacy_and_breaklee': len(ids & legacy.keys() & archives.keys()),
        'breaklee_pattern_files': len(archived_parts),
        'with_breaklee_pattern_spawns': sum(any(
            part['breaklee'] and part['breaklee']['sections'].get('Mob') for part in row['pattern_parts']
        ) for row in records),
    }
    result = {
        'scope': 'EP42 build 681, tabelas principais cont/cont2/cont3. Presença de dados não comprova disponibilidade ou execução.',
        'notes': [
            'DungeonID, WorldID, ID do warp e ID da pattern part são chaves distintas.',
            'O rótulo PT é do mundo. Várias dificuldades podem usar o mesmo nome ou arquivo MCL.',
            'O rótulo do item é uma consulta literal ao editor. Validar IDs/variantes no cliente e na captura.',
            'Entradas do Breaklee são referência de outra versão. Seções vazias não provam que o conteúdo está completo.',
            'Índice legado e XMLs de spawn/gatilho descrevem coberturas diferentes.',
        ],
        'stats': stats,
        'supplemental_client_tables': supplemental,
        'source_sha256': dict(sorted(sources.items())),
        'dungeons': sorted(records, key=lambda row: row['id']),
    }
    args.output.write_text(json.dumps(result, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
    print(json.dumps(stats, ensure_ascii=False))


if __name__ == '__main__':
    main()

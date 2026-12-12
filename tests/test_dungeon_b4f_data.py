import heapq
import itertools
import sys
import unittest
from collections import defaultdict
from pathlib import Path
from xml.etree import ElementTree


ROOT = Path(__file__).resolve().parents[1]
DATA = ROOT / 'ServerData'
sys.path.insert(0, str(ROOT / 'scripts'))
import align_b4f_b2f_ep42_ids as ep42_align


def rows(name, key='QDungeonIdx', dungeon='4384'):
    return [row for row in ElementTree.parse(DATA / f'quest_dungeon_{name}.xml').getroot()
            if row.get(key) == dungeon]


def ids(value):
    return {int(number) for number in value.split(',') if number.strip()}


class TowerDungeonDataTest(unittest.TestCase):
    def run_route(self, dungeon, final_chest, attackable_gate_species=()):
        mobs = {int(row.get('MobIdx')): row for row in rows('mobs', 'PPIdx', dungeon)}
        triggers = defaultdict(list)
        groups = defaultdict(list)
        for row in rows('trigger_to_event', dungeon=dungeon):
            triggers[int(row.get('TrgIdx'))].append(row)
        for row in rows('act_group', dungeon=dungeon):
            groups[int(row.get('EvtActGroupIdx'))].append(row)
        gates = {int(row.get('MMapidx')) for row in rows('mission_mobs', dungeon=dungeon)}

        queue, live, dead, kill_times = [], set(), set(), {}
        order = itertools.count()

        def schedule(time, action, mob):
            heapq.heappush(queue, (time, next(order), action, mob))

        def fire(time, trigger):
            for row in triggers.get(trigger, ()):
                required_live = ids(row.get('LiveStateMMapIdx'))
                required_dead = ids(row.get('DeadStateMMapIdx'))
                if required_live & dead or not required_dead <= dead:
                    continue
                for rule in groups[int(row.get('EvtActGroupIdx'))]:
                    schedule(time + int(rule.get('EvtDelay')), int(rule.get('TgtAction')), int(rule.get('TgtMMapIdx')))

        for row in rows('start_kill', dungeon=dungeon):
            index = int(row.get('MobIdx'))
            dead.add(index)
            fire(0, int(mobs[index].get('TrgIdxKill')))
        for index, row in mobs.items():
            if row.get('SpawnDefault') == '1' and index not in dead:
                schedule(0, 1, index)
        for _ in range(12000):
            if not queue:
                break
            time, _, action, index = heapq.heappop(queue)
            row = mobs[index]
            if action == 1 and index not in live:
                live.add(index)
                dead.discard(index)
                fire(time, int(row.get('TrgIdxSpawn')))
                species = row.get('SpeciesIdx')
                if species != '646' and (index not in gates or species in attackable_gate_species):
                    schedule(time + 4000, 2, index)
            elif action == 2 and index in live:
                live.remove(index)
                dead.add(index)
                kill_times[index] = time
                fire(time, int(row.get('TrgIdxKill')))
                if index == final_chest:
                    break
            elif action == 4:
                if index in live:
                    live.remove(index)
                    dead.add(index)
            elif action == 6:
                fire(time, index)
        return mobs, triggers, groups, gates, kill_times

    def test_b4f_references_and_path_to_the_completion_chest(self):
        mobs, triggers, groups, gates, kill_times = self.run_route('4384', 493, ('4344', '4354'))
        self.assertIn(2, mobs, 'The first boss should be present in the instance')
        self.assertEqual([mobs[index].get('SpeciesIdx') for index in (2, 69, 226, 283, 487, 488)],
                         ['4336', '4337', '4340', '4341', '4342', '4343'])
        self.assertEqual(mobs[493].get('SpeciesIdx'), '1177')
        self.assertTrue(set(int(mob.get('SpeciesIdx')) for mob in mobs.values()) <=
                        {646, 648, 649, 1177, *range(4336, 4363)})
        for mob in mobs.values():
            for field in ('TrgIdxSpawn', 'TrgIdxKill'):
                index = int(mob.get(field))
                self.assertTrue(index == 0 or index in triggers)
        for group in triggers.values():
            for row in group:
                self.assertLessEqual(ids(row.get('LiveStateMMapIdx')) | ids(row.get('DeadStateMMapIdx')), mobs.keys())
                self.assertIn(int(row.get('EvtActGroupIdx')), groups)
        for group in groups.values():
            for row in group:
                self.assertIn(int(row.get('TgtMMapIdx')), mobs)
        self.assertEqual(len(gates), 33)
        self.assertLessEqual(gates, mobs.keys())
        self.assertIn(493, kill_times, 'The completion chest must be reachable from the initial room')

    def test_b2f_jumar_starts_the_remaining_gate_sequence(self):
        _, _, _, gates, kill_times = self.run_route('4365', 594)
        self.assertIn(164, kill_times, 'Jumar Carbo must be reachable')
        self.assertIn(281, kill_times, 'Fellins Luerow must spawn after Jumar')
        self.assertLess(kill_times[164], kill_times[281])
        self.assertLess(kill_times[281], kill_times[100])
        self.assertLessEqual(gates, kill_times.keys())
        self.assertLess(kill_times[580], kill_times[594])

    def test_b2f_diagonal_gate_covers_the_ep42_cells(self):
        gate = next(row for row in rows('mission_mobs', dungeon='4365') if row.get('MMapidx') == '175')
        self.assertEqual(set(gate.get('Cells').split(',')), {
            '198:195', '199:196', '200:197', '201:198', '202:199', '202:200', '201:199',
            '200:198', '199:197', '198:196', '197:195', '201:201', '201:200',
        })

    def test_b4f_option_pools_drops_and_clear_condition(self):
        pools_root = ElementTree.parse(DATA / 'quest_dungeon_option_pools.xml').getroot()
        pools = {int(el.get('Index')): el for el in pools_root if el.get('Index')}
        for pid in range(119, 124):
            self.assertIn(pid, pools)
            force_types = {int(g.get('ItemType')) for g in pools[pid].find('ForceOptionPool')}
            self.assertTrue({5, 6, 7, 8, 9, 10, 11, 12, 131}.issubset(force_types))

        drops_root = ElementTree.parse(DATA / 'quest_dungeon_drops.xml').getroot()
        dg = drops_root.find('./dungeon[@QDungeonIdx="4384"]')
        self.assertIsNotNone(dg)
        species_items = {pool.get('SpeciesIdx'): list(pool) for pool in dg}
        self.assertEqual(set(species_items), {'648', '649', '1177', '4340', '4343'})

        all_item_kinds = set()
        for items in species_items.values():
            for item in items:
                opt_pool = int(item.get('OptPoolIdx', '0'))
                if opt_pool != 0:
                    self.assertIn(opt_pool, pools)
                all_item_kinds.add(item.get('ItemKind'))
        self.assertIn('33558393', all_item_kinds)
        self.assertIn('33557993', all_item_kinds)
        self.assertIn('34082274', all_item_kinds)
        self.assertIn('34082274', {it.get('ItemKind') for it in species_items['648']})
        self.assertIn('34082274', {it.get('ItemKind') for it in species_items['649']})
        self.assertIn('33558393', {it.get('ItemKind') for it in species_items['1177']})
        self.assertIn('33557993', {it.get('ItemKind') for it in species_items['1177']})

        clears = rows('clear_condition', dungeon='4384')
        self.assertEqual(len(clears), 1)
        self.assertEqual(clears[0].get('MobIdx'), '488')
        self.assertEqual(clears[0].get('RequiresKill'), '1')

    def test_b4f_no_duplicate_boss_172_and_delayed_adds_deleted(self):
        acts = rows('act_group', dungeon='4384')
        g169 = [r for r in acts if r.get('EvtActGroupIdx') == '169']
        self.assertIn('69', {r.get('TgtMMapIdx') for r in g169 if r.get('TgtAction') == '1'})
        self.assertFalse(any(r.get('TgtMMapIdx') == '53' for r in g169))

        g102_del = {r.get('TgtMMapIdx') for r in acts if r.get('EvtActGroupIdx') == '102' and r.get('TgtAction') == '4'}
        self.assertTrue({'230', '231', '232', '233', '287'}.issubset(g102_del))

        g151_del = {r.get('TgtMMapIdx') for r in acts if r.get('EvtActGroupIdx') == '151' and r.get('TgtAction') == '4'}
        dummy_4352 = {239, 249, 250, 251, 252, 254, 255, 256, 257, 266, 268, 269}
        self.assertTrue({str(i) for i in dummy_4352}.issubset(g151_del))

        trgs84 = {r.get('TrgIdx'): r for r in rows('trigger_to_event', dungeon='4384')}
        self.assertEqual(ids(trgs84['170'].get('DeadStateMMapIdx')), {231, 232, 233})
        self.assertEqual(ids(trgs84['171'].get('DeadStateMMapIdx')), {230, 232, 233})
        self.assertEqual(ids(trgs84['172'].get('DeadStateMMapIdx')), {230, 231, 233})
        self.assertEqual(ids(trgs84['173'].get('DeadStateMMapIdx')), {230, 231, 232})
        g174_spawn = {r.get('TgtMMapIdx') for r in acts if r.get('EvtActGroupIdx') == '174' and r.get('TgtAction') == '1'}
        self.assertEqual(g174_spawn, {'230', '231', '232', '233', '287'})

    def test_b3f_p2_controllers_and_completion_chest(self):
        _, _, _, _, kill_times = self.run_route('4377', 149, ('3743', '3750'))
        for controller in (27, 61, 65, 102, 111, 133, 161, 149):
            self.assertIn(controller, kill_times, f'4377 controller/chest {controller} must be killed')

    def test_b4f_and_b2f_match_ep42_client_world_metadata(self):
        client_data = ep42_align.DEFAULT_CLIENT_DATA
        if not (client_data / 'World' / 'world172.enc').exists():
            self.skipTest('EP42 client Data directory not present')

        ep42 = ep42_align.load_ep42_client_constraints(client_data)
        ok, errs = ep42_align.validate_aligned_state(ep42)
        self.assertTrue(ok, f'EP42 alignment errors: {errs}')

        mobs84 = {int(r.get('MobIdx')): r for r in rows('mobs', 'PPIdx', '4384')}
        mm84 = {int(r.get('MMapidx')): r for r in rows('mission_mobs', dungeon='4384')}
        self.assertEqual(set(ep42['real_gates_172']), {15, 165, 181, 225, 238, 270, 286})
        for gid, ginfo in ep42['real_gates_172'].items():
            self.assertIn(gid, mm84)
            self.assertEqual(set(mm84[gid].get('Cells').split(',')), set(ginfo['cells'].split(',')))

        all_gate_slots = set(ep42['real_gates_172']) | ep42['dummy_gates_172']
        combat_species = set(range(4336, 4348)) | {4354}
        combat_on_gate = [idx for idx, r in mobs84.items() if int(r.get('SpeciesIdx')) in combat_species and idx in all_gate_slots]
        self.assertEqual(combat_on_gate, [])

        m4348 = [idx for idx, r in mobs84.items() if r.get('SpeciesIdx') == '4348']
        m4352 = [idx for idx, r in mobs84.items() if r.get('SpeciesIdx') == '4352']
        self.assertEqual(len(m4348), 178)
        self.assertEqual(len(m4352), 12)
        self.assertTrue(set(m4348) <= ep42['dummy_gates_172'])
        self.assertTrue(set(m4352) <= ep42['dummy_gates_172'])

        for guard in ep42['immune_guards_172']:
            self.assertIn(guard, mobs84)
        self.assertEqual(mobs84[230].get('SpeciesIdx'), '4346')
        for npc_trig in ep42['npc_ids_172']:
            self.assertIn(npc_trig, mobs84)
            self.assertEqual(mobs84[npc_trig].get('SpawnDefault'), '1')

        mm65 = {int(r.get('MMapidx')): r for r in rows('mission_mobs', dungeon='4365')}
        self.assertEqual(set(ep42['real_gates_151']), {32, 62, 100, 175, 243})
        for gid, ginfo in ep42['real_gates_151'].items():
            self.assertIn(gid, mm65)
            self.assertEqual(set(mm65[gid].get('Cells').split(',')), set(ginfo['cells'].split(',')))
        for im in ep42['immune_151']:
            self.assertEqual(mm65[int(im['target'])].get('GuardIdx'), im['id'])


if __name__ == '__main__':
    unittest.main()

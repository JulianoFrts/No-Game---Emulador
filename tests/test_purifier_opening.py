import unittest
from collections import defaultdict
from pathlib import Path
from xml.etree import ElementTree


DATA = Path(__file__).resolve().parents[1] / 'ServerData'


def dungeon_rows(filename, key):
    return [row.attrib for row in ElementTree.parse(DATA / filename).getroot()
            if row.get(key) == '4377']


class PurifierProgressionTest(unittest.TestCase):
    def test_required_groups_reach_the_legendary_chest(self):
        mobs = {int(row['MobIdx']): row for row in dungeon_rows('quest_dungeon_mobs.xml', 'PPIdx')}
        triggers = {int(row['TrgIdx']): row for row in dungeon_rows('quest_dungeon_trigger_to_event.xml', 'QDungeonIdx')}
        actions = defaultdict(list)
        for row in dungeon_rows('quest_dungeon_act_group.xml', 'QDungeonIdx'):
            actions[int(row['EvtActGroupIdx'])].append((int(row['TgtAction']), int(row['TgtMMapIdx'])))

        spawned = {index for index, row in mobs.items() if row['SpawnDefault'] == '1'}
        dead = set()

        def defeat(index):
            self.assertIn(index, spawned)
            self.assertNotIn(index, dead)
            dead.add(index)
            trigger = triggers.get(int(mobs[index]['TrgIdxKill']))
            if trigger is None:
                return
            required = {int(item) for item in trigger['DeadStateMMapIdx'].split(',') if item}
            live = {int(item) for item in trigger['LiveStateMMapIdx'].split(',') if item}
            if not required.issubset(dead) or not live.issubset(spawned - dead):
                return
            for action, target in actions[int(trigger['EvtActGroupIdx'])]:
                self.assertIn(target, mobs)
                if action == 1:
                    self.assertNotIn(target, spawned)
                    spawned.add(target)
                else:
                    self.assertIn(action, (2, 4))
                    if action == 2:
                        self.assertIn(target, spawned)
                    dead.add(target)

        phases = [
            ((170, 169, 168, 3, 2, 1, 0), range(15, 19)),
            ((17, 18, 15, 16), range(19, 23)),
            ((22, 21, 20, 19), (23,)),
            ((23,), (24,)),
            ((24,), (39, 42, 43)),
            ((43, 39, 42), (41, 44, 45, 46, 47)),
            ((44, 45, 41, 46), (48, 49, 50, 51, 174, 175, 176, 177)),
            ((47,), (58,)),
            ((58,), range(70, 78)),
            (tuple(reversed(range(70, 78))), range(78, 85)),
            (tuple(reversed(range(78, 85))), (98,)),
            ((98,), (*range(112, 121), 129)),
            ((129, *range(120, 111, -1)), (130,)),
            ((130,), (141, *range(143, 149))),
            ((141,), (149,)),
        ]
        for wave, next_wave in phases:
            for index in wave:
                self.assertTrue(set(next_wave).isdisjoint(spawned))
                defeat(index)
            self.assertTrue(set(next_wave).issubset(spawned))

        self.assertTrue({4, 29, 60, 59, 99, 101}.issubset(dead))
        self.assertEqual([mobs[index]['SpeciesIdx'] for index in (23, 47, 84, 129, 141)],
                         ['3747', '3748', '3749', '3750', '3751'])
        self.assertEqual([mobs[index]['SpeciesIdx'] for index in (24, 58, 98, 130, 149)],
                         ['648', '648', '649', '649', '1177'])
        self.assertEqual({index for index in spawned - dead if mobs[index]['SpeciesIdx'] == '1177'}, {149})
        defeat(149)
        self.assertIn(149, dead)


if __name__ == '__main__':
    unittest.main()

import heapq
import itertools
import pathlib
import struct
import unittest
from collections import defaultdict
from xml.etree import ElementTree

ROOT = pathlib.Path(__file__).resolve().parents[1]
SD = ROOT / "ServerData"
CLIENT_DATA = pathlib.Path(r"D:\Program Files (x86)\CABAL Online (Emulado)\Data")


def load_tiles(path: pathlib.Path):
    content = path.read_bytes()
    version, = struct.unpack_from("<I", content)
    offset = 132 + (4 if version > 1005 else 0)
    effects, = struct.unpack_from("<I", content, offset)
    offset += 4
    for _ in range(effects):
        length, = struct.unpack_from("<H", content, offset)
        offset += 18 + length
    textures, = struct.unpack_from("<I", content, offset)
    offset += 4
    for _ in range(textures):
        length, = struct.unpack_from("<I", content, offset)
        offset += 4 + length
    offset += 12 + 257 * 257 * 4
    return struct.unpack_from("<65536I", content, offset)


def rows(name, key="QDungeonIdx", dungeon="4385"):
    return [r.attrib for r in ElementTree.parse(SD / f"quest_dungeon_{name}.xml").getroot() if r.get(key) == dungeon]


def ids(value):
    return {int(v) for v in value.split(",") if v.strip()}


class HoliaExediumDataTest(unittest.TestCase):
    def test_mob_species_definitions_exist(self):
        orders = {el.get("order"): el.attrib for el in ElementTree.parse(SD / "mob.xml").getroot() if el.get("order")}
        for sp in range(4372, 4384):
            self.assertIn(str(sp), orders)
        for boss in ("4373", "4375", "4378", "4380"):
            self.assertEqual(orders[boss]["Boss"], "1")
        for gate in ("4381", "4382"):
            self.assertEqual(orders[gate]["Property"], "3")
            self.assertEqual(orders[gate]["canatk"], "0")

    def test_walkability_gates_and_clear_condition(self):
        tiles = load_tiles(CLIENT_DATA / "Map/world_117.mcl")
        mobs = {int(r["MobIdx"]): r for r in rows("mobs", "PPIdx")}
        gates = {int(r["MMapidx"]): r for r in rows("mission_mobs")}
        self.assertEqual(set(gates), {33, 72, 104, 113})
        self.assertEqual(gates[113].get("GuardIdx"), "163")

        gate_cells = set()
        for gid in (33, 72, 104):
            for tok in gates[gid]["Cells"].split(","):
                x, y = map(int, tok.split(":"))
                gate_cells.add((x, y))

        for idx, mob in mobs.items():
            x, y = int(mob["PosX"]), int(mob["PosY"])
            self.assertEqual(tiles[x * 256 + y] & 0x1000001, 0, f"Unwalkable mob {idx} at {(x,y)}")
            if idx not in (33, 72, 104):
                self.assertNotIn((x, y), gate_cells)

        clears = rows("clear_condition")
        self.assertEqual(len(clears), 1)
        self.assertEqual(clears[0]["MobIdx"], "113")
        self.assertEqual(clears[0]["RequiresKill"], "1")

        drops_root = ElementTree.parse(SD / "quest_dungeon_drops.xml").getroot()
        drop_dg = drops_root.find('./dungeon[@QDungeonIdx="4385"]')
        self.assertIsNotNone(drop_dg)
        pools = {p.get("SpeciesIdx"): [i.get("ItemKind") for i in p] for p in drop_dg}
        self.assertEqual(set(pools), {"648", "649", "1177"})
        self.assertIn("33557993", pools["1177"])
        self.assertIn("34082274", pools["1177"])

    def test_event_simulation_reaches_legendary_chest_with_no_live_markers(self):
        mobs = {int(r["MobIdx"]): r for r in rows("mobs", "PPIdx")}
        triggers = defaultdict(list)
        groups = defaultdict(list)
        for r in rows("trigger_to_event"):
            triggers[int(r["TrgIdx"])].append(r)
        for r in rows("act_group"):
            groups[int(r["EvtActGroupIdx"])].append(r)

        queue, live, dead, kill_times = [], set(), set(), {}
        order = itertools.count()

        def schedule(time, action, mob):
            heapq.heappush(queue, (time, next(order), action, mob))

        def fire(time, trigger):
            for r in triggers.get(trigger, ()):
                if ids(r["LiveStateMMapIdx"]) & dead or not ids(r["DeadStateMMapIdx"]) <= dead:
                    continue
                for rule in groups[int(r["EvtActGroupIdx"])]:
                    schedule(time + int(rule["EvtDelay"]), int(rule["TgtAction"]), int(rule["TgtMMapIdx"]))

        for idx, r in mobs.items():
            if r["SpawnDefault"] == "1":
                schedule(0, 1, idx)

        for _ in range(5000):
            if not queue:
                break
            time, _, action, idx = heapq.heappop(queue)
            row = mobs[idx]
            if action == 1 and idx not in live:
                live.add(idx)
                dead.discard(idx)
                if row["SpeciesIdx"] != "646" and idx not in (33, 72, 104):
                    if idx == 113 and 163 in live:
                        schedule(time + 2000, 2, idx)
                    else:
                        schedule(time + 1000, 2, idx)
            elif action == 2 and idx in live:
                live.remove(idx)
                dead.add(idx)
                kill_times[idx] = time
                fire(time, int(row["TrgIdxKill"]))
            elif action == 4:
                if idx in live:
                    live.remove(idx)
                    dead.add(idx)

        self.assertIn(6, kill_times)
        self.assertIn(46, kill_times)
        self.assertIn(90, kill_times)
        self.assertIn(113, kill_times)
        self.assertIn(166, kill_times)
        self.assertEqual(mobs[166]["SpeciesIdx"], "1177")
        self.assertLess(kill_times[113], kill_times[166])
        self.assertEqual(live, set(), f"Leftover live entities after clear: {live}")


if __name__ == "__main__":
    unittest.main()

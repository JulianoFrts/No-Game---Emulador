"""Gera ServerData/quest_dungeon_clear_condition.scp a partir do [ClearCondition] oficial (EP36),
só para dungeons que o nosso servidor carrega (dungeon_summary do eventos.jsonl).

Uso: python3 make_clear_condition_xml.py <MissionDungeon.scp> <eventos.jsonl> <saida.scp>
"""
import json
import sys
from server_data_scp import write_archive

scp_path, events_path, out_path = sys.argv[1:]
loaded = set()
with open(events_path, encoding="utf-8", errors="replace") as handle:
    for line in handle:
        if '"dungeon_summary"' in line:
            loaded.add(json.loads(line)["dungeon"])

rows, inside, skipped = [], False, []
with open(scp_path, encoding="latin-1") as handle:
    for raw in handle:
        fields = raw.rstrip("\r\n").split("\t")
        if fields[0].startswith("["):
            inside = fields[0].strip() == "[ClearCondition]"
            continue
        if not inside or len(fields) < 3 or not fields[1].strip().isdigit():
            continue
        dungeon = int(fields[1])
        mobs = ",".join(str(int(m)) for m in fields[2].split(",") if m.strip().isdigit())
        (rows if dungeon in loaded else skipped).append((dungeon, mobs))

archive = [
    ("quest_dungeon_clear_condition", -1, {}),
    ("imported_data", 0, {"source": "ep36-cabalova-clear-condition"}),
]
archive.extend(("clear", 0, {"QDungeonIdx": dungeon, "MobIdx": mobs}) for dungeon, mobs in sorted(rows))
write_archive(out_path, archive)
print(f"escritas={len(rows)} ignoradas(dungeon inexistente)={[d for d, _ in skipped]}")

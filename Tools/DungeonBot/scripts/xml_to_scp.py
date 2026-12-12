"""Exporta os SCPs de dungeon do nosso ServerData para o formato .scp oficial (texto, tab, "[Seção]" + colunas,
coluna 0 = índice da linha, "<null>" para vazio), na mesma ordem de colunas do .scp oficial de referência.
Exporta os registros de ServerData. Os dados dos .enc do cliente ficam de fora.

Uso: python3 xml_to_scp.py <ServerData> <MissionDungeon.scp oficial (só para colunas)> <saida.scp>
"""
import sys
from server_data_scp import read_rows

ours_dir, reference_scp, out_path = sys.argv[1:]
SECTIONS = [
    ("MD", "quest_dungeon_list.scp", "dungeon"),
    ("PatternPart", "quest_dungeon_pattern_parts.scp", "pp"),
    ("MMap", "quest_dungeon_mobs.scp", "mob"),
    ("Trg2Evt", "quest_dungeon_trigger_to_event.scp", "trigger"),
    ("ActGroup", "quest_dungeon_act_group.scp", "act"),
    ("MissionMMAP", "quest_dungeon_mission_mobs.scp", "mob"),
    ("ClearCondition", "quest_dungeon_clear_condition.scp", "clear"),
    ("RandomSpawn", "quest_dungeon_random_spawn.scp", "spawn"),
    ("StartKill", "quest_dungeon_start_kill.scp", "start"),
]

columns = {}
with open(reference_scp, encoding="latin-1") as handle:
    for raw in handle:
        if raw.startswith("["):
            fields = raw.rstrip("\r\n").split("\t")
            columns.setdefault(fields[0].strip("[]").strip(), [c.strip() for c in fields[1:] if c.strip()])

with open(out_path, "w", encoding="latin-1", errors="replace", newline="\r\n") as out:
    for section, file_name, tag in SECTIONS:
        try:
            rows = read_rows(f"{ours_dir}/{file_name}", tag)
        except FileNotFoundError:
            continue
        if not rows:
            continue
        cols = columns.get(section) or [k for k in rows[0] if k != "order"]
        out.write("[" + section + "]\t" + "\t".join(cols) + "\n")
        for index, row in enumerate(rows):
            values = [row.get(c, "") or "<null>" for c in cols]
            out.write(f"{index}\t" + "\t".join(values) + "\n")
        out.write("\n")
        print(f"{section}: {len(rows)} linhas")

"""Importa o roteiro de uma dungeon do EP36 (mobs MMap, triggers Trg2Evt, ações ActGroup, gates MissionMMAP)
para os SCPs do ServerData, só quando a dungeon ainda não tem registros no arquivo.
A pattern part precisa ser a mesma nos dois lados (PPLink do EP36 = pp_id do nosso). Valores copiados como
estão ("<null>" vira vazio); a coluna Enemies (só EP36) fica de fora. Espécie inexistente no EP42 é
descartada pelo próprio carregador (log "Dungeon spawn skipped"). Backup antes de escrever.

Uso: python3 import_ep36_dungeon.py <Data oficial> <ServerData> <backup dir> <dungeon> [<dungeon>...]
"""
import os
import shutil
import sys
from server_data_scp import read_archive, write_archive

official_dir, ours_dir, backup_dir = sys.argv[1:4]
dungeons = sys.argv[4:]
SCPS = [os.path.join(official_dir, n) for n in ("MissionDungeon.scp", "MissionDungeon2.scp")]
TARGETS = {
    "MMap": ("quest_dungeon_mobs.scp", "mob", "PPIdx"),
    "Trg2Evt": ("quest_dungeon_trigger_to_event.scp", "trigger", "QDungeonIdx"),
    "ActGroup": ("quest_dungeon_act_group.scp", "act", "QDungeonIdx"),
    "MissionMMAP": ("quest_dungeon_mission_mobs.scp", "mob", "QDungeonIdx"),
}
SKIP_COLUMNS = {"Enemies", "order"}


def section_rows(name):
    rows = []
    for path in SCPS:
        columns, inside = None, False
        with open(path, encoding="latin-1") as handle:
            for raw in handle:
                fields = raw.rstrip("\r\n").split("\t")
                if fields[0].startswith("["):
                    inside = fields[0].strip() == f"[{name}]"
                    columns = [c.strip() for c in fields[1:]]
                    continue
                if inside and len(fields) > 1 and fields[0].strip().isdigit():
                    rows.append([(c, v.strip()) for c, v in zip(columns, fields[1:]) if c and c not in SKIP_COLUMNS])
    return rows


os.makedirs(backup_dir, exist_ok=True)
for section, (file_name, tag, key) in TARGETS.items():
    path = os.path.join(ours_dir, file_name)
    rows = read_archive(path)
    backup = os.path.join(backup_dir, file_name)
    if not os.path.exists(backup):
        shutil.copy2(path, backup)
    order = sum(name == tag for name, _, _ in rows)
    present = {attrs.get(key) for name, _, attrs in rows if name == tag}
    official_rows = section_rows(section)
    added = []
    for dungeon in dungeons:
        if dungeon in present:
            print(f"{file_name}: {dungeon} já tem linhas no nosso, mantido")
            continue
        count = 0
        for row in official_rows:
            values = dict(row)
            if values.get(key) != dungeon:
                continue
            attrs = {c: "" if v == "<null>" else v for c, v in row}
            added.append((tag, 0, {"order": order, **attrs}))
            order += 1
            count += 1
        print(f"{file_name}: {dungeon} +{count}")
        if count:
            present.add(dungeon)
    if added:
        write_archive(path, rows + added)

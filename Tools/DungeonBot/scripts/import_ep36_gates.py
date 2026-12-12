"""Adota os mission gates ([MissionMMAP]) do EP36 nas dungeons que o servidor carrega com gates=0.

Validação por gate (dungeon D, MMapidx m): o nosso mob m existe nas pattern parts de D (pp_id do cont*.enc
decifrado + quest_dungeon_mobs.scp) e tem a mesma espécie do mob m do EP36. Só gates válidos entram.
Faz backup do SCP antes. Saída: quest_dungeon_mission_mobs.scp atualizado e relatório CSV.

Uso: python3 import_ep36_gates.py <Data oficial> <ServerData> <eventos.jsonl> <dir cont xml> <backup dir> <relatorio.csv>
"""
import csv
import glob
import json
import os
import re
import shutil
import sys
from server_data_scp import read_archive, read_rows, write_archive

official_dir, ours_dir, events_path, cont_dir, backup_dir, report_path = sys.argv[1:]
ATTR = re.compile(r'(\w+)="([^"]*)"')


def scp_section(paths, name):
    rows = []
    for path in paths:
        columns, inside = None, False
        with open(path, encoding="latin-1") as handle:
            for raw in handle:
                fields = raw.rstrip("\r\n").split("\t")
                if fields[0].startswith("["):
                    inside = fields[0].strip() == f"[{name}]"
                    columns = [c.strip() for c in fields[1:]]
                    continue
                if inside and len(fields) > 1 and fields[0].strip().isdigit():
                    rows.append({k: v.strip() for k, v in zip(columns, fields[1:])})
    return rows


scps = [os.path.join(official_dir, n) for n in ("MissionDungeon.scp", "MissionDungeon2.scp")]
official_pplink = {r["QDungeonIdx"]: [p for p in r["PPLink"].split(",") if p.strip()] for r in scp_section(scps, "MD")}
official_species = {}
for row in scp_section(scps, "MMap"):
    official_species[(row["PPIdx"], row["MobIdx"])] = row["SpeciesIdx"]
official_gates = scp_section(scps, "MissionMMAP")

loaded = {}
with open(events_path, encoding="utf-8", errors="replace") as handle:
    for line in handle:
        if '"dungeon_summary"' in line:
            event = json.loads(line)
            loaded[str(event["dungeon"])] = event

our_pps = {}
for path in glob.glob(os.path.join(cont_dir, "cont*.xml")):
    with open(path, encoding="utf-8", errors="replace") as handle:
        for line in handle:
            if "<dungeon" in line and "pp_id=" in line:
                attrs = dict(ATTR.findall(line))
                our_pps[attrs["id"]] = [p for p in attrs["pp_id"].split(",") if p.strip()]
for attrs in read_rows(os.path.join(ours_dir, "quest_dungeon_list.scp"), "dungeon"):
    our_pps.setdefault(attrs["QDungeonIdx"], [p for p in attrs.get("PPLink", "").split(",") if p.strip()])

our_species = {}
for attrs in read_rows(os.path.join(ours_dir, "quest_dungeon_mobs.scp"), "mob"):
    our_species[(attrs["PPIdx"], attrs["MobIdx"])] = attrs["SpeciesIdx"]


def species_in(pps, table, mob):
    return {table[(pp, mob)] for pp in pps if (pp, mob) in table}


accepted, report = [], []
for gate in official_gates:
    dungeon, mob = gate["QDungeonIdx"].strip(), gate["MMapidx"].strip()
    if dungeon not in loaded:
        continue
    if loaded[dungeon]["gates"] > 0:
        continue
    ours = species_in(our_pps.get(dungeon, []), our_species, mob)
    theirs = species_in(official_pplink.get(dungeon, []), official_species, mob)
    if not ours:
        verdict = "rejeitado_mob_inexistente_no_nosso"
    elif theirs and not (ours & theirs):
        verdict = f"rejeitado_especie_diferente(nosso={sorted(ours)} oficial={sorted(theirs)})"
    else:
        verdict = "adotado"
        accepted.append((dungeon, mob, gate["Cells"].strip().rstrip(",")))
    report.append((dungeon, mob, verdict))

os.makedirs(backup_dir, exist_ok=True)
if accepted:
    target = os.path.join(ours_dir, "quest_dungeon_mission_mobs.scp")
    rows = read_archive(target)
    backup = os.path.join(backup_dir, "quest_dungeon_mission_mobs.scp")
    if not os.path.exists(backup):
        shutil.copy2(target, backup)
    order = sum(name == "mob" for name, _, _ in rows)
    for index, (dungeon, mob, cells) in enumerate(accepted, start=order):
        rows.append(("mob", 0, {"order": index, "QDungeonIdx": dungeon, "MMapidx": mob, "Cells": cells}))
    write_archive(target, rows)

with open(report_path, "w", newline="", encoding="utf-8") as handle:
    writer = csv.writer(handle)
    writer.writerow(["dungeon", "mmapidx", "resultado"])
    writer.writerows(report)
counts = {}
for _, _, verdict in report:
    key = verdict.split("(")[0]
    counts[key] = counts.get(key, 0) + 1
print(counts, "dungeons:", len({d for d, _, _ in accepted}))

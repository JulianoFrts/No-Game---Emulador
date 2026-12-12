"""Comparação completa EP36 oficial (CabalOVA, .scp em texto) x nosso ServerData (EP42).

Compara linha a linha, por dungeon: mobs (MMap), triggers (Trg2Evt), ações (ActGroup), mission
gates (MissionMMAP), objetivos de pattern part, ClearCondition e stats de mob (Mobs.scp x mob.scp).
Classifica cada diferença pela regra do usuário: vale o NOSSO (EP42); só se ADOTA do EP36 o que
falta no nosso, em dungeon que existe no nosso servidor, com espécie existente no EP42.
Somente leitura; escreve CSVs + resumo.md em <saida>.

Uso:
  python3 compare_ep36.py <Data oficial> <ServerData nosso> <dungeon_catalog.csv> <baseline_summary.csv|-> <saida> <eventos.jsonl>

O eventos.jsonl (gravado no startup do world) traz o dungeon_summary do que o servidor CARREGOU, inclusive
o que vem dos .enc; linha que falta no SCP mas cuja contagem no servidor é > 0 vira "nosso_no_enc".
"""
import collections
import csv
import json
import os
import sys
from server_data_scp import read_rows

official_dir, ours_dir, catalog_path, baseline_path, out_dir, events_path = sys.argv[1:]
loaded = {}
with open(events_path, encoding="utf-8", errors="replace") as handle:
    for line in handle:
        if '"dungeon_summary"' in line:
            event = json.loads(line)
            loaded[str(event["dungeon"])] = event
os.makedirs(out_dir, exist_ok=True)
EMPTY = {"", "<null>", "_", ","}


def norm(value):
    value = (value or "").strip()
    return "" if value in EMPTY else value


def read_scp(path):
    sections = collections.defaultdict(list)
    current, columns = None, []
    with open(path, encoding="latin-1") as handle:
        for raw in handle:
            fields = [f.strip() for f in raw.rstrip("\r\n").split("\t")]
            if not fields or not fields[0] or fields[0].startswith("@"):
                continue
            if fields[0].startswith("["):
                current = fields[0].strip("[]").strip().lower()
                columns = [c.strip() for c in fields[1:]]
                continue
            if current:
                row = {col: norm(val) for col, val in zip(columns, fields[1:])}
                row["_row"] = fields[0]
                sections[current].append(row)
    return sections


def read_server_rows(path, tag):
    return [{key: norm(value) for key, value in row.items()} for row in read_rows(path, tag)]


def objective(value):
    """'esp:atual:nec,esp:nec' -> 'esp:nec,...' (formato legado e novo viram o mesmo)."""
    out = []
    for group in norm(value).split(","):
        parts = [p for p in group.split(":") if p != ""]
        if len(parts) >= 3:
            out.append(f"{int(parts[0])}:{int(parts[-1])}")
        elif len(parts) == 2:
            out.append(f"{int(parts[0])}:{int(parts[1])}")
        elif len(parts) == 1:
            out.append(f"{int(parts[0])}:1")
    return ",".join(sorted(out))


def cells(value):
    return ",".join(sorted(set(c for c in norm(value).split(",") if c)))


official = collections.defaultdict(list)
for name in ("MissionDungeon.scp", "MissionDungeon2.scp"):
    for section, rows in read_scp(os.path.join(official_dir, name)).items():
        official[section].extend(rows)

ours = {
    "md": read_server_rows(os.path.join(ours_dir, "quest_dungeon_list.scp"), "dungeon"),
    "mmap": read_server_rows(os.path.join(ours_dir, "quest_dungeon_mobs.scp"), "mob"),
    "trg2evt": read_server_rows(os.path.join(ours_dir, "quest_dungeon_trigger_to_event.scp"), "trigger"),
    "actgroup": read_server_rows(os.path.join(ours_dir, "quest_dungeon_act_group.scp"), "act"),
    "missionmmap": read_server_rows(os.path.join(ours_dir, "quest_dungeon_mission_mobs.scp"), "mob"),
    "patternpart": read_server_rows(os.path.join(ours_dir, "quest_dungeon_pattern_parts.scp"), "pp"),
}
our_species = {r.get("order") for r in read_server_rows(os.path.join(ours_dir, "mob.scp"), "mob")}

catalog = {}
with open(catalog_path, encoding="utf-8") as handle:
    for row in csv.DictReader(handle):
        catalog[row["id"]] = row
baseline = {}
if baseline_path != "-" and os.path.exists(baseline_path):
    with open(baseline_path, encoding="utf-8") as handle:
        for row in csv.DictReader(handle):
            baseline[row["dungeon"]] = row["resultado"]

pplink = {}
for row in official["md"]:
    pplink[row.get("QDungeonIdx")] = [p for p in row.get("PPLink", "").split(",") if p]
pp_owner = {pp: d for d, pps in pplink.items() for pp in pps}


LIST_FIELDS = {"Cells", "LiveStateMMapIdx", "DeadStateMMapIdx", "EvtMobs"}


def value(row, field):
    raw = row.get(field, "")
    return cells(raw) if field in LIST_FIELDS else raw


def index(rows, key_fields, fields, owner=None):
    """Agrupa por chave (sem a coluna Order, que o formato EP42 não tem); valor = linhas ordenadas."""
    result = {}
    for row in rows:
        key = tuple(row.get(f, "") for f in key_fields)
        dungeon = owner(row) if owner else row.get("QDungeonIdx", "")
        entry = result.setdefault(key, (dungeon, []))
        entry[1].append(tuple(value(row, f) for f in fields))
    return {k: (d, sorted(v)) for k, (d, v) in result.items()}


SPECS = {
    "mobs": (("PPIdx", "MobIdx"), ("SpeciesIdx", "PosX", "PosY", "Width", "Height", "SpawnDefault",
             "MissionGate", "TrgIdxSpawn", "TrgIdxKill", "EvtMobs"), lambda r: pp_owner.get(r.get("PPIdx"), "")),
    "triggers": (("QDungeonIdx", "TrgIdx"), ("TrgType", "LiveStateMMapIdx", "DeadStateMMapIdx",
                 "TrgNpcIdx", "EvtActGroupIdx"), None),
    "actions": (("QDungeonIdx", "EvtActGroupIdx"), ("TgtMMapIdx", "TgtAction", "EvtDelay"), None),
    "gates": (("QDungeonIdx", "MMapidx"), ("Cells",), None),
}
SOURCES = {"mobs": "mmap", "triggers": "trg2evt", "actions": "actgroup", "gates": "missionmmap"}


def classify(kind, dungeon, off_row, our_row):
    if dungeon not in catalog:
        return "exclusivo_EP36_dungeon_inexistente"
    if our_row is None:
        if loaded.get(dungeon, {}).get(kind, 0) > 0:
            return "nosso_no_enc"
        species = off_row[0][0] if kind == "mobs" else ""
        if species and species not in our_species:
            return "manter_nosso_especie_inexistente_EP42"
        return "adotar"
    if off_row is None:
        return "manter_nosso_exclusivo_EP42"
    return "revisar_dungeon_reprovada" if baseline.get(dungeon) in ("travou", "sem_resposta") else "manter_nosso"


totals = collections.Counter()
per_dungeon = collections.defaultdict(collections.Counter)
for kind, (key_fields, fields, owner) in SPECS.items():
    off = index(official[SOURCES[kind]], key_fields, fields, owner)
    our = index(ours[SOURCES[kind]], key_fields, fields, owner)
    with open(os.path.join(out_dir, f"{kind}_diff.csv"), "w", newline="", encoding="utf-8") as handle:
        writer = csv.writer(handle)
        writer.writerow(["dungeon", "nome", "chave", "campo", "nosso", "oficial", "classe"])
        for key in sorted(set(off) | set(our)):
            off_dungeon, off_row = off.get(key, (None, None))
            our_dungeon, our_row = our.get(key, (None, None))
            dungeon = off_dungeon or our_dungeon or ""
            if off_row and our_row:
                if off_row == our_row:
                    continue
                label = classify(kind, dungeon, off_row, our_row)
                fmt = lambda rows: " | ".join(";".join(r) for r in rows)
                writer.writerow([dungeon, catalog.get(dungeon, {}).get("nome", ""), "/".join(key),
                                 "+".join(fields), fmt(our_row)[:160], fmt(off_row)[:160], label])
            else:
                label = classify(kind, dungeon, off_row, our_row)
                writer.writerow([dungeon, catalog.get(dungeon, {}).get("nome", ""), "/".join(key),
                                 "(linha inteira)", "-" if our_row is None else "existe", "-" if off_row is None else "existe", label])
            totals[(kind, label)] += 1
            per_dungeon[dungeon][f"{kind}:{label}"] += 1

# Objetivos de pattern part (normalizados) e ClearCondition.
off_pp = {r.get("PPIdx"): (objective(r.get("MissionMobs")), norm(r.get("MissionNPC")) or "0") for r in official["patternpart"]}
our_pp = {r.get("PPIdx"): (objective(r.get("MissionMobs")), norm(r.get("MissionNPC")) or "0") for r in ours["patternpart"]}
with open(os.path.join(out_dir, "objetivos_diff.csv"), "w", newline="", encoding="utf-8") as handle:
    writer = csv.writer(handle)
    writer.writerow(["dungeon", "nome", "pp", "nosso", "oficial", "classe"])
    for pp in sorted(set(off_pp) & set(our_pp), key=lambda v: int(v)):
        if off_pp[pp] != our_pp[pp]:
            dungeon = pp_owner.get(pp, "")
            writer.writerow([dungeon, catalog.get(dungeon, {}).get("nome", ""), pp, our_pp[pp], off_pp[pp], "manter_nosso"])
            totals[("objetivos", "manter_nosso")] += 1
clear = collections.defaultdict(list)
for row in official["clearcondition"]:
    clear[row.get("QDungeonIdx")].append(row.get("MobIdx") or row.get("MMapidx") or "")
with open(os.path.join(out_dir, "clear_condition.csv"), "w", newline="", encoding="utf-8") as handle:
    writer = csv.writer(handle)
    writer.writerow(["dungeon", "nome", "mobs_que_precisam_morrer", "existe_no_nosso", "bot_baseline"])
    for dungeon in sorted(clear, key=lambda v: int(v)):
        writer.writerow([dungeon, catalog.get(dungeon, {}).get("nome", ""), ",".join(clear[dungeon]),
                         "sim" if dungeon in catalog else "nao", baseline.get(dungeon, "")])
        totals[("clear_condition", "adotar" if dungeon in catalog else "exclusivo_EP36")] += 1

# Stats de mob compartilhados.
mob_fields = ("LEV", "EXP", "HP", "Defense", "Boss")
off_mobs = {r["_row"]: r for r in read_scp(os.path.join(official_dir, "Mobs.scp")).get("mobs", [])}
our_mobs = {r.get("order"): r for r in read_server_rows(os.path.join(ours_dir, "mob.scp"), "mob")}
with open(os.path.join(out_dir, "mob_stats_diff.csv"), "w", newline="", encoding="utf-8") as handle:
    writer = csv.writer(handle)
    writer.writerow(["especie", "campo", "nosso", "oficial"])
    for species in sorted(set(off_mobs) & set(our_mobs), key=lambda v: int(v)):
        for field in mob_fields:
            a, b = our_mobs[species].get(field, ""), off_mobs[species].get(field, "")
            if a and b and a != b:
                writer.writerow([species, field, a, b])
                totals[("mob_stats", field)] += 1

with open(os.path.join(out_dir, "resumo.md"), "w", encoding="utf-8") as handle:
    handle.write("# EP36 oficial x nosso ServerData (EP42) — comparação por conteúdo\n\n")
    handle.write("Regra: vale o nosso; `adotar` = falta no nosso, dungeon existe no nosso servidor, espécie existe no EP42.\n\n")
    handle.write("| categoria | classe | linhas |\n|---|---|---|\n")
    for (kind, label), count in sorted(totals.items()):
        handle.write(f"| {kind} | {label} | {count} |\n")
    handle.write("\n## Dungeons com mais linhas a adotar\n\n")
    ranked = sorted(per_dungeon.items(), key=lambda kv: -sum(v for k, v in kv[1].items() if k.endswith(":adotar")))
    for dungeon, counter in ranked[:30]:
        adopt = {k: v for k, v in counter.items() if k.endswith(":adotar")}
        if adopt:
            handle.write(f"- {dungeon} {catalog.get(dungeon, {}).get('nome', '')} (bot: {baseline.get(dungeon, '-')}): {adopt}\n")
print("\n".join(f"{k[0]:16} {k[1]:40} {v}" for k, v in sorted(totals.items())))

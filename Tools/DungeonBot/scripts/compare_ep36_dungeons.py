"""Compara, dungeon por dungeon, os dados oficiais (.scp em texto do servidor EP36 extraído do
CabalOVA) com os nossos SCPs de ServerData: mobs por pattern part, triggers (Trg2Evt), ações
(ActGroup), mission gates (MissionMMAP), objetivos (PatternPart.MissionMobs/MissionNPC),
condições de fim (ClearCondition) e StartKill. Só leitura; gera CSV + resumo markdown.

Uso:
    python3 compare_ep36_dungeons.py <pasta Data oficial> <pasta ServerData nossa> <catalogo.csv> <saida_dir>
"""
import collections
import csv
import os
import sys
from server_data_scp import read_rows

official_dir, ours_dir, catalog_path, out_dir = sys.argv[1:]
os.makedirs(out_dir, exist_ok=True)


def read_scp(path):
    """{secao: [ {coluna: valor} ]} — linha de cabeçalho começa com [Secao], dados seguem."""
    sections = collections.defaultdict(list)
    current, columns = None, []
    with open(path, encoding="latin-1") as handle:
        for raw in handle:
            fields = ["" if f.strip() == "<null>" else f.strip() for f in raw.rstrip("\r\n").split("\t")]
            if not fields or not fields[0]:
                continue
            if fields[0].startswith("["):
                current = fields[0].strip("[]").strip()
                columns = fields[1:]
                continue
            if current is None:
                continue
            sections[current].append(dict(zip(columns, fields[1:])))
    return sections


official = collections.defaultdict(list)
for name in ("MissionDungeon.scp", "MissionDungeon2.scp"):
    path = os.path.join(official_dir, name)
    if os.path.exists(path):
        for section, rows in read_scp(path).items():
            official[section.lower()].extend(rows)

ours = {
    "md": read_rows(os.path.join(ours_dir, "quest_dungeon_list.scp"), "dungeon"),
    "mmap": read_rows(os.path.join(ours_dir, "quest_dungeon_mobs.scp"), "mob"),
    "trg2evt": read_rows(os.path.join(ours_dir, "quest_dungeon_trigger_to_event.scp"), "trigger"),
    "actgroup": read_rows(os.path.join(ours_dir, "quest_dungeon_act_group.scp"), "act"),
    "missionmmap": read_rows(os.path.join(ours_dir, "quest_dungeon_mission_mobs.scp"), "mob"),
    "patternpart": read_rows(os.path.join(ours_dir, "quest_dungeon_pattern_parts.scp"), "pp"),
}


def key(row, *names):
    for name in names:
        for candidate in (name, name.strip()):
            if candidate in row and row[candidate] != "":
                return row[candidate].strip()
    return None


def count_by(rows, *names):
    counter = collections.Counter()
    for row in rows:
        value = key(row, *names)
        if value is not None:
            counter[value] += 1
    return counter


def pplinks(md_rows):
    links = {}
    for row in md_rows:
        dungeon = key(row, "QDungeonIdx")
        if dungeon:
            links[dungeon] = [p for p in (key(row, "PPLink") or "").split(",") if p.strip()]
    return links


off_links, our_links = pplinks(official["md"]), pplinks(ours["md"])
off_mobs, our_mobs = count_by(official["mmap"], "PPIdx"), count_by(ours["mmap"], "PPIdx")
off_trg, our_trg = count_by(official["trg2evt"], "QDungeonIdx"), count_by(ours["trg2evt"], "QDungeonIdx")
off_act, our_act = count_by(official["actgroup"], "QDungeonIdx"), count_by(ours["actgroup"], "QDungeonIdx")
off_gate, our_gate = count_by(official["missionmmap"], "QDungeonIdx"), count_by(ours["missionmmap"], "QDungeonIdx")
off_clear = collections.defaultdict(list)
for row in official["clearcondition"]:
    off_clear[key(row, "QDungeonIdx")].append(key(row, "MobIdx", "MMapidx"))
off_start = count_by(official["startkill"], "QDungeonIdx")
off_pp = {key(r, "PPIdx"): (key(r, "MissionMobs") or "", key(r, "MissionNPC") or "") for r in official["patternpart"]}
our_pp = {key(r, "PPIdx"): (key(r, "MissionMobs") or "", key(r, "MissionNPC") or "") for r in ours["patternpart"]}

names = {}
with open(catalog_path, encoding="utf-8") as handle:
    for row in csv.DictReader(handle):
        names[row["id"]] = row["nome"]

all_ids = sorted(set(off_links) | set(our_links), key=lambda v: int(v))
rows = []
for dungeon in all_ids:
    links_off = off_links.get(dungeon, [])
    links_our = our_links.get(dungeon) or links_off  # PPIdx são os mesmos ids; lista nossa pode faltar (cont3)
    mobs_off = sum(off_mobs[p] for p in links_off)
    mobs_our = sum(our_mobs[p] for p in links_our)
    pp_diff = [p for p in set(links_off) | set(links_our) if off_pp.get(p) != our_pp.get(p)]
    problems = []
    if dungeon not in our_links and dungeon not in names:
        problems.append("dungeon_ausente_no_nosso")  # nem no XML nem no catálogo do servidor vivo
    if dungeon not in off_links:
        problems.append("dungeon_extra_no_nosso")
    if mobs_off != mobs_our:
        problems.append(f"mobs {mobs_our}/{mobs_off}")
    if off_trg[dungeon] != our_trg[dungeon]:
        problems.append(f"triggers {our_trg[dungeon]}/{off_trg[dungeon]}")
    if off_act[dungeon] != our_act[dungeon]:
        problems.append(f"acoes {our_act[dungeon]}/{off_act[dungeon]}")
    if off_gate[dungeon] != our_gate[dungeon]:
        problems.append(f"gates {our_gate[dungeon]}/{off_gate[dungeon]}")
    if pp_diff:
        problems.append(f"objetivos_diferentes pp={','.join(sorted(pp_diff))}")
    if off_clear.get(dungeon):
        problems.append(f"clear_condition_nao_carregada mob={','.join(off_clear[dungeon])}")
    rows.append({
        "id": dungeon, "nome": names.get(dungeon, ""),
        "mobs_nosso": mobs_our, "mobs_oficial": mobs_off,
        "triggers_nosso": our_trg[dungeon], "triggers_oficial": off_trg[dungeon],
        "acoes_nosso": our_act[dungeon], "acoes_oficial": off_act[dungeon],
        "gates_nosso": our_gate[dungeon], "gates_oficial": off_gate[dungeon],
        "clear_condition_oficial": ",".join(x for x in off_clear.get(dungeon, []) if x),
        "startkill_oficial": off_start[dungeon],
        "status": "IGUAL" if not problems else "DIFERENTE",
        "diferencas": "; ".join(problems),
    })

with open(os.path.join(out_dir, "comparacao_dungeons.csv"), "w", newline="", encoding="utf-8") as handle:
    writer = csv.DictWriter(handle, fieldnames=list(rows[0].keys()))
    writer.writeheader()
    writer.writerows(rows)

status = collections.Counter(r["status"] for r in rows)
kinds = collections.Counter()
for r in rows:
    for part in r["diferencas"].split("; "):
        if part:
            kinds[part.split(" ")[0]] += 1
with open(os.path.join(out_dir, "comparacao_resumo.md"), "w", encoding="utf-8") as handle:
    handle.write(f"# Comparação EP36 oficial x nosso ServerData\n\n")
    handle.write(f"- Dungeons comparadas: {len(rows)}\n")
    for k, v in status.items():
        handle.write(f"- {k}: {v}\n")
    handle.write("\n## Tipos de diferença\n\n")
    for k, v in kinds.most_common():
        handle.write(f"- {k}: {v} dungeons\n")
print(f"{len(rows)} dungeons | {dict(status)} | {dict(kinds.most_common())}")

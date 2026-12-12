"""Quests: Quest.scp oficial (EP36) x quest_summary do servidor vivo (EP42). Somente leitura.

Classes: igual / manter_nosso (os dois têm, valores diferentes) / candidato_adotar (nosso vazio, oficial tem
objetivo) / exclusivo_EP36 (quest não existe no EP42; o cliente EP42 não a conhece) / exclusivo_EP42.

Uso: python3 compare_ep36_quests.py <Quest.scp> <eventos.jsonl> <saida>
"""
import collections
import csv
import json
import os
import sys

scp_path, events_path, out_dir = sys.argv[1:]
os.makedirs(out_dir, exist_ok=True)
NULL = {"", "<null>", "-1"}


def objectives(value):
    value = (value or "").strip()
    if value in NULL:
        return ""
    return ",".join(sorted(p for p in value.split(",") if p))


official = {}
with open(scp_path, encoding="latin-1") as handle:
    columns = None
    for raw in handle:
        fields = raw.rstrip("\r\n").split("\t")
        if fields[0].startswith("["):
            if columns is not None:
                break
            columns = fields[1:]
            continue
        if columns is None:
            continue
        row = dict(zip(columns, fields[1:]))
        if row.get("QuestIdx", "<null>") in NULL:
            continue
        official[row["QuestIdx"]] = {
            "level": row.get("Level", ""), "qtype": row.get("QuestType", ""), "party": row.get("PartyQuest", ""),
            "mobs": objectives(row.get("MissionMob")), "items": objectives(row.get("MissionItem")),
            "dungeons": objectives(row.get("MissionDungeon")),
        }

ours = {}
with open(events_path, encoding="utf-8", errors="replace") as handle:
    for line in handle:
        if '"quest_summary"' in line:
            event = json.loads(line)
            ours[str(event["quest"])] = {
                "level": str(event["level"]), "qtype": str(event["qtype"]), "party": str(event["party"]),
                "mobs": objectives(event["mobs"]), "items": objectives(event["items"]),
                "dungeons": objectives(event["dungeons"]),
            }

FIELDS = ("level", "qtype", "party", "mobs", "items", "dungeons")
totals = collections.Counter()
with open(os.path.join(out_dir, "quests_diff.csv"), "w", newline="", encoding="utf-8") as handle:
    writer = csv.writer(handle)
    writer.writerow(["quest", "campo", "nosso", "oficial", "classe"])
    for quest in sorted(set(official) | set(ours), key=int):
        a, b = ours.get(quest), official.get(quest)
        if a is None or b is None:
            label = "exclusivo_EP36" if a is None else "exclusivo_EP42"
            writer.writerow([quest, "(quest inteira)", "-" if a is None else "existe", "-" if b is None else "existe", label])
            totals[label] += 1
            continue
        changed = [(f, a[f], b[f]) for f in FIELDS if a[f] != b[f]]
        if not changed:
            totals["igual"] += 1
            continue
        for field, mine, theirs in changed:
            label = "candidato_adotar" if field in ("mobs", "items", "dungeons") and not mine and theirs else "manter_nosso"
            writer.writerow([quest, field, mine, theirs, label])
            totals[f"{label}:{field}"] += 1

with open(os.path.join(out_dir, "quests_resumo.md"), "w", encoding="utf-8") as handle:
    handle.write("# Quests: Quest.scp (EP36) x servidor (EP42)\n\n| classe | quantidade |\n|---|---|\n")
    for label, count in sorted(totals.items()):
        handle.write(f"| {label} | {count} |\n")
print("\n".join(f"{k:32} {v}" for k, v in sorted(totals.items())))

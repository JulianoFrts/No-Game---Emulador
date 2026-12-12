"""Junta os eventos "dungeon_entry" (gravados pelo próprio WorldSvr) com os nomes oficiais em
cont_msg.xml/cont2_msg.xml (<msg id="<ID_DA_DUNGEON>" name="..."/> — a chave É o ID da dungeon,
confirmado batendo 245="Estação Ruína", 4104/4118="Locomotiva Louca"/"(Premium)") e gera um
catálogo único: id, nome, mapa, nível, item de entrada, mundo/npc/ordem do portal. Não inclui a
aba do cliente (Tudo/Missão/DX/Arena do Caos/Mítico/etc) — essa categorização não existe nos
dados do servidor, só no cliente.

Uso:
    python3 build_dungeon_catalog.py <evento(s).jsonl ...> <cont_msg.xml> <cont2_msg.xml> <saida.csv>
"""
import csv
import json
import re
import sys

*event_paths, msg_path, msg2_path, dados_md_path, out_path = sys.argv[1:]

names = {}
msg_pattern = re.compile(r'<msg id="(\d+)"[^>]* name="([^"]*)"')
for path in (msg_path, msg2_path):
    with open(path, encoding="latin-1") as handle:
        for line in handle:
            match = msg_pattern.search(line)
            if match:
                names[int(match.group(1))] = match.group(2).replace("\x92", "'")

# Fallback (ids "cont3" sem cont3_msg.xml decifrado): tabela manual em docs/CABAL_DADOS.md,
# linhas "| <ID> | cont3 | <Nome> | ...".
dados_pattern = re.compile(r"^\|\s*(\d+)\s*\|\s*cont3\s*\|\s*([^|]+?)\s*\|")
with open(dados_md_path, encoding="utf-8") as handle:
    for line in handle:
        match = dados_pattern.match(line)
        if match:
            names.setdefault(int(match.group(1)), match.group(2))

entries = {}
for path in event_paths:
    with open(path, encoding="utf-8") as handle:
        for line in handle:
            if '"type":"dungeon_entry"' not in line:
                continue
            event = json.loads(line)
            entries[event["dungeon"]] = event  # a última leva vence (dados mais atuais)

rows = []
for dungeon_id, event in sorted(entries.items()):
    world = event.get("dungeon_world", -1)
    entry_item = event.get("entry_item", 0)
    rows.append({
        "id": dungeon_id,
        "nome": names.get(dungeon_id, "(sem nome em cont_msg/cont2_msg)"),
        "mapa": world,
        "nivel": event.get("level", -1),
        "item_entrada": "" if entry_item in (0, 4294967295) else entry_item,
        "mundo_entrada": event.get("entry_world"),
        "npc_portal": event.get("npc"),
        "ordem_warp": event.get("order"),
        "tipo_warp": event.get("warp_type"),
    })

with open(out_path, "w", newline="", encoding="utf-8") as handle:
    writer = csv.DictWriter(handle, fieldnames=list(rows[0].keys()) if rows else [])
    writer.writeheader()
    writer.writerows(rows)

print(f"{len(rows)} dungeons catalogadas -> {out_path}")

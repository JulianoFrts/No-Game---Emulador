"""Gera ServerData/dungeon_boost.scp: níveis e fórmula do DungeonBoost.scp oficial (EP36, só existe no
servidor) + limites por dungeon do EP42 (cont3.enc <dungeon_boost_limit>, já decifrado em XML).
Linhas Smob=1 (ataque especial), M_HPRechagR e M_PhyAttMin ficam de fora (sem atributo por mob; o ataque
usa M_PhyAttMax).

Uso: python3 make_dungeon_boost_xml.py <DungeonBoost.scp> <cont3.xml> <saida.scp>
"""
import re
import sys
from server_data_scp import write_archive

scp_path, cont3_path, out_path = sys.argv[1:]
PARAMS = {"M_LEV": "LEVEL", "M_HP": "HP", "M_AttacksR": "ATTACK_RATE", "M_DefenseR": "DEFENSE_RATE",
          "M_Defense": "DEFENSE", "M_PhyAttMax": "ATTACK", "M_EXP": "EXP", "M_Flee": "EVASION",
          "M_DmgDsc": "DAMAGE_REDUCTION", "M_Hit": "ACCURACY", "M_Penetration": "PENETRATION"}

levels, formulas, section = [], [], None
with open(scp_path, encoding="latin-1") as handle:
    for raw in handle:
        fields = raw.rstrip("\r\n").split("\t")
        if fields[0].startswith("["):
            section = fields[0].strip("[]")
            continue
        if len(fields) < 2 or not fields[0].isdigit():
            continue
        if section == "DungeonBoost_Level":
            levels.append((int(fields[0]), int(fields[1])))
        elif section == "DungeonBoost_Fomula" and fields[1] in PARAMS and fields[4] == "0":
            formulas.append((PARAMS[fields[1]], int(fields[2]), int(fields[3])))

limits = []
with open(cont3_path, encoding="utf-8", errors="replace") as handle:
    inside = False
    for line in handle:
        if "<dungeon_boost_limit" in line:
            inside = True
        elif "</dungeon_boost_limit" in line:
            break
        elif inside and "<md" in line:
            attrs = dict(re.findall(r'(\w+)="([^"]*)"', line))
            limits.append((int(attrs["index"]), int(attrs["limit"])))

archive = [
    ("dungeon_boost", -1, {}),
    ("imported_data", 0, {"source": "ep36-cabalova-dungeonboost+ep42-cont3-limit"}),
]
archive.extend(("level", 0, {"step": step, "level": level}) for step, level in levels)
archive.extend(("formula", 0, {"param": param, "value": value, "type": kind}) for param, value, kind in formulas)
archive.extend(("limit", 0, {"dungeon": dungeon, "limit": limit}) for dungeon, limit in limits)
write_archive(out_path, archive)
print(f"levels={len(levels)} formulas={len(formulas)} limits={len(limits)}")

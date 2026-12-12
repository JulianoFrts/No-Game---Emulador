"""Gera SQL para contas dungeonbot<FIRST_N>..<LAST_N> com account_id explícito (AUTH_ID_START..),
clonando o personagem de origem (padrão: Juliano id=1) diretamente. Hash igual a CoreLib/Util.c.
Senha só vai para o arquivo de anotações, nunca para a saída padrão."""
import hashlib, os, secrets, string, sys

first_n, last_n, auth_id_start = int(sys.argv[1]), int(sys.argv[2]), int(sys.argv[3])
auth_sql, master_sql, notes = sys.argv[4], sys.argv[5], sys.argv[6]
source_character = int(sys.argv[7]) if len(sys.argv) > 7 else 1
alphabet = string.ascii_letters + string.digits

auth_lines, master_lines = ["BEGIN;"], ["BEGIN;"]
note_lines = ["", f"# DungeonBot (13/11/2026) — contas {first_n}-{last_n} (auth id {auth_id_start}+), clones de character {source_character}"]
cols = ("character_data,equipment_data,inventory_data,skillslot_data,quickslot_data,quest_data,"
        "questflag_data,achievement_data,essence_data,blended_data,honormedal_data,overlord_data,"
        "transform_data,transcendence_data,mercenary_data,craft_data,temporary_inventory_data,"
        "nation,forcewing_data,myth_data")

for offset, n in enumerate(range(first_n, last_n + 1)):
    account_id = auth_id_start + offset
    user = f"dungeonbot{n}"
    password = "".join(secrets.choice(alphabet) for _ in range(12))
    salt = os.urandom(64)
    digest = hashlib.sha512(salt + password.encode() + b"\0").digest()
    auth_lines.append(
        f"INSERT INTO accounts (id, username, email, email_verified, salt, hash) VALUES "
        f"({account_id}, '{user}', '{user}@localhost.test', true, '\\x{salt.hex()}', '\\x{digest.hex()}');")
    master_lines.append(
        f"INSERT INTO accounts (account_id, achievement_data, warehouse_data, merit_data, collection_data) "
        f"SELECT {account_id}, achievement_data, warehouse_data, merit_data, collection_data "
        f"FROM accounts WHERE account_id = 2;")
    master_lines.append(
        f"INSERT INTO characters (account_id, name, index, {cols}) "
        f"SELECT {account_id}, 'DBot{n}', 0, {cols} FROM characters WHERE id = {source_character};")
    note_lines.append(f"username={user}")
    note_lines.append(f"password={password}")
    note_lines.append(f"account_id={account_id}")

auth_lines.append(f"SELECT pg_catalog.setval('accounts_id_seq', {auth_id_start + (last_n - first_n)}, true);")
auth_lines.append("COMMIT;")
master_lines.append("COMMIT;")
open(auth_sql, "w").write("\n".join(auth_lines) + "\n")
open(master_sql, "w").write("\n".join(master_lines) + "\n")
with open(notes, "a", newline="\n") as f:
    f.write("\n".join(note_lines) + "\n")
print(f"{last_n - first_n + 1} contas geradas ({first_n}..{last_n}, auth id {auth_id_start}..{auth_id_start + (last_n - first_n)})")

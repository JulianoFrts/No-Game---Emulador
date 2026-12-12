#!/usr/bin/env bash
# Faz somente login/logout headless; não entra em dungeon, não combate e não altera configuração do servidor.
# Uso: probe_account.sh <canal 4|5> [conta 1..50] [host]
set -euo pipefail

CHANNEL=${1:-}
ACCOUNT_INDEX=${2:-1}
HOST=${3:-${DUNGEONBOT_HOST:-}}
if [[ -z "$HOST" ]]; then echo "host não informado: passe como 3º argumento ou defina DUNGEONBOT_HOST" >&2; exit 2; fi
case "$CHANNEL" in 4|5) ;; *) echo "canal deve ser 4 ou 5" >&2; exit 2 ;; esac
case "$ACCOUNT_INDEX" in ''|*[!0-9]*) echo "índice de conta inválido" >&2; exit 2 ;; esac
if (( ACCOUNT_INDEX < 1 || ACCOUNT_INDEX > 50 )); then echo "índice de conta deve estar entre 1 e 50" >&2; exit 2; fi

ROOT=/mnt/c/REA-Workspace/projects/cabal-linux-port
BOT=${DUNGEONBOT_BIN:-"$ROOT/build-linux/bin/DungeonBot"}
ACCOUNTS="$ROOT/docker/test/test-account.txt"
USER="dungeonbot${ACCOUNT_INDEX}"
CHARACTER_ID=$((11 + ACCOUNT_INDEX))
WORLD_PORT=$((38120 + CHANNEL))
if [[ ! -x "$BOT" || ! -r "$ACCOUNTS" ]]; then echo "binário ou arquivo de credenciais de teste ausente" >&2; exit 3; fi

PASSWORD=$(awk -v wanted="username=$USER" '$0 == wanted { if (getline line > 0 && line ~ /^password=/) { sub(/^password=/, "", line); print line; exit } }' "$ACCOUNTS")
if [[ -z "$PASSWORD" ]]; then echo "credencial para $USER não encontrada" >&2; exit 3; fi
export DUNGEONBOT_PASSWORD=$PASSWORD
unset PASSWORD
set +e
timeout 45 "$BOT" --auth "$HOST:38101" --world "$HOST:$WORLD_PORT" \
    --user "$USER" --password-env DUNGEONBOT_PASSWORD --server 1 --channel "$CHANNEL" \
    --character-id "$CHARACTER_ID" --dungeon 0
RESULT=$?
set -e
unset DUNGEONBOT_PASSWORD
exit "$RESULT"

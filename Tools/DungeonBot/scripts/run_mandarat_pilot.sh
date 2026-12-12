#!/usr/bin/env bash
# Executa UMA dungeon de Mandarat por túnel SSH e encaminha somente telemetria filtrada pelo WorldSvr.
# Uso: run_mandarat_pilot.sh <ID 4378-4383> <canal 4|5> <ssh-key WSL> [conta 1..50] [host]
set -euo pipefail

DUNGEON_ID=${1:-}
CHANNEL=${2:-}
SSH_KEY=${3:-}
ACCOUNT_INDEX=${4:-1}
HOST=${5:-${DUNGEONBOT_HOST:-}}
if [[ -z "$HOST" ]]; then echo "host não informado: passe como 5º argumento ou defina DUNGEONBOT_HOST" >&2; exit 2; fi

case "$DUNGEON_ID" in 4378|4379|4380|4381|4382|4383) ;; *) echo "ID fora do piloto Mandarat (4378-4383)" >&2; exit 2 ;; esac
case "$CHANNEL" in 4|5) ;; *) echo "canal deve ser 4 ou 5" >&2; exit 2 ;; esac
case "$ACCOUNT_INDEX" in ''|*[!0-9]*) echo "índice de conta inválido" >&2; exit 2 ;; esac
if (( ACCOUNT_INDEX < 1 || ACCOUNT_INDEX > 50 )); then echo "índice de conta deve estar entre 1 e 50" >&2; exit 2; fi
if [[ ! -r "$SSH_KEY" ]]; then echo "chave SSH não encontrada ou sem leitura" >&2; exit 2; fi

ROOT=/mnt/c/REA-Workspace/projects/cabal-linux-port
BOT=${DUNGEONBOT_BIN:-"$ROOT/build-linux/bin/DungeonBot"}
ACCOUNTS="$ROOT/docker/test/test-account.txt"
OUT=${DUNGEONBOT_OUT:-"$ROOT/reports/dungeon-bot/mandarat-pilot-$(date +%Y%m%d-%H%M%S)"}
TEMP_ROOT=${DUNGEONBOT_TEMP_DIR:-"${TMPDIR:-/tmp}"}
USER="dungeonbot${ACCOUNT_INDEX}"
CHARACTER_ID=$((11 + ACCOUNT_INDEX))
WORLD_PORT=$((38120 + CHANNEL))
REMOTE="ubuntu@$HOST"
REMOTE_DIR=/home/ubuntu/oracle-deploy
REMOTE_LOG="/tmp/cabal/events/world${CHANNEL}.jsonl"
LOCAL_EVENTS=$(mktemp "$TEMP_ROOT/mandarat-events-${CHANNEL}-XXXXXX.jsonl")
LOCAL_LOG="$OUT/dungeon-${DUNGEON_ID}-channel-${CHANNEL}.log"
TILE_SYNC_LOG="$OUT/tile-sync.log"
STREAM_READY_FILE="$LOCAL_EVENTS.ready"
STREAM_SCRIPT="$ROOT/Tools/DungeonBot/scripts/stream_dungeon_events.sh"
SSH_KEY_COPY="/dev/shm/dungeonbot-oracle-ssh-$$"
KNOWN_HOSTS_SOURCE=${DUNGEONBOT_SSH_KNOWN_HOSTS:-"$HOME/.ssh/known_hosts"}
KNOWN_HOSTS_COPY="/dev/shm/dungeonbot-known-hosts-$$"
STREAM_PID=
TUNNEL_PID=

cleanup() {
    if [[ -n "${STREAM_PID:-}" ]]; then
        kill "$STREAM_PID" 2>/dev/null || true
        wait "$STREAM_PID" 2>/dev/null || true
    fi
    if [[ -n "${TUNNEL_PID:-}" ]]; then
        kill "$TUNNEL_PID" 2>/dev/null || true
        wait "$TUNNEL_PID" 2>/dev/null || true
    fi
    rm -f "$LOCAL_EVENTS" "$STREAM_READY_FILE" "$SSH_KEY_COPY" "$KNOWN_HOSTS_COPY"
}
trap cleanup EXIT INT TERM
umask 077
cp "$SSH_KEY" "$SSH_KEY_COPY"
chmod 600 "$SSH_KEY_COPY"
cp "$KNOWN_HOSTS_SOURCE" "$KNOWN_HOSTS_COPY"
chmod 600 "$KNOWN_HOSTS_COPY"
mkdir -p "$OUT"

if [[ ! -x "$BOT" ]]; then echo "DungeonBot compilado não encontrado: $BOT" >&2; exit 3; fi
if [[ ! -r "$ACCOUNTS" ]]; then echo "arquivo de contas de teste não encontrado" >&2; exit 3; fi

PASSWORD=$(awk -v wanted="username=$USER" '
    $0 == wanted { if (getline line > 0 && line ~ /^password=/) { sub(/^password=/, "", line); print line; exit } }
' "$ACCOUNTS")
if [[ -z "$PASSWORD" ]]; then echo "credencial da conta $USER não encontrada no arquivo de teste" >&2; exit 3; fi
export DUNGEONBOT_PASSWORD=$PASSWORD
unset PASSWORD

SSH_OPTS=(-i "$SSH_KEY_COPY" -o BatchMode=yes -o StrictHostKeyChecking=yes -o UserKnownHostsFile="$KNOWN_HOSTS_COPY" -o ConnectTimeout=15)
ssh "${SSH_OPTS[@]}" -N -o ExitOnForwardFailure=yes \
    -L "38101:127.0.0.1:38101" -L "38124:127.0.0.1:38124" -L "38125:127.0.0.1:38125" \
    "$REMOTE" > "$OUT/ssh-tunnel.log" 2>&1 &
TUNNEL_PID=$!
sleep 0.5
kill -0 "$TUNNEL_PID" 2>/dev/null || { echo "túnel SSH não iniciou" >&2; exit 4; }
REMOTE_WORLD="world${CHANNEL}"
REMOTE_COMMAND="cd '$REMOTE_DIR' && docker compose exec -T '$REMOTE_WORLD' cat '$REMOTE_LOG'"
if ! ssh "${SSH_OPTS[@]}" "$REMOTE" "$REMOTE_COMMAND" > "$LOCAL_EVENTS"; then
    echo "não foi possível ler a telemetria inicial via SSH; verifique o deploy e o log do canal" >&2
    exit 4
fi
if ! grep -Fq "\"type\":\"dungeon_entry\",\"dungeon\":$DUNGEON_ID" "$LOCAL_EVENTS"; then
    echo "o log remoto não contém dungeon_entry para $DUNGEON_ID" >&2
    exit 4
fi

# O fluxo encaminha cada linha JSONL e baixa o tile do plano antes de expor dungeon_plan ao bot.
if [[ ! -f "$STREAM_SCRIPT" ]]; then echo "sincronizador de eventos/tiles ausente: $STREAM_SCRIPT" >&2; exit 3; fi
bash "$STREAM_SCRIPT" "$SSH_KEY_COPY" "$KNOWN_HOSTS_COPY" "$REMOTE" "$REMOTE_DIR" \
    "$REMOTE_WORLD" "$REMOTE_LOG" "$LOCAL_EVENTS" "$STREAM_READY_FILE" "$TILE_SYNC_LOG" "$DUNGEON_ID" &
STREAM_PID=$!
for _ in $(seq 1 600); do
    [[ -f "$STREAM_READY_FILE" ]] && break
    kill -0 "$STREAM_PID" 2>/dev/null || { echo "fluxo SSH de eventos encerrou antes do piloto" >&2; exit 4; }
    sleep 0.1
done
if [[ ! -f "$STREAM_READY_FILE" ]]; then
    echo "timeout ao iniciar fluxo SSH de eventos" >&2
    exit 4
fi

AUTH_PORT=38101
BOT_HOST=127.0.0.1
set +e
timeout 1800 stdbuf -oL -eL "$BOT" \
    --auth "$BOT_HOST:$AUTH_PORT" --world "$BOT_HOST:$WORLD_PORT" \
    --user "$USER" --password-env DUNGEONBOT_PASSWORD \
    --server 1 --channel "$CHANNEL" --character-id "$CHARACTER_ID" \
    --dungeon "$DUNGEON_ID" --events "$LOCAL_EVENTS" --out "$OUT" --stall-sec 90 \
    > "$LOCAL_LOG" 2>&1
RESULT=$?
set -e
unset DUNGEONBOT_PASSWORD

printf 'resultado=%d dungeon=%s canal=%s conta=%s\n' "$RESULT" "$DUNGEON_ID" "$CHANNEL" "$USER"
printf 'log=%s\nrelatorio=%s/%s.json\n' "$LOCAL_LOG" "$OUT" "$DUNGEON_ID"
exit "$RESULT"

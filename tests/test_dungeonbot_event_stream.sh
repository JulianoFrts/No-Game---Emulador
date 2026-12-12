#!/usr/bin/env bash
set -euo pipefail

ROOT=$(cd "$(dirname "$0")/.." && pwd)
TEMP=$(mktemp -d)
trap 'rm -rf "$TEMP"' EXIT
mkdir -p "$TEMP/bin"

cat > "$TEMP/bin/ssh" <<'FAKE_SSH'
#!/usr/bin/env bash
set -euo pipefail
COMMAND=${!#}
if [[ "$COMMAND" == *"tail -n 0 -F"* ]]; then
    printf '__DUNGEONBOT_STREAM_READY__\n'
    if [[ "${FAKE_SSH_MODE:-live}" == live ]]; then
        printf '{"type":"dungeon_plan","dungeon":4378,"inst":0,"tiles":"tiles/4378-0.bin"}\n'
    fi
    sleep 0.2
    exit 0
fi
if [[ "$COMMAND" == *"/tmp/cabal/events/tiles/4378-0.bin"* ]]; then
    head -c 65544 /dev/zero
    exit 0
fi
exit 2
FAKE_SSH
chmod +x "$TEMP/bin/ssh"
: > "$TEMP/known_hosts"
: > "$TEMP/key"

start_stream() {
    local Mode=$1 EventsPath=$2 Ready=$3 SyncLog=$4
    PATH="$TEMP/bin:$PATH" FAKE_SSH_MODE="$Mode" bash "$ROOT/Tools/DungeonBot/scripts/stream_dungeon_events.sh" \
        "$TEMP/key" "$TEMP/known_hosts" ubuntu@test "$TEMP/oracle-deploy" world4 \
        /tmp/cabal/events/world4.jsonl "$EventsPath" "$Ready" "$SyncLog" 4378 &
    local PID=$!
    for _ in $(seq 1 100); do
        [[ -f "$Ready" ]] && break
        kill -0 "$PID" 2>/dev/null || break
        sleep 0.01
    done
    [[ -f "$Ready" ]]
    wait "$PID"
    [[ -f "$TEMP/tiles/4378-0.bin" ]]
    [[ $(wc -c < "$TEMP/tiles/4378-0.bin") -eq 65544 ]]
}

# Plano emitido ao vivo: baixa o sidecar antes de gravar a linha para o consumidor.
: > "$TEMP/events-live.jsonl"
start_stream live "$TEMP/events-live.jsonl" "$TEMP/ready-live" "$TEMP/live-sync.log"
grep -Fq '"type":"dungeon_plan"' "$TEMP/events-live.jsonl"
grep -Fq 'tile_sync=ok path=tiles/4378-0.bin bytes=65544' "$TEMP/live-sync.log"

# Plano de uma instancia retida: o tile historico fica pronto antes do marcador de stream.
rm -f "$TEMP/tiles/4378-0.bin"
printf '{"type":"dungeon_plan","dungeon":4378,"inst":0,"owner":111,"tiles":"tiles/4378-0.bin"}\n{"type":"dungeon_start","dungeon":4378,"inst":0,"owner":111}\n' > "$TEMP/events-held.jsonl"
start_stream held "$TEMP/events-held.jsonl" "$TEMP/ready-held" "$TEMP/held-sync.log"
grep -Fq 'tile_sync=ok path=tiles/4378-0.bin bytes=65544' "$TEMP/held-sync.log"

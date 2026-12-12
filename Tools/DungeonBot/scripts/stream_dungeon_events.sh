#!/usr/bin/env bash
# Encaminha eventos JSONL do WorldSvr e sincroniza o tile antes de expor dungeon_plan ao bot.
set -euo pipefail

SSH_KEY=$1
KNOWN_HOSTS=$2
REMOTE=$3
REMOTE_DIR=$4
REMOTE_WORLD=$5
REMOTE_LOG=$6
LOCAL_EVENTS=$7
READY_FILE=$8
SYNC_LOG=$9
DUNGEON_ID=${10}

SSH_OPTS=(-i "$SSH_KEY" -o BatchMode=yes -o StrictHostKeyChecking=yes \
    -o UserKnownHostsFile="$KNOWN_HOSTS" -o ConnectTimeout=15)
WORK_DIR=$(mktemp -d /dev/shm/dungeonbot-events-XXXXXX)
FIFO="$WORK_DIR/events.fifo"
SSH_PID=

cleanup() {
    if [[ -n "${SSH_PID:-}" ]]; then
        kill "$SSH_PID" 2>/dev/null || true
        wait "$SSH_PID" 2>/dev/null || true
    fi
    rm -rf "$WORK_DIR"
    rm -f "$READY_FILE"
}
trap cleanup EXIT INT TERM

sync_plan_tile() {
    local line=$1 relative target directory temporary remote_command size line_dungeon
    line_dungeon=$(printf '%s\n' "$line" | sed -n 's/.*"dungeon":\([0-9][0-9]*\).*/\1/p')
    [[ "$line_dungeon" == "$DUNGEON_ID" ]] || return 0
    relative=$(printf '%s\n' "$line" | sed -n 's/.*"tiles":"\([^"]*\)".*/\1/p')
    if [[ ! "$relative" =~ ^tiles/[0-9]+-[0-9]+\.bin$ ]]; then
        printf 'tile_sync=invalid_path dungeon=%s\n' "$DUNGEON_ID" >> "$SYNC_LOG"
        return 0
    fi

    target="$(dirname "$LOCAL_EVENTS")/$relative"
    directory=$(dirname "$target")
    mkdir -p "$directory"
    if [[ -s "$target" ]]; then return 0; fi

    temporary="$target.tmp.$$"
    remote_command="cd '$REMOTE_DIR' && docker compose exec -T '$REMOTE_WORLD' cat '/tmp/cabal/events/$relative'"
    if ssh "${SSH_OPTS[@]}" "$REMOTE" "$remote_command" > "$temporary"; then
        size=$(wc -c < "$temporary")
        if [[ "$size" -eq 65544 ]]; then
            mv -f "$temporary" "$target"
            printf 'tile_sync=ok path=%s bytes=%s\n' "$relative" "$size" >> "$SYNC_LOG"
        else
            printf 'tile_sync=invalid_size path=%s bytes=%s\n' "$relative" "$size" >> "$SYNC_LOG"
            rm -f "$temporary"
        fi
    else
        printf 'tile_sync=failed path=%s\n' "$relative" >> "$SYNC_LOG"
        rm -f "$temporary"
    fi
}

# If the character has an unclosed, previously held instance, stage its plan tile before
# the client opens BotEvents at EOF. The C client seeds only that latest unclosed plan.
CANDIDATE_PLAN=
CANDIDATE_INSTANCE=-1
CANDIDATE_OWNER=0
CANDIDATE_STARTED=0
CANDIDATE_ENDED=0
while IFS= read -r LINE; do
    [[ "$LINE" == *"\"dungeon\":$DUNGEON_ID,"* ]] || continue
    [[ "$LINE" =~ \"type\":\"([^\"]+)\" ]] || continue
    EVENT_TYPE=${BASH_REMATCH[1]}
    [[ "$LINE" =~ \"inst\":(-?[0-9]+) ]] || continue
    EVENT_INSTANCE=${BASH_REMATCH[1]}
    case "$EVENT_TYPE" in
        dungeon_plan)
            [[ "$LINE" =~ \"owner\":([0-9]+) ]] || continue
            CANDIDATE_PLAN=$LINE
            CANDIDATE_INSTANCE=$EVENT_INSTANCE
            CANDIDATE_OWNER=${BASH_REMATCH[1]}
            CANDIDATE_STARTED=0
            CANDIDATE_ENDED=0
            ;;
        dungeon_start)
            [[ "$LINE" =~ \"owner\":([0-9]+) ]] || continue
            EVENT_OWNER=${BASH_REMATCH[1]}
            if [[ -n "$CANDIDATE_PLAN" && "$EVENT_INSTANCE" == "$CANDIDATE_INSTANCE" && "$EVENT_OWNER" == "$CANDIDATE_OWNER" ]]; then
                CANDIDATE_STARTED=1
            fi
            ;;
        dungeon_end)
            if [[ -n "$CANDIDATE_PLAN" && "$EVENT_INSTANCE" == "$CANDIDATE_INSTANCE" ]]; then
                CANDIDATE_ENDED=1
            fi
            ;;
    esac
done < <(grep -F "\"dungeon\":$DUNGEON_ID," "$LOCAL_EVENTS")
if [[ -n "$CANDIDATE_PLAN" && "$CANDIDATE_STARTED" -eq 1 && "$CANDIDATE_ENDED" -eq 0 ]]; then
    sync_plan_tile "$CANDIDATE_PLAN"
fi

mkfifo "$FIFO"
TAIL_COMMAND="cd '$REMOTE_DIR' && docker compose exec -T '$REMOTE_WORLD' sh -c 'echo __DUNGEONBOT_STREAM_READY__; exec tail -n 0 -F $REMOTE_LOG'"
ssh "${SSH_OPTS[@]}" "$REMOTE" "$TAIL_COMMAND" > "$FIFO" 2>> "$SYNC_LOG" &
SSH_PID=$!

while IFS= read -r LINE; do
    if [[ "$LINE" == '__DUNGEONBOT_STREAM_READY__' ]]; then
        : > "$READY_FILE"
        continue
    fi

    if [[ "$LINE" == *'"type":"dungeon_plan"'* ]]; then
        sync_plan_tile "$LINE"
    fi
    printf '%s\n' "$LINE" >> "$LOCAL_EVENTS"
done < "$FIFO"

#!/bin/bash
# uso: run_multi.sh <arquivo com "ID_DUNGEON BOTS_POR_DUNGEON" por linha> <OUT> <canais separados por espaço>
# Distribui os bots de cada dungeon pelos canais em rodízio; cada bot é uma conta/instância própria.
set -u
SPEC=$1
OUT=$2
shift 2
CHANNELS=("$@")
ROOT=/mnt/c/REA-Workspace/projects/cabal-linux-port
NOTES=$ROOT/docker/test/test-account.txt
mkdir -p "$OUT"
rm -f "$OUT/_rc.txt"

botn=0
ch_i=0
launch() {
  local did=$1 botn=$2 ch=$3
  local pass char
  pass=$(grep -A1 "^username=dungeonbot$botn\$" "$NOTES" | grep '^password=' | head -1 | cut -d= -f2 | tr -d '\r')
  char=$((11 + botn))
  local events=$ROOT/reports/dungeon-bot/events/world$ch.jsonl
  (
    export DUNGEONBOT_PASSWORD="$pass"
    timeout 1800 stdbuf -oL -eL "$ROOT/build-linux/bin/DungeonBot" --auth 127.0.0.1:38101 --world 127.0.0.1:$((38120 + ch)) \
      --user "dungeonbot$botn" --password-env DUNGEONBOT_PASSWORD --server 1 --channel "$ch" \
      --character-id "$char" --dungeon "$did" --events "$events" --stall-sec 90 \
      > "$OUT/bot${botn}_d${did}_ch${ch}.log" 2>&1
    echo "$botn $did $ch $?" >> "$OUT/_rc.txt"
  ) &
}

while read -r DID COUNT; do
  [ -z "${DID:-}" ] && continue
  for _ in $(seq 1 "$COUNT"); do
    botn=$((botn + 1))
    ch=${CHANNELS[$((ch_i % ${#CHANNELS[@]}))]}
    ch_i=$((ch_i + 1))
    launch "$DID" "$botn" "$ch"
    sleep 0.3
  done
done < "$SPEC"

echo "lançados: $botn bots em ${#CHANNELS[@]} canal(is): ${CHANNELS[*]}"
wait
echo "todos terminaram"

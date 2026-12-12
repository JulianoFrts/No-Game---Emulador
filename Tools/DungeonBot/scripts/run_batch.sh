#!/bin/bash
# uso: run_batch.sh <arquivo-com-ids-de-dungeon, um por linha> <canal> <pasta-de-saida>
set -u
IDS_FILE=$1
CH=$2
OUT=$3
ROOT=/mnt/c/REA-Workspace/projects/cabal-linux-port
NOTES=$ROOT/docker/test/test-account.txt
EVENTS=$ROOT/reports/dungeon-bot/events/world$CH.jsonl
mkdir -p "$OUT"

n=0
pids=()
while IFS= read -r DID; do
  n=$((n + 1))
  BOTN=$n
  PASS=$(grep -A1 "^username=dungeonbot$BOTN\$" "$NOTES" | grep '^password=' | head -1 | cut -d= -f2 | tr -d '\r')
  CHAR=$((11 + BOTN))
  (
    export DUNGEONBOT_PASSWORD="$PASS"
    timeout 240 "$ROOT/build-linux/bin/DungeonBot" --auth 127.0.0.1:38101 --world 127.0.0.1:$((38120 + CH)) \
      --user "dungeonbot$BOTN" --password-env DUNGEONBOT_PASSWORD --server 1 --channel "$CH" \
      --character-id "$CHAR" --dungeon "$DID" --events "$EVENTS" --stall-sec 60 \
      > "$OUT/bot${BOTN}_d${DID}.log" 2>&1
    echo "$BOTN $DID $?" >> "$OUT/_rc.txt"
  ) &
  pids+=($!)
  sleep 0.3
done < "$IDS_FILE"

echo "lançados: $n bots"
wait
echo "todos terminaram"

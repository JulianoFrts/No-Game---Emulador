# uso: run_bot.sh <n do bot> <canal> [args extras...]
N=$1; CH=$2; shift 2
ROOT=/mnt/c/REA-Workspace/projects/cabal-linux-port
NOTES=$ROOT/docker/test/test-account.txt
export DUNGEONBOT_PASSWORD=$(grep -A1 "^username=dungeonbot$N\r\?$" "$NOTES" | grep '^password=' | head -1 | cut -d= -f2 | tr -d '\r')
[ -z "$DUNGEONBOT_PASSWORD" ] && { echo "senha nao encontrada"; exit 2; }
CHAR=$((11 + N))
timeout 900 $ROOT/build-linux/bin/DungeonBot --auth 127.0.0.1:38101 --world 127.0.0.1:$((38120 + CH)) \
  --user dungeonbot$N --password-env DUNGEONBOT_PASSWORD --server 1 --channel $CH --character-id $CHAR "$@"
echo "rc=$?"

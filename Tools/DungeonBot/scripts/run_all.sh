#!/bin/bash
# Roda TODAS as dungeons do catálogo com os 50 bots, em ondas de até 50 (uma dungeon por bot,
# cada bot numa instância própria), espalhadas pelos canais informados. Ao final, junta todos os
# resultados num único CSV.
#
# uso: run_all.sh <dungeon_catalog.csv> <pasta_saida> <canais...>
set -u
CATALOG=$1
OUT=$2
shift 2
CHANNELS=("$@")
ROOT=/mnt/c/REA-Workspace/projects/cabal-linux-port
SCRIPTS=$ROOT/Tools/DungeonBot/scripts
WAVE_SIZE=50
mkdir -p "$OUT"

tail -n +2 "$CATALOG" | cut -d, -f1 > "$OUT/_ids.txt"
TOTAL=$(wc -l < "$OUT/_ids.txt")
echo "total de dungeons: $TOTAL | tamanho da onda: $WAVE_SIZE | canais: ${CHANNELS[*]}"

: > "$OUT/summary.csv"
echo "dungeon,resultado,detalhe,ataques,mortes,tempo_s,onda" >> "$OUT/summary.csv"

WAVE=0
split -l "$WAVE_SIZE" "$OUT/_ids.txt" "$OUT/_wave_"
for WAVE_FILE in "$OUT"/_wave_*; do
    WAVE=$((WAVE + 1))
    WAVE_DIR="$OUT/wave_$WAVE"
    echo "=== onda $WAVE: $(wc -l < "$WAVE_FILE") dungeons ==="
    awk '{print $1, 1}' "$WAVE_FILE" > "$WAVE_FILE.spec"
    bash "$SCRIPTS/run_multi.sh" "$WAVE_FILE.spec" "$WAVE_DIR" "${CHANNELS[@]}"

    for LOG in "$WAVE_DIR"/bot*.log; do
        [ -f "$LOG" ] || continue
        DID=$(echo "$LOG" | grep -oE '_d[0-9]+_' | tr -d '_d')
        LINE=$(grep -m1 '^dungeon=' "$LOG" || true)
        if [ -z "$LINE" ]; then
            echo "$DID,sem_resposta,log_vazio_ou_falha_de_login,0,0,0,$WAVE" >> "$OUT/summary.csv"
            continue
        fi
        RES=$(echo "$LINE" | grep -oE 'resultado=[a-z_]+' | cut -d= -f2)
        DET=$(echo "$LINE" | grep -oE 'detalhe="[^"]*"' | cut -d'"' -f2 | tr ',' ';')
        ATK=$(echo "$LINE" | grep -oE 'ataques=[0-9]+' | cut -d= -f2)
        KIL=$(echo "$LINE" | grep -oE 'mortes=[0-9]+' | cut -d= -f2)
        TIME=$(echo "$LINE" | grep -oE 'tempo=[0-9]+s' | tr -d 's' | cut -d= -f2)
        echo "$DID,$RES,\"$DET\",$ATK,$KIL,$TIME,$WAVE" >> "$OUT/summary.csv"
    done
    echo "=== onda $WAVE concluída ($(date '+%H:%M:%S')) ==="
done

echo "TUDO TERMINADO: $TOTAL dungeons em $WAVE ondas. Resumo: $OUT/summary.csv"
awk -F, 'NR>1{c[$2]++} END{for(k in c) print k": "c[k]}' "$OUT/summary.csv"

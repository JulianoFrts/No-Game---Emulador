#!/usr/bin/env bash
# Gera os .ini a partir de Config/ (templates) e sobe os servidores na ordem:
# MasterSvr -> AuthSvr -> ChatSvr/AuctionSvr -> WorldSvr (um processo por canal)
set -euo pipefail
shopt -s extglob   # usado em log_sink para tirar as cores ANSI

RUN_DIR=/opt/cabal/run
BIN_DIR=/opt/cabal/bin
TEMPLATES=/opt/cabal/config-templates
LOG_DIR=$RUN_DIR/logs      # no compose e uma pasta do host (../logs), entao os arquivos sobrevivem a recriar o container
: "${CABAL_LOG_KEEP:=20}"  # quantos servers-*.log manter (os mais recentes)

: "${CABAL_DB_HOST:=postgres}"
: "${CABAL_DB_PORT:=5432}"
: "${CABAL_DB_USER:=cabal}"
: "${CABAL_PUBLIC_HOST:=127.0.0.1}"
: "${CABAL_START_WORLD:=auto}"      # auto | 1 | 0
: "${CABAL_PORT_WAIT_SECONDS:=60}"
# Canais: o canal N usa WorldID N e a porta 38120+N. Tipos (bits lidos pelo cliente): 0x0400 Troca, 0x0000,
# 0x0001 Normal (nome branco), 0x0004 Premium, 0x80010 Chefes Governantes (FieldBossRaid),
# 0x0010 Missao de Guerra (canais 6..11, um por faixa de nivel; so aparecem na lista no horario da guerra, ver [NationWar]).
: "${CABAL_WORLD_COUNT:=11}"
: "${CABAL_WORLD_TYPES:=0x0400 0x0000 0x0001 0x0004 0x80010 0x0010 0x0010 0x0010 0x0010 0x0010 0x0010}"

if ! [[ "$CABAL_WORLD_COUNT" =~ ^([1-9]|1[01])$ ]]; then
    echo "[entrypoint] ERRO: CABAL_WORLD_COUNT precisa ser de 1 a 11 (MaxWorldCount do MasterSvr)." >&2
    exit 1
fi
read -r -a WORLD_TYPES <<<"$CABAL_WORLD_TYPES"

if [[ -z "${CABAL_DB_PASSWORD:-}" ]]; then
    echo "[entrypoint] ERRO: defina CABAL_DB_PASSWORD (docker/.env)." >&2
    exit 1
fi
if [[ "$CABAL_DB_PASSWORD" == *'"'* ]]; then
    echo "[entrypoint] ERRO: CABAL_DB_PASSWORD nao pode conter aspas duplas." >&2
    exit 1
fi

# set_ini <arquivo> <secao> <chave> <valor>: troca o valor da chave dentro da secao
# (adiciona a chave no fim da secao se ela nao existir).
set_ini() {
    local file=$1
    INI_SECTION=$2 INI_KEY=$3 INI_VALUE=$4 awk '
        function flush() { if (insec && !done) { print ENVIRON["INI_KEY"] " = " ENVIRON["INI_VALUE"]; done = 1 } }
        BEGIN { sec = "[" ENVIRON["INI_SECTION"] "]"; key = ENVIRON["INI_KEY"] }
        /^[ \t]*\[/ {
            flush()
            line = $0; gsub(/^[ \t]+|[ \t\r]+$/, "", line)
            insec = (line == sec)
            print; next
        }
        insec && !done {
            split($0, kv, "=")
            k = kv[1]; gsub(/^[ \t]+|[ \t]+$/, "", k)
            if (k == key) { print key " = " ENVIRON["INI_VALUE"]; done = 1; next }
        }
        { print }
        END { flush() }
    ' "$file" > "$file.tmp" && mv "$file.tmp" "$file"
}

render_configs() {
    local f q_host q_user q_pass
    for f in "$TEMPLATES"/*.ini; do
        sed 's/\r$//' "$f" > "$RUN_DIR/$(basename "$f")"
    done
    q_host="\"$CABAL_DB_HOST\""; q_user="\"$CABAL_DB_USER\""; q_pass="\"$CABAL_DB_PASSWORD\""

    set_ini "$RUN_DIR/AuthSvr.ini" AuthDB Host "$q_host"
    set_ini "$RUN_DIR/AuthSvr.ini" AuthDB Port "$CABAL_DB_PORT"
    set_ini "$RUN_DIR/AuthSvr.ini" AuthDB Username "$q_user"
    set_ini "$RUN_DIR/AuthSvr.ini" AuthDB Password "$q_pass"
    set_ini "$RUN_DIR/AuthSvr.ini" AuthDB Database '"auth"'

    set_ini "$RUN_DIR/MasterSvr.ini" MasterDB Host "$q_host"
    set_ini "$RUN_DIR/MasterSvr.ini" MasterDB Port "$CABAL_DB_PORT"
    set_ini "$RUN_DIR/MasterSvr.ini" MasterDB Username "$q_user"
    set_ini "$RUN_DIR/MasterSvr.ini" MasterDB Password "$q_pass"
    set_ini "$RUN_DIR/MasterSvr.ini" MasterDB Database '"master"'

    for f in WorldSvr ChatSvr AuctionSvr; do
        set_ini "$RUN_DIR/$f.ini" Database Host "$q_host"
        set_ini "$RUN_DIR/$f.ini" Database Port "$CABAL_DB_PORT"
        set_ini "$RUN_DIR/$f.ini" Database User "$q_user"
        set_ini "$RUN_DIR/$f.ini" Database Password "$q_pass"
    done

    # Enderecos anunciados ao cliente: WorldSvr, Messenger (ChatSvr) e Leilao.
    set_ini "$RUN_DIR/WorldSvr.ini" WorldSvr Host "$CABAL_PUBLIC_HOST"
    set_ini "$RUN_DIR/WorldSvr.ini" ChatSvr Host "$CABAL_PUBLIC_HOST"
    set_ini "$RUN_DIR/WorldSvr.ini" Services AuctionHost "\"$CABAL_PUBLIC_HOST\""

    # Uma pasta por canal, cada uma com o proprio WorldSvr.ini (o servidor le o .ini da pasta atual).
    local n dir type
    for ((n = 1; n <= CABAL_WORLD_COUNT; n++)); do
        dir="$RUN_DIR/world$n"
        type=${WORLD_TYPES[$((n - 1))]:-0x0000}
        mkdir -p "$dir"
        ln -sfn "$RUN_DIR/ServerData" "$dir/ServerData"
        ln -sfn "$RUN_DIR/Data" "$dir/Data"
        cp "$RUN_DIR/WorldSvr.ini" "$dir/WorldSvr.ini"
        set_ini "$dir/WorldSvr.ini" WorldSvr WorldID "$n"
        set_ini "$dir/WorldSvr.ini" WorldSvr Port "$((38120 + n))"
        set_ini "$dir/WorldSvr.ini" WorldSvr WorldType "$type"
    done
    rm -f "$RUN_DIR/WorldSvr.ini"
}

wait_db() {
    local i
    for ((i = 0; i < 60; i++)); do
        if pg_isready -q -h "$CABAL_DB_HOST" -p "$CABAL_DB_PORT" -U "$CABAL_DB_USER"; then return 0; fi
        sleep 1
    done
    echo "[entrypoint] ERRO: PostgreSQL nao respondeu em $CABAL_DB_HOST:$CABAL_DB_PORT." >&2
    return 1
}

wait_port() {
    local port=$1 name=$2 i
    for ((i = 0; i < CABAL_PORT_WAIT_SECONDS; i++)); do
        if (exec 3<>"/dev/tcp/127.0.0.1/$port") 2>/dev/null; then return 0; fi
        sleep 1
    done
    echo "[entrypoint] ERRO: $name nao abriu a porta $port em ${CABAL_PORT_WAIT_SECONDS}s." >&2
    return 1
}

# Ralo de log: repassa cada linha ao Docker (docker compose logs) e a grava em arquivo com data/hora e sem as cores ANSI.
# So ele escreve no arquivo, entao as linhas dos varios servidores nao se misturam no meio.
log_sink() {
    local file=$1 line esc=$'\033'
    exec 9>>"$file"
    while IFS= read -r line || [[ -n "$line" ]]; do
        printf '%s\n' "$line"
        printf '%(%F %T)T %s\n' -1 "${line//$esc\[*([0-9;])m/}" >&9
    done
}

# Cria servers-<data-hora>.log em LOG_DIR, apaga os mais antigos e passa a mandar toda a saida (do entrypoint e dos servidores)
# pelo ralo. Se a pasta nao for gravavel os servidores sobem do mesmo jeito e os logs ficam so no Docker.
setup_logging() {
    local file="$LOG_DIR/servers-$(date +%Y%m%d-%H%M%S).log"
    if ! { mkdir -p "$LOG_DIR" && : >>"$file"; } 2>/dev/null; then
        echo "[entrypoint] AVISO: $LOG_DIR nao e gravavel; os logs ficam so no Docker." >&2
        return 0
    fi
    { ls -1t "$LOG_DIR"/servers-*.log 2>/dev/null | tail -n +"$((CABAL_LOG_KEEP + 1))" | xargs -r rm -f --; } || true
    printf '# servidores iniciados em %s (hora do container)\n' "$(date '+%F %T %Z')" >>"$file"
    exec > >(log_sink "$file") 2>&1
    echo "[entrypoint] gravando logs em $file (mantem os $CABAL_LOG_KEEP mais recentes)"
}

PIDS=()
# start_server <binario> [rotulo] [pasta]
start_server() {
    local name=$1 label=${2:-$1} dir=${3:-$RUN_DIR}
    echo "[entrypoint] iniciando $label"
    # stdbuf: sem ele o printf fica em buffer (saida e um pipe) e o log so aparece em blocos.
    (cd "$dir" && exec stdbuf -oL -eL "$BIN_DIR/$name") > >(sed -u "s/^/[$label] /") 2>&1 &
    PIDS+=("$!")
}

shutdown() {
    echo "[entrypoint] encerrando servidores..."
    local i
    # Ordem inversa da subida.
    for ((i = ${#PIDS[@]} - 1; i >= 0; i--)); do
        kill -TERM "${PIDS[$i]}" 2>/dev/null || true
    done
    # Espera so os servidores (nao o ralo de log, que so termina quando o entrypoint sai) e deixa o ralo gravar o final.
    if ((${#PIDS[@]})); then wait "${PIDS[@]}" 2>/dev/null || true; fi
    sleep 0.5
    exit 0
}
trap shutdown TERM INT

setup_logging
cd "$RUN_DIR"
render_configs
wait_db

# 38181: Master escuta os WorldSvr. 38180: AuthSvr escuta o Master (o Master conecta nele).
start_server MasterSvr; wait_port 38181 MasterSvr
start_server AuthSvr;   wait_port 38101 AuthSvr; wait_port 38180 AuthSvr
start_server ChatSvr;   wait_port 38170 ChatSvr
start_server AuctionSvr; wait_port 38141 AuctionSvr

start_world=$CABAL_START_WORLD
if [[ "$start_world" == auto ]]; then
    if [[ -n "$(ls -A "$RUN_DIR/Data" 2>/dev/null)" ]]; then start_world=1; else start_world=0; fi
fi
if [[ "$start_world" == 1 ]]; then
    for ((n = 1; n <= CABAL_WORLD_COUNT; n++)); do
        start_server WorldSvr "WorldSvr$n" "$RUN_DIR/world$n"
        wait_port "$((38120 + n))" "WorldSvr$n"
    done
else
    echo "[entrypoint] AVISO: pasta Data do cliente vazia/ausente; WorldSvr NAO foi iniciado." >&2
    echo "[entrypoint]        Defina CABAL_CLIENT_DATA_DIR no docker/.env e recrie o container." >&2
fi

echo "[entrypoint] servidores no ar."
# Se qualquer servidor cair, derruba o container (o compose reinicia).
set +e
wait -n "${PIDS[@]}"
status=$?
echo "[entrypoint] um servidor terminou (status $status); encerrando o container." >&2
shutdown

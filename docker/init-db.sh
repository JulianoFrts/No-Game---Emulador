#!/usr/bin/env bash
# Cria o papel "cabal", os bancos auth/master e aplica as migracoes de SQL/PostgreSQL em ordem.
# Idempotente: cada arquivo aplicado fica registrado em public.schema_migrations e nao roda de novo.
set -euo pipefail

: "${PGHOST:=postgres}"
: "${PGPORT:=5432}"
: "${POSTGRES_USER:=postgres}"
: "${CABAL_DB_USER:=cabal}"
: "${CABAL_DB_SEED:=0}"
SQL_DIR=/sql/PostgreSQL

export PGHOST PGPORT

if [[ "$CABAL_DB_USER" != cabal ]]; then
    echo "[db-init] ERRO: as migracoes fazem GRANT ... TO cabal; CABAL_DB_USER precisa ser 'cabal'." >&2
    exit 1
fi

until pg_isready -q -U "$POSTGRES_USER"; do sleep 1; done

su_psql() { PGPASSWORD="$POSTGRES_PASSWORD" psql -v ON_ERROR_STOP=1 -X -q -U "$POSTGRES_USER" "$@"; }
app_psql() { PGPASSWORD="$CABAL_DB_PASSWORD" psql -v ON_ERROR_STOP=1 -X -q -U "$CABAL_DB_USER" "$@"; }

echo "[db-init] papel e bancos"
su_psql -d postgres -v role="$CABAL_DB_USER" -v pass="$CABAL_DB_PASSWORD" <<'SQL'
SELECT format('CREATE ROLE %I LOGIN PASSWORD %L', :'role', :'pass')
 WHERE NOT EXISTS (SELECT 1 FROM pg_roles WHERE rolname = :'role') \gexec
SELECT format('ALTER ROLE %I LOGIN PASSWORD %L', :'role', :'pass') \gexec
SELECT format('CREATE DATABASE %I OWNER %I ENCODING %L TEMPLATE template0', d, :'role', 'UTF8')
  FROM unnest(ARRAY['auth', 'master']) AS d
 WHERE NOT EXISTS (SELECT 1 FROM pg_database WHERE datname = d) \gexec
SQL

# apply <banco> <arquivo...>
apply() {
    local db=$1; shift
    app_psql -d "$db" -c "CREATE TABLE IF NOT EXISTS public.schema_migrations (
        name text PRIMARY KEY, applied_at timestamptz NOT NULL DEFAULT now())"
    local f name done_already
    for f in "$@"; do
        name=$(basename "$(dirname "$f")")/$(basename "$f")
        done_already=$(app_psql -d "$db" -tA -c "SELECT 1 FROM public.schema_migrations WHERE name = '$name'")
        if [[ "$done_already" == 1 ]]; then continue; fi
        echo "[db-init] $db <- $name"
        app_psql -d "$db" -f "$f"
        app_psql -d "$db" -c "INSERT INTO public.schema_migrations (name) VALUES ('$name')"
    done
}

# Somente arquivos NNNN_*.sql (fix_*.sql sao reparos pontuais e ficam de fora).
mapfile -t auth_files   < <(find "$SQL_DIR/AuthDB"   -maxdepth 1 -name '[0-9][0-9][0-9][0-9]_*.sql' | LC_ALL=C sort)
mapfile -t master_files < <(find "$SQL_DIR/MasterDB" -maxdepth 1 -name '[0-9][0-9][0-9][0-9]_*.sql' | LC_ALL=C sort)
apply auth   "${auth_files[@]}"
apply master "${master_files[@]}"

if [[ "$CABAL_DB_SEED" == 1 ]]; then
    echo "[db-init] seeds de DESENVOLVIMENTO (senhas fracas!)"
    mapfile -t seeds < <(find "$SQL_DIR/Seeds" -maxdepth 1 -name '*.sql' | LC_ALL=C sort)
    for f in "${seeds[@]}"; do
        # 0005 e 0006 sao copias das migracoes MasterDB/0031 e 0032 (ja aplicadas acima);
        # a 0005 ainda tem um erro de sintaxe (set_byte a mais na linha 111).
        case "$(basename "$f")" in
            0005_cashshop_premium_services.sql|0006_wardrobe_costumes_catalog.sql)
                echo "[db-init] pulando $(basename "$f") (duplicata de migracao)"; continue ;;
        esac
        if [[ "$(basename "$f")" == *_auth_* ]]; then apply auth "$f"; else apply master "$f"; fi
    done
fi

echo "[db-init] concluido."

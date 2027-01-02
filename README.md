# No Game – Emulador CABAL Online Episode 42

Emulador de servidor para o **CABAL Online Episode 42** (cliente BR x64), escrito em C, com
banco **PostgreSQL**. O objetivo é chegar o mais perto possível do jogo oficial, usando dados
e regras capturados do cliente.

> **Aviso:** projeto de estudo/preservação, sem vínculo com os donos do jogo. Não foi feito
> para ficar exposto à internet (veja [Segurança](#segurança)).

## Estrutura

| Pasta | Função |
|---|---|
| `AuthSvr/` | Servidor de login/autenticação |
| `MasterSvr/` | Servidor mestre: contas, personagens, sessões, grupos |
| `WorldSvr/` | Servidor de mundo (jogabilidade, dungeons, inventário, etc.) |
| `ChatSvr/` | Chat, amigos, mensageiro, correio e guilda |
| `AuctionSvr/` | Casa de leilões |
| `CoreLib/`, `NetLib/`, `Shared/` | Bibliotecas comuns: banco, arquivos, rede, protocolos |
| `RuntimeLib/`, `RuntimeDataLib/` | Regras e dados de execução do jogo |
| `ServerData/` | Lugar dos dados do servidor em XML (monstros, dungeons, loot, etc.). **Os XML não estão no repositório** |
| `Config/` | Arquivos `.ini` de cada serviço |
| `SQL/` | Scripts do banco (`PostgreSQL/` é o atual) |
| `docker/` | Imagem, Compose e script para compilar e subir tudo em Docker |

## Requisitos

- Linux (ou WSL2 no Windows). Os servidores foram rodados em Linux/Docker.
- Compilador C (GCC ou Clang) e **CMake ≥ 3.21**
- **PostgreSQL** (cliente `libpq` para compilar e servidor para rodar)
- Cliente oficial **CABAL EP42 BR x64** (não incluso)

## Configuração

### 1. Banco de dados

Como superusuário do PostgreSQL, crie os bancos e o papel dono deles. O papel e a senha **não**
ficam no repositório:

```sql
CREATE ROLE cabal LOGIN PASSWORD 'troque-esta-senha';
```

```bash
psql -U postgres -f SQL/PostgreSQL/0000_create_databases.sql   # cria os bancos "auth" e "master"
```

Depois aplique as migrações **em ordem numérica**:

```bash
for f in SQL/PostgreSQL/AuthDB/*.sql;   do psql -U cabal -d auth   -f "$f"; done
for f in SQL/PostgreSQL/MasterDB/*.sql; do psql -U cabal -d master -f "$f"; done
```

Atenção: existem dois arquivos com prefixo `0037`, `0045`, `0046` e `0047` em
`MasterDB/`; aplique todos. `fix_inventory_duration.sql` é um reparo pontual, não rode no
banco novo sem necessidade.

O repositório não traz contas nem personagens de teste.

### 2. Arquivos de configuração (`Config/*.ini`)

- `AuthSvr.ini` e `MasterSvr.ini`: a senha vem como `@CABAL_DB_PASSWORD@`. Substitua pelo
  valor real (ou renderize o arquivo com seu script de deploy). **Nunca** faça commit da
  senha real.
- `AuctionSvr.ini`, `ChatSvr.ini`, `WorldSvr.ini`: seção `[Database]` com
  `Host`, `Port`, `Name`, `User` e `Password`.
- `WorldSvr.ini`: `ServerDataPath = ServerData` e `RuntimeDataPath = Data`. A pasta `Data`
  vem do cliente oficial e **não** está no repositório. Os XML de `ServerData` também não
  estão: sem eles o código compila, mas o `WorldSvr` não tem os dados do jogo para funcionar.
- `[Auction]` deve ser **igual** em `AuctionSvr.ini` e `WorldSvr.ini`.

Portas padrão: Auth `38101`, World `38121`, Chat `38170`, Auction `38141`,
Master `38181` (Auth/World apontam para o Master em `38180/38181`, confira os `.ini`).

### 3. Compilar

```bash
cmake -S . -B build -DCABAL_DATABASE=PostgreSQL
cmake --build build -j
```

### 4. Iniciar

Suba na ordem: **MasterSvr → AuthSvr → ChatSvr/AuctionSvr → WorldSvr**, cada um lendo seu
`.ini` em `Config/`. Aponte o cliente EP42 para o IP/porta do AuthSvr.

### Com Docker

O `docker/docker-compose.yml` sobe o PostgreSQL, aplica as migrações e inicia os servidores.
Antes, crie o arquivo `docker/.env` com `POSTGRES_PASSWORD` e `CABAL_DB_PASSWORD`, e coloque a
pasta `Data` do seu cliente em `docker/CabalClient/Data` (ou indique outra em
`CABAL_CLIENT_DATA_DIR`). As portas ficam só em `127.0.0.1`.

```bash
docker compose -f docker/docker-compose.yml up -d --build
```

## Segurança

- Troque a senha do banco e não deixe as portas dos serviços abertas para a internet sem
  firewall.
- Não faça commit de `.env`, chaves ou capturas de rede (já listados no `.gitignore`).

## Créditos

Partes dos dados são derivadas do projeto [breaklee](https://github.com/notestsoft/breaklee)
(MIT, © 2021 Notestsoft). A lista completa de atribuições está em [NOTICE.txt](NOTICE.txt), e
os textos de licença ficam em `ServerData/dungeon_timer.NOTICE.txt` e
`ServerData/server_lottery_item_pool.NOTICE.txt`. Mantenha esses avisos ao redistribuir.

# No Game – Emulador CABAL Online Episode 42

Emulador de servidor para o **CABAL Online Episode 42** (cliente BR x64), escrito em C, com
banco **PostgreSQL**. O objetivo é chegar o mais perto possível do jogo oficial, usando dados
e regras capturados do cliente.

> **Aviso:** projeto de estudo/preservação, sem vínculo com os donos do jogo. Não use os
> dados de teste deste repositório em um servidor exposto à internet (veja
> [Segurança](#segurança)).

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
| `ServerData/` | Dados do servidor em XML/BIN (monstros, dungeons, loot, etc.) |
| `Config/` | Arquivos `.ini` de cada serviço |
| `SQL/` | Scripts do banco (`PostgreSQL/` é o atual) e seeds de teste |
| `Tools/` | `DungeonBot` (bot de testes), `AuctionProbe`, utilitários |
| `compat/ep42/` | Scripts de captura/análise de protocolo |
| `docs/` | Catálogos de dungeons, evidências e anotações |
| `tests/` | Testes automatizados (C com CMake, SQL, shell, Node) |

## Requisitos

- Linux (ou WSL2 no Windows). Os servidores foram rodados em Linux/Docker.
- Compilador C (GCC ou Clang) e **CMake ≥ 3.21**
- **PostgreSQL** (cliente `libpq` para compilar e servidor para rodar)
- Python 3.9+ para os scripts de `compat/`, `docs/tools/` e `Tools/`
- Node.js (somente para os testes `*.test.mjs`)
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

Seeds de **desenvolvimento** (opcional) estão em `SQL/PostgreSQL/Seeds/`.

### 2. Arquivos de configuração (`Config/*.ini`)

- `AuthSvr.ini` e `MasterSvr.ini`: a senha vem como `@CABAL_DB_PASSWORD@`. Substitua pelo
  valor real (ou renderize o arquivo com seu script de deploy). **Nunca** faça commit da
  senha real.
- `AuctionSvr.ini`, `ChatSvr.ini`, `WorldSvr.ini`: seção `[Database]` com
  `Host`, `Port`, `Name`, `User` e `Password`.
- `WorldSvr.ini`: `ServerDataPath = ServerData` e `RuntimeDataPath = Data`. A pasta `Data`
  vem do cliente oficial e **não** está no repositório.
- `[Auction]` deve ser **igual** em `AuctionSvr.ini` e `WorldSvr.ini`.

Portas padrão: Auth `38101`, World `38121`, Chat `38170`, Auction `38141`,
Master `38181` (Auth/World apontam para o Master em `38180/38181`, confira os `.ini`).

### 3. Compilar

Este repositório não traz um `CMakeLists.txt` na raiz (só em `tests/`). Para compilar os
servidores é preciso o arquivo de build do projeto original. A opção
`CABAL_DATABASE=PostgreSQL` seleciona o backend PostgreSQL.

Quando houver um build configurado:

```bash
cmake -S . -B build -DCABAL_DATABASE=PostgreSQL
cmake --build build -j
```

### 4. Iniciar

Suba na ordem: **MasterSvr → AuthSvr → ChatSvr/AuctionSvr → WorldSvr**, cada um lendo seu
`.ini` em `Config/`. Aponte o cliente EP42 para o IP/porta do AuthSvr.

## Testes

```bash
ctest --test-dir build --output-on-failure      # testes em C (tests/CMakeLists.txt)
sh tests/test_config_render.sh <script-de-render> # render de configuração
node --test tests/*.test.mjs                    # testes em Node
python -m unittest discover -s compat/ep42      # testes de captura de protocolo
```

Os `.sql` de `tests/` são para rodar contra um banco de teste (`psql -f`).
Os testes de PostgreSQL usam a variável `CABAL_TEST_PGPASSWORD`.

## DungeonBot

Bot headless para validar dungeons (`Tools/DungeonBot/`). Os scripts em `scripts/` exigem:

- `DUNGEONBOT_HOST`: IP/host do servidor (ou passe como argumento)
- um arquivo de contas de teste `docker/test/test-account.txt` (gerado por
  `scripts/make_bot_accounts.py`; **não** versionado)
- `DUNGEONBOT_BIN`, `DUNGEONBOT_OUT`, `DUNGEONBOT_TEMP_DIR`, `DUNGEONBOT_SSH_KNOWN_HOSTS`
  (opcionais)

## Segurança

- Os seeds criam as contas `admin` e `teste01` com **senhas fracas**. Use apenas em
  ambiente local de desenvolvimento.
- Troque a senha do banco e não deixe as portas dos serviços abertas para a internet sem
  firewall.
- Não faça commit de `.env`, chaves, capturas de rede ou `docker/test/test-account.txt`
  (já listados no `.gitignore`).

## Créditos

Partes dos dados são derivadas do projeto [breaklee](https://github.com/notestsoft/breaklee)
(MIT, © 2021 Notestsoft). A lista completa de atribuições está em [NOTICE.txt](NOTICE.txt), e
os textos de licença ficam em `ServerData/dungeon_timer.NOTICE.txt` e
`ServerData/server_lottery_item_pool.NOTICE.txt`. Mantenha esses avisos ao redistribuir.

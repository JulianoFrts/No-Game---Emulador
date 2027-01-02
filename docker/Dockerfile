# Contexto de build: raiz do repositorio (veja docker/docker-compose.yml).
# Somente Docker Official Images (verificadas no Docker Hub). Para fixar por digest,
# defina DEBIAN_IMAGE=debian:bookworm-slim@sha256:<digest> no docker/.env.
ARG DEBIAN_IMAGE=debian:bookworm-slim

# ------------------------------------------------------------------ build
FROM ${DEBIAN_IMAGE} AS build

RUN apt-get update \
 && apt-get install -y --no-install-recommends \
        build-essential cmake ninja-build pkg-config \
        libpq-dev libssl-dev zlib1g-dev \
 && rm -rf /var/lib/apt/lists/*

WORKDIR /src
COPY CMakeLists.txt ./
COPY CoreLib ./CoreLib
COPY NetLib ./NetLib
COPY Shared ./Shared
COPY RuntimeDataLib ./RuntimeDataLib
COPY RuntimeLib ./RuntimeLib
COPY MasterSvr ./MasterSvr
COPY AuthSvr ./AuthSvr
COPY ChatSvr ./ChatSvr
COPY AuctionSvr ./AuctionSvr
COPY WorldSvr ./WorldSvr


RUN cmake -S . -B build -G Ninja -DCABAL_DATABASE=PostgreSQL -DCMAKE_BUILD_TYPE=RelWithDebInfo \
 && cmake --build build \
 && cmake --install build --prefix /opt/cabal

# ------------------------------------------------------------------ runtime
FROM ${DEBIAN_IMAGE} AS runtime

RUN apt-get update \
 && apt-get install -y --no-install-recommends \
        libpq5 libssl3 zlib1g postgresql-client ca-certificates tini \
 && rm -rf /var/lib/apt/lists/* \
 && useradd --system --create-home --home-dir /opt/cabal cabal

COPY --chown=cabal:cabal --from=build /opt/cabal/bin /opt/cabal/bin
COPY --chown=cabal:cabal Config /opt/cabal/config-templates
COPY --chown=cabal:cabal ServerData /opt/cabal/run/ServerData
COPY --chown=cabal:cabal docker/entrypoint.sh /opt/cabal/entrypoint.sh

RUN sed -i 's/\r$//' /opt/cabal/entrypoint.sh \
 && chmod +x /opt/cabal/entrypoint.sh \
 && mkdir -p /opt/cabal/run/Data /opt/cabal/run/logs \
 && chown -R cabal:cabal /opt/cabal

USER cabal
WORKDIR /opt/cabal/run

# Auth, Master (Auth->Master), Master (World->Master), World, Auction, Chat
EXPOSE 38101 38180 38181 38121 38141 38170

ENTRYPOINT ["/usr/bin/tini", "--", "/opt/cabal/entrypoint.sh"]

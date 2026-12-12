#!/bin/sh
set -eu
fixture=$(mktemp)
output=$(mktemp)
trap 'rm -f "$fixture" "$output"' EXIT
printf 'Password="@CABAL_DB_PASSWORD@"\nHost=@CABAL_PUBLIC_HOST@\nWorld=@CABAL_WORLD_ID@\nPort=@CABAL_WORLD_PORT@\nTelemetry="@CABAL_TESTBOT_TELEMETRY_ACCOUNT_IDS@"\nEventLog="@CABAL_TESTBOT_EVENT_LOG@"\nGrantTickets="@CABAL_DUNGEON_TEST_GRANT_ACCOUNT_IDS@"\n' > "$fixture"
export CABAL_DB_PASSWORD='dummy&value|with\slashes;#='
export CABAL_WORLD_ID=3 CABAL_WORLD_PORT=38123 CABAL_PUBLIC_HOST=127.0.0.1
export CABAL_TESTBOT_TELEMETRY_ACCOUNT_IDS='4, 9'
export CABAL_DUNGEON_TEST_GRANT_ACCOUNT_IDS='4'
export CABAL_TESTBOT_EVENT_LOG='/opt/cabal/events/world4.jsonl'
sh "$1" --render "$fixture" > "$output"
grep -Fqx 'Password="dummy&value|with\slashes;#="' "$output"
grep -Fqx 'World=3' "$output"
grep -Fqx 'Telemetry="4, 9"' "$output"
grep -Fqx 'GrantTickets="4"' "$output"
grep -Fqx 'EventLog="/opt/cabal/events/world4.jsonl"' "$output"
export CABAL_DB_PASSWORD='dummy@CABAL_PUBLIC_HOST@&x'
sh "$1" --render "$fixture" > "$output"
grep -Fqx 'Password="dummy@CABAL_PUBLIC_HOST@&x"' "$output"
export CABAL_TESTBOT_TELEMETRY_ACCOUNT_IDS='4; touch /tmp/should-not-run'
if sh "$1" --render "$fixture" > "$output"; then exit 1; fi
export CABAL_TESTBOT_TELEMETRY_ACCOUNT_IDS='4'
export CABAL_TESTBOT_EVENT_LOG='/tmp/unapproved.jsonl'
if sh "$1" --render "$fixture" > "$output"; then exit 1; fi
export CABAL_TESTBOT_EVENT_LOG='/opt/cabal/events/world4.jsonl'
export CABAL_DUNGEON_TEST_GRANT_ACCOUNT_IDS='4; touch /tmp/should-not-run'
if sh "$1" --render "$fixture" > "$output"; then exit 1; fi
export CABAL_DUNGEON_TEST_GRANT_ACCOUNT_IDS='4'
export CABAL_WORLD_ID='3
[Injected]'
if sh "$1" --render "$fixture" > "$output"; then exit 1; fi

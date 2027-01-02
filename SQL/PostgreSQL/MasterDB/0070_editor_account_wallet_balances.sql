-- Migration 0070: tabelas de saldo da conta (eCoin, Milhagem, Arcane Gems) e auditoria do painel editor.
-- Copia de editor/scripts/schema.sql do projeto cabal-linux-port. O WorldSvr/ChatSvr leem editor_account_wallet
-- (Armario, eCoin, Milhagem) e editor_account_balances (Gems, Blessing Bead).
-- Additive migration. No changes to the emulator's existing tables or packets.
CREATE TABLE IF NOT EXISTS public.editor_audit (
 id BIGINT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
 character_id INTEGER NOT NULL,
 field TEXT NOT NULL CHECK (field IN ('character_data','inventory_data','equipment_data','skillslot_data','nation','overlord_data','merit','forcewing_data','anima_mastery','myth_data','soul_ability')),
 before_data BYTEA NOT NULL,
 after_data BYTEA NOT NULL,
 operation JSONB NOT NULL,
 created_at TIMESTAMPTZ NOT NULL DEFAULT now()
);
GRANT SELECT,INSERT ON public.editor_audit TO cabal;
GRANT USAGE,SELECT ON SEQUENCE public.editor_audit_id_seq TO cabal;

CREATE TABLE IF NOT EXISTS public.editor_benefit_audit (
 id BIGINT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
 account_id INTEGER NOT NULL,
 character_id INTEGER,
 kind TEXT NOT NULL CHECK (kind IN ('premium','bead')),
 action TEXT NOT NULL CHECK (action IN ('add','expiry','remove')),
 before_state JSONB,
 after_state JSONB,
 created_at TIMESTAMPTZ NOT NULL DEFAULT now()
);
GRANT SELECT,INSERT ON public.editor_benefit_audit TO cabal;
GRANT USAGE,SELECT ON SEQUENCE public.editor_benefit_audit_id_seq TO cabal;
CREATE TABLE IF NOT EXISTS public.editor_world_presence (
 world_id INTEGER PRIMARY KEY,
 backend_pid INTEGER NOT NULL,
 heartbeat TIMESTAMPTZ NOT NULL
);
GRANT SELECT,INSERT,UPDATE,DELETE ON public.editor_world_presence TO cabal;
CREATE TABLE IF NOT EXISTS public.editor_account_balances (
 account_id INTEGER PRIMARY KEY,
 force_gems NUMERIC(20,0) NOT NULL DEFAULT 0 CHECK(force_gems BETWEEN 0 AND 18446744073709551615),
 updated_at TIMESTAMPTZ NOT NULL DEFAULT now()
);
CREATE TABLE IF NOT EXISTS public.editor_account_audit (
 id BIGINT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
 account_id INTEGER NOT NULL,
 character_id INTEGER NOT NULL,
 before_gems NUMERIC(20,0) NOT NULL,
 after_gems NUMERIC(20,0) NOT NULL,
 operation JSONB NOT NULL,
 created_at TIMESTAMPTZ NOT NULL DEFAULT now()
);
GRANT SELECT,INSERT,UPDATE ON public.editor_account_balances TO cabal;
GRANT SELECT,INSERT ON public.editor_account_audit TO cabal;
GRANT USAGE,SELECT ON SEQUENCE public.editor_account_audit_id_seq TO cabal;
-- Recover only an explicitly audited panel edit. Never sum legacy character fields.
-- Idempotent: later starts cannot credit the same attempt again or replace a balance.
INSERT INTO public.editor_account_balances(account_id,force_gems)
SELECT DISTINCT ON(c.account_id) c.account_id,(a.operation->'patch'->>'gems')::numeric
FROM public.editor_audit a JOIN public.characters c ON c.id=a.character_id
WHERE a.field='character_data' AND a.operation->>'kind'='attributes'
 AND (a.operation->'patch'->>'gems') ~ '^\d{1,20}$'
 AND (a.operation->'patch'->>'gems')::numeric BETWEEN 0 AND 18446744073709551615
ORDER BY c.account_id,a.id DESC
ON CONFLICT(account_id) DO NOTHING;
-- Account wallet for currencies the emulator does not persist yet (eCoin/cash, Fantasia mileage, Arcane Gems). Additive only.
CREATE TABLE IF NOT EXISTS public.editor_account_wallet (
 account_id INTEGER PRIMARY KEY,
 ecoin NUMERIC(20,0) NOT NULL DEFAULT 0 CHECK(ecoin BETWEEN 0 AND 4294967295),
 mileage NUMERIC(20,0) NOT NULL DEFAULT 0 CHECK(mileage BETWEEN 0 AND 18446744073709551615),
 arcane_gems NUMERIC(20,0) NOT NULL DEFAULT 0 CHECK(arcane_gems BETWEEN 0 AND 18446744073709551615),
 updated_at TIMESTAMPTZ NOT NULL DEFAULT now()
);
CREATE TABLE IF NOT EXISTS public.editor_wallet_audit (
 id BIGINT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
 account_id INTEGER NOT NULL,
 character_id INTEGER NOT NULL,
 currency TEXT NOT NULL,
 before_amount NUMERIC(20,0) NOT NULL,
 after_amount NUMERIC(20,0) NOT NULL,
 operation JSONB NOT NULL,
 created_at TIMESTAMPTZ NOT NULL DEFAULT now()
);
GRANT SELECT,INSERT,UPDATE ON public.editor_account_wallet TO cabal;
GRANT SELECT,INSERT ON public.editor_wallet_audit TO cabal;
GRANT USAGE,SELECT ON SEQUENCE public.editor_wallet_audit_id_seq TO cabal;

-- Atualiza também o catálogo de campos auditados em instalações existentes.
ALTER TABLE public.editor_audit
 DROP CONSTRAINT IF EXISTS editor_audit_field_check,
 ADD CONSTRAINT editor_audit_field_check
 CHECK (field IN ('character_data','inventory_data','equipment_data','skillslot_data','nation','overlord_data','merit','forcewing_data','anima_mastery','myth_data','soul_ability'));

ALTER TABLE IF EXISTS public.cashshop_tab
 ADD COLUMN IF NOT EXISTS display_order smallint CHECK (display_order BETWEEN 0 AND 5);

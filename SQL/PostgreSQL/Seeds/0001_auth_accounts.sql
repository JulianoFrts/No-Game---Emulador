-- Seed AuthDB accounts: admin (senha: admin) e teste01 (senha: teste01)
-- ATENCAO: contas de DESENVOLVIMENTO com senha fraca. Nunca aplicar em servidor publico/producao.
INSERT INTO accounts (id, username, email, email_verified, salt, hash, created_at, updated_at, deleted_at) VALUES
(1, 'teste01', 'teste01@localhost.test', true,
 '\x0cee2f742d4950ee43573706fc5aa8d8daa0ca739c7d20428589b2be9a4d34c8ebaa121a49c27696c1fa84fff973e8d0a26a4db8bb21e39e9ee8ab2c43ec9a0b',
 '\x72d774f9fe3312963772be5474fa7fa11231139e84455307bb57e3ec14800fa589c724ed5d8cabe0022682cd609a68b16ef630efd4ec42b1a7d998589a04ae72',
 unix_timestamp(), unix_timestamp(), NULL),
(2, 'admin', 'admin@localhost.test', true,
 '\x071dbb2d7a7700a2b92eef84fc5f07b0394b4a1c12f124ff3ee8ea2144717ab670025124080c8e1188cc195e1f51ab2dad27ebe5046194787b5255c4eb377cbb',
 '\x2c262879adcb27dd86b208d5e10a0c992fdf5c1197f7cdf1c640965e926829db08620f6a04d898d916908ef47885f4a117142a85ade04edf7da08b14aef26071',
 unix_timestamp(), unix_timestamp(), NULL)
ON CONFLICT (id) DO UPDATE SET
    username = EXCLUDED.username,
    email = EXCLUDED.email,
    salt = EXCLUDED.salt,
    hash = EXCLUDED.hash,
    updated_at = EXCLUDED.updated_at;

SELECT pg_catalog.setval('accounts_id_seq', (SELECT GREATEST(MAX(id), 2) FROM accounts), true);

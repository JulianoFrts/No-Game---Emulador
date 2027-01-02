#pragma once

#include "Base.h"

/* Conexao unica do WorldSvr com o PostgreSQL (Shared/DatabaseConnection.h). Uma vez por volta do servidor: se algum sistema devolveu o
 * controle com uma transacao aberta, desfaz e registra, para ela nao engolir as gravacoes dos outros. */
Void ServerSharedDatabaseUpdate(Void);

/* Fecha a conexao no desligamento */
Void ServerSharedDatabaseStop(Void);

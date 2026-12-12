#include "WorldSvr/HelperAutoAttack.h"
#include "WorldSvr/Server.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Funcao 3 do canal Helper (SET_ENABLED Auto-Extracao) liga/desliga Client->HelperAutoExtract do personagem
   online, sem depender da opcao Helper.AutoAttack (executor do servidor). */
Void SocketSend(SocketRef s, SocketConnectionRef c, Void* p) { (void)s; (void)c; (void)p; }
Void SocketDisconnect(SocketRef s, SocketConnectionRef c) { (void)s; (void)c; }
Void BroadcastToWorld(ServerContextRef server, RTWorldRef world, RTEntity entity, Int32 x, Int32 y, Void* packet) {
    (void)server; (void)world; (void)entity; (void)x; (void)y; (void)packet;
}

int main(void) {
    static struct _ServerContext server;
    static struct _Config config;
    static struct _Socket socket;
    static struct _ClientContext client;
    server.Config = &config;
    server.ClientSocket = &socket;
    config.Helper.AutoAttack = 0;
    ArrayInitializeEmpty(&socket.Connections, sizeof(struct _SocketConnection), 1);
    SocketConnectionRef connection = ArrayAppendUninitializedElement(&socket.Connections);
    memset(connection, 0, sizeof(*connection));
    connection->Userdata = &client;
    client.Connection = connection;
    client.CharacterEntity.Serial = 7;
    strcpy(client.CharacterName, "Juliano");

    assert(HelperAutoSetEnabled(&server, "Juliano", HELPER_FEATURE_EXTRACT, true) == HELPER_RESULT_OK);
    assert(client.HelperAutoExtract);
    assert(HelperAutoSetEnabled(&server, "Juliano", HELPER_FEATURE_EXTRACT, false) == HELPER_RESULT_OK);
    assert(!client.HelperAutoExtract);
    assert(HelperAutoSetEnabled(&server, "Outro", HELPER_FEATURE_EXTRACT, true) == HELPER_RESULT_NOT_FOUND);
    assert(!client.HelperAutoExtract);
    /* Auto-Pick continua nao implementado no servidor; Auto-Attack do servidor segue atras da opcao */
    assert(HelperAutoSetEnabled(&server, "Juliano", HELPER_FEATURE_PICK, true) == HELPER_RESULT_NOT_IMPLEMENTED);
    assert(HelperAutoSetEnabled(&server, "Juliano", HELPER_FEATURE_ATTACK, true) == HELPER_RESULT_DISABLED);

    printf("PASS helper auto extract toggle\n");
    return 0;
}

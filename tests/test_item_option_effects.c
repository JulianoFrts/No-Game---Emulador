#include "RuntimeLib/Character.h"
#include <assert.h>
#include <stdio.h>

/* Opcoes epicas/unicas do ItemOptions com os valores mostrados no jogo (prints de 06/11, codigos oficiais da captura
 * 20261106-211213): byte = indice (bits 0-3) | nivel 1..7 (bits 4-6) | sorteada (bit 7); acessorio = 4 opcoes (bytes 0-3,
 * rare_code_etc ACSY/UniqueACSY), arma/armadura = byte 0 (rare_code_equip, coluna do grau ou Uniquegrade do item unico). */
static void Expect(Int32 ItemID, Int32 Type, Int32 Grade, UInt64 Options, const Int32* Codes, const Int32* Values, Int32 Count) {
    Int32 GotCodes[8] = { 0 }, GotValues[8] = { 0 };
    Int32 Got = RTItemOptionEffects(ItemID, Type, Grade, Options, GotCodes, GotValues, 8);
    if (Got != Count) { printf("item %d: %d opcoes, esperado %d\n", ItemID, Got, Count); assert(0); }
    for (Int32 Index = 0; Index < Count; Index++) {
        if (GotCodes[Index] != Codes[Index] || GotValues[Index] != Values[Index]) {
            printf("item %d opcao %d: codigo %d valor %d, esperado %d %d\n", ItemID, Index, GotCodes[Index], GotValues[Index], Codes[Index], Values[Index]);
            assert(0);
        }
    }
}

int main(void) {
    /* Anel de Tempus: Ataques +15, Acerto +100, HP +50, Perfuracao +50 */
    Expect(33554553, 15, 13, 0x1af899bbull, (Int32[]){ 113, 79, 1, 80 }, (Int32[]){ 15, 100, 50, 50 }, 4);
    /* Anel do Doutor Mazel: Acerto +100, HP +50, Ataques +18, Perfuracao +50 */
    Expect(33556093, 15, 13, 0x1afbf899ull, (Int32[]){ 79, 1, 113, 80 }, (Int32[]){ 100, 50, 18, 50 }, 4);
    /* Bracelete de Siena: Danos Criticos +5%, Ataques +21, Ataques +9, Perfuracao +50 */
    Expect(33554724, 33, 12, 0x1fd9c9ebull, (Int32[]){ 8, 113, 113, 80 }, (Int32[]){ 5, 21, 9, 50 }, 4);
    /* Amuleto da Orphidia: Danos Criticos +6%, +4%, Amp. de todas as tecnicas +1% */
    Expect(33555162, 16, 10, 0xdaabbbull, (Int32[]){ 8, 8, 114 }, (Int32[]){ 6, 4, 1 }, 3);
    /* Elmo de Drei Frame (GU), item unico: Opcao Unica Amp. de todas as tecnicas +3% (nivel 6 do byte 0xEF) */
    Expect(2728, 12, 11, 0xefull, (Int32[]){ 114 }, (Int32[]){ 3 }, 1);
    /* Armadura e Elmo de Dragonium (GU), testes oficiais do painel: epica 13% e 27%; os bytes 1-2 sao opcionais de slot */
    Expect(33557480, 8, 15, 805322751ull, (Int32[]){ 114 }, (Int32[]){ 13 }, 1);
    Expect(33557507, 12, 15, 806692084ull, (Int32[]){ 8 }, (Int32[]){ 27 }, 1);
    /* Armadura UNICA: ate 3 opcoes (bytes 0-2), sem opcional de slot (prints oficiais do mercado, 06/11) */
    Expect(2718, 9, 11, 0xeadfeaull, (Int32[]){ 113, 114, 113 }, (Int32[]){ 14, 1, 14 }, 3);   /* Luva de Drei Frame (EA) */
    Expect(2723, 10, 11, 0xd1ecffull, (Int32[]){ 114, 12, 5 }, (Int32[]){ 5, 20, 10 }, 3);    /* Greva de Drei Frame (GA) */
    /* Sem opcao (byte zerado ou nivel 0) */
    Expect(33554553, 15, 13, 0, (Int32[]){ 0 }, (Int32[]){ 0 }, 0);
    /* EP42 request.enc, Safira +4/+5, Rubi +6, Ametista +7 e Âmbar Roxo. */
    Expect(3807, RUNTIME_ITEM_TYPE_CHARM, 1, 58067, (Int32[]){ 114, 113 }, (Int32[]){ 1, 14 }, 2);
    Expect(3808 | RUNTIME_ITEM_MASK_ACCOUNT_BINDING, RUNTIME_ITEM_TYPE_CHARM, 1, 11723665,
        (Int32[]){ 70, 114, 113 }, (Int32[]){ 4, 2, 15 }, 3);
    Expect(3817, RUNTIME_ITEM_TYPE_CHARM, 1, 15917985,
        (Int32[]){ 70, 114, 113 }, (Int32[]){ 6, 2, 18 }, 3);
    Expect(33554720, RUNTIME_ITEM_TYPE_CHARM, 1, 12776369,
        (Int32[]){ 70, 114, 113 }, (Int32[]){ 10, 3, 21 }, 3);
    Expect(33555606, RUNTIME_ITEM_TYPE_CHARM, 1, 12751793,
        (Int32[]){ 70, 114, 113 }, (Int32[]){ 10, 5, 21 }, 3);
    assert(RTItemOptionRollCount(3808, RUNTIME_ITEM_TYPE_CHARM) == 0);
    printf("PASS item option effects\n");
    return 0;
}

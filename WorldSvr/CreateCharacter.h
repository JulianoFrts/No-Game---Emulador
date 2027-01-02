#pragma once
#include "ClientProtocol.h"

/* Version 681 sender 0x14090ace8 inserts an unknown byte before SlotIndex.
 * Normalize only the wire representation; retain account and style checks. */
static inline Bool Ep42NormalizeCreateCharacter(const UInt8 *Source, UInt32 Length, UInt8 *Destination) {
    if (Length < 19) return false;
    UInt8 NameLength = Source[18];
    if (NameLength < MIN_CHARACTER_NAME_LENGTH || NameLength > MAX_CHARACTER_NAME_LENGTH ||
        Length < 19U + NameLength) return false;
    memcpy(Destination, Source, 16);
    Destination[16] = Source[17];
    Destination[17] = NameLength;
    memcpy(Destination + 18, Source + 19, NameLength);
    ((C2S_DATA_CREATE_CHARACTER *)Destination)->Signature.Length = 18 + NameLength;
    return true;
}

static inline Bool CreateNameIsLetter(UInt8 Value) {
    return (Value >= 'A' && Value <= 'Z') || (Value >= 'a' && Value <= 'z');
}

/* Nome sem espaco, controle nem os sinais que quebram comando e aviso, e que nao se passe por GM: "[GM]Nome", "GM_Nome", "NomeGM" nao,
 * "Gmail" e "Magma" sim (o "gm" faz parte da palavra). */
static inline Bool CreateNameIsAllowed(const Char *Name, UInt32 Length) {
    static const Char *const Reserved[] = { "gamemaster", "administrador" };
    Char Lower[MAX_CHARACTER_NAME_LENGTH + 1] = { 0 };
    if (Length > MAX_CHARACTER_NAME_LENGTH) return false;
    for (UInt32 Index = 0; Index < Length; Index++) {
        UInt8 Value = (UInt8)Name[Index];
        if (Value <= 0x20 || Value == 0x7F || Value == 0xA0 || strchr("\"'`%\\", Value)) return false;
        Lower[Index] = (Char)(Value >= 'A' && Value <= 'Z' ? Value + 32 : Value);
    }
    for (UInt32 Index = 0; Index + 1 < Length; Index++) {
        if (Lower[Index] != 'g' || Lower[Index + 1] != 'm') continue;
        Bool AfterLower = Index > 0 && Name[Index - 1] >= 'a' && Name[Index - 1] <= 'z';
        Bool Starts = Index == 0 || !CreateNameIsLetter((UInt8)Name[Index - 1]) || (AfterLower && Name[Index] == 'G' && Name[Index + 1] == 'M');
        UInt8 Next = Index + 2 < Length ? (UInt8)Name[Index + 2] : 0;
        if (Starts && !(Next >= 'a' && Next <= 'z')) return false;
    }
    for (UInt32 Index = 0; Index < sizeof(Reserved) / sizeof(Reserved[0]); Index++) {
        if (strstr(Lower, Reserved[Index])) return false;
    }
    return true;
}

static inline Bool Ep42CreateAuraAllowed(UInt32 Version, UInt32 AuraCode) {
    /* Native 681 creation defaults observed: 0x0c004015 and 0x0c834615. */
    return AuraCode == 0 || (Version == 681 && AuraCode == 1);
}

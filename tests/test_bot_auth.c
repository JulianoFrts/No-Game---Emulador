#include "Tools/DungeonBot/BotAuth.h"
#include <assert.h>
#include <openssl/bio.h>
#include <openssl/bn.h>
#include <openssl/rsa.h>
#include <openssl/x509.h>
#include <string.h>

/* Same key format the AuthSvr sends in S2C_PUBLICKEY (OnPublicKey.c): i2d_RSAPublicKey DER. */
static RSA* MakeServerKey(UInt8** Der, Int32* DerLength) {
    RSA* Key = RSA_new();
    BIGNUM* Exponent = BN_new();
    BN_set_word(Exponent, RSA_F4);
    assert(RSA_generate_key_ex(Key, 2048, Exponent, NULL) == 1);
    BN_free(Exponent);
    *Der = NULL;
    *DerLength = i2d_RSAPublicKey(Key, Der);
    assert(*DerLength > 0);
    return Key;
}

static void TestCredentialsDecryptLikeAuthSvr(void) {
    UInt8* Der = NULL;
    Int32 DerLength = 0;
    RSA* Key = MakeServerKey(&Der, &DerLength);

    UInt8 Cipher[512];
    Int32 Length = BotAuthEncryptCredentials(Der, DerLength, "dungeonbot", "s3nh4Bot", Cipher, sizeof(Cipher));
    assert(Length == RSA_size(Key));

    UInt8 Plain[512] = { 0 };
    Int32 PlainLength = RSA_private_decrypt(Length, Cipher, Plain, Key, RSA_PKCS1_OAEP_PADDING);
    assert(PlainLength == 162);
    assert(strcmp((char*)&Plain[0], "dungeonbot") == 0);
    assert(strcmp((char*)&Plain[129], "s3nh4Bot") == 0);

    OPENSSL_free(Der);
    RSA_free(Key);
}

static void TestRejectsLongCredentials(void) {
    UInt8* Der = NULL;
    Int32 DerLength = 0;
    RSA* Key = MakeServerKey(&Der, &DerLength);
    UInt8 Cipher[512];
    assert(BotAuthEncryptCredentials(Der, DerLength, "usuario_com_mais_de_16", "x", Cipher, sizeof(Cipher)) < 0);
    assert(BotAuthEncryptCredentials(Der, DerLength, "bot", "senha_com_mais_de_16_chars", Cipher, sizeof(Cipher)) < 0);
    assert(BotAuthEncryptCredentials((const UInt8*)"lixo", 4, "bot", "x", Cipher, sizeof(Cipher)) < 0);
    OPENSSL_free(Der);
    RSA_free(Key);
}

int main(void) {
    TestCredentialsDecryptLikeAuthSvr();
    TestRejectsLongCredentials();
    return 0;
}

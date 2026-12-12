#include <errno.h>
#include <stdint.h>
#include "Diagnostic.h"
#include "ParsePrimitives.h"
#include "Util.h"
#include <ctype.h>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <openssl/crypto.h>
#ifndef _WIN32
#include <strings.h>
#define ConfigCompare strcasecmp
#else
#define ConfigCompare _stricmp
#endif
static Char kRandomKeyTable[]="0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
Timestamp GetTimestamp(void) { return (Timestamp)time(NULL); }
Timestamp GetMonotonicMilliseconds(void) {
#ifdef _WIN32
    return (Timestamp)GetTickCount64();
#else
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC,&now)!=0) FatalError("Monotonic clock failed");
    return (Timestamp)now.tv_sec*1000+(Timestamp)now.tv_nsec/1000000;
#endif
}
Void WaitForNextTick(Timestamp StartedAt, UInt32 IntervalMilliseconds) {
    Timestamp elapsed = GetMonotonicMilliseconds() - StartedAt;
    if (elapsed >= IntervalMilliseconds) return;
    UInt32 remaining = IntervalMilliseconds - (UInt32)elapsed;
#ifdef _WIN32
    Sleep(remaining);
#else
    struct timespec delay = { remaining / 1000, (remaining % 1000) * 1000000L };
    while (nanosleep(&delay, &delay) != 0 && errno == EINTR) {}
#endif
}
Bool GetPlatformErrorMessage(CString buffer, Int32 length) {
    if (!buffer || length<1) return false;
#ifdef _WIN32
    DWORD code=GetLastError(); LPSTR message=NULL;
    if (!code || !FormatMessageA(FORMAT_MESSAGE_ALLOCATE_BUFFER|FORMAT_MESSAGE_FROM_SYSTEM|FORMAT_MESSAGE_IGNORE_INSERTS,NULL,code,0,(LPSTR)&message,0,NULL)) return false;
    snprintf(buffer,(size_t)length,"%s",message); LocalFree(message);
#else
    if (!errno) return false;
    snprintf(buffer,(size_t)length,"%s",strerror(errno));
#endif
    return true;
}
static Bool LegacyPasswordDigest(CString password, const UInt8 *salt, Int32 saltLength, UInt8 hash[64]) {
    if (!password || !salt || saltLength!=64) return false;
    EVP_MD_CTX *context=EVP_MD_CTX_new(); unsigned int length=0;
    if (!context) return false;
    Bool ok=EVP_DigestInit_ex(context,EVP_sha512(),NULL)==1 &&
        EVP_DigestUpdate(context,salt,(size_t)saltLength)==1 &&
        EVP_DigestUpdate(context,password,strlen(password)+1)==1 &&
        EVP_DigestFinal_ex(context,hash,&length)==1 && length==64;
    EVP_MD_CTX_free(context); return ok;
}
Bool CreatePasswordHash(CString password, UInt8 **salt, Int32 *saltLength, UInt8 **hash, Int32 *hashLength) {
    if (!password || !salt || !saltLength || !hash || !hashLength) return false;
    *salt=NULL; *hash=NULL; *saltLength=0; *hashLength=0;
    UInt8 *newSalt=malloc(64), *newHash=malloc(64);
    if (!newSalt || !newHash || RAND_bytes(newSalt,64)!=1 || !LegacyPasswordDigest(password,newSalt,64,newHash)) {
        free(newSalt); free(newHash); return false;
    }
    *salt=newSalt; *hash=newHash; *saltLength=64; *hashLength=64; return true;
}
Bool ValidatePasswordHash(CString password, UInt8 *salt, Int32 saltLength, UInt8 *hash, Int32 hashLength) {
    UInt8 computed[64];
    if (!hash || hashLength!=64 || !LegacyPasswordDigest(password,salt,saltLength,computed)) return false;
    Bool ok=CRYPTO_memcmp(computed,hash,64)==0;
    OPENSSL_cleanse(computed,sizeof(computed)); return ok;
}
Void GenerateRandomKey(CString buffer, Int32 length) {
    for (Int32 i=0;i<length;++i) buffer[i]=kRandomKeyTable[rand()%(sizeof(kRandomKeyTable)-1)];
}

UInt32 SwapUInt32(
    UInt32 Value
) {
    Value = ((Value << 8) & 0xFF00FF00) | ((Value >> 8) & 0xFF00FF);
    return (Value << 16) | (Value >> 16);
}

Int32 Random(Int32* Seed) {
    *Seed = ((*Seed * 1103515245) + 12345) & 0x7fffffff;
    return *Seed;
}

Int32 RandomRange(Int32* Seed, Int32 Min, Int32 Max) {
    Int32 Value = Random(Seed);
    return Min + Value % (Max - Min + 1);
}

static Bool ConfigReadValid = true;
Void ConfigReadBegin(Void) { ConfigReadValid=true; }
Bool ConfigReadSucceeded(Void) { return ConfigReadValid; }
static Int64 ConfigSigned(CString Text, Int64 Min, Int64 Max) {
    char* End; errno=0;
    Int64 Value=strtoll(Text,&End,(Text[0]=='0' && (Text[1]=='x' || Text[1]=='X')) ? 16 : 10);
    if(!*Text || *End || errno || Value<Min || Value>Max) { ConfigReadValid=false; return 0; }
    return Value;
}
static UInt64 ConfigUnsigned(CString Text, UInt64 Max) {
    char* End; errno=0;
    UInt64 Value=strtoull(Text,&End,(Text[0]=='0' && (Text[1]=='x' || Text[1]=='X')) ? 16 : 10);
    if(!*Text || Text[0]=='-' || *End || errno || Value>Max) { ConfigReadValid=false; return 0; }
    return Value;
}

static char *TrimConfig(char *text) {
    while (isspace((unsigned char)*text)) ++text;
    size_t size=strlen(text);
    while (size && isspace((unsigned char)text[size-1])) text[--size]=0;
    if (size>=2 && ((text[0]=='"' && text[size-1]=='"') || (text[0]=='\'' && text[size-1]=='\''))) {
        text[size-1]=0; ++text;
    }
    return text;
}
Void ReadConfigString(CString file, CString key, CString fallback, CString result, Int32 capacity) {
    if (!result || capacity<1) return;
    char defaultValue[MAX_PATH];
    snprintf(defaultValue,sizeof(defaultValue),"%s",fallback ? fallback : "");
    snprintf(result,(size_t)capacity,"%s",TrimConfig(defaultValue));
    const char *dot=strchr(key,'.');
    if (!dot || dot==key || !dot[1]) return;
    char wanted[MAX_PATH]; size_t length=(size_t)(dot-key);
    if (length>=sizeof(wanted)) return;
    memcpy(wanted,key,length); wanted[length]=0;
    FILE *stream=fopen(file,"r");
    if (!stream) return;
    char line[2*MAX_PATH], section[MAX_PATH]="";
    while (fgets(line,sizeof(line),stream)) {
        char *value=TrimConfig(line);
        if (!*value || *value==';' || *value=='#') continue;
        if (*value=='[') {
            char *end=strchr(value,']');
            if (end) { *end=0; snprintf(section,sizeof(section),"%s",TrimConfig(value+1)); }
            continue;
        }
        char *equal=strchr(value,'=');
        if (!equal) continue;
        *equal=0;
        if (ConfigCompare(section,wanted)==0 && ConfigCompare(TrimConfig(value),dot+1)==0) {
            snprintf(result,(size_t)capacity,"%s",TrimConfig(equal+1));
            break;
        }
    }
    fclose(stream);
}

Void ReadConfigCharArray(
    CString FilePath,
    CString KeyPath,
    CString Default,
    Char* Result,
    Int32 ResultLength
) {
    ReadConfigString(FilePath, KeyPath, Default, Result, ResultLength);
}

Void ReadConfigBool(
    CString FilePath,
    CString KeyPath,
    CString Default,
    Bool* Result
) {
    Char Buffer[MAX_PATH] = { 0 };
    ReadConfigString(FilePath, KeyPath, Default, Buffer, MAX_PATH);
    *Result = (Bool)ConfigSigned(Buffer, 0, 1);
}

Void ReadConfigInt8(
    CString FilePath,
    CString KeyPath,
    CString Default,
    Int8* Result
) {
    Char Buffer[MAX_PATH] = { 0 };
    ReadConfigString(FilePath, KeyPath, Default, Buffer, MAX_PATH);
    *Result = (Int8)ConfigSigned(Buffer, INT8_MIN, INT8_MAX);
}

Void ReadConfigInt16(
    CString FilePath,
    CString KeyPath,
    CString Default,
    Int16* Result
) {
    Char Buffer[MAX_PATH] = { 0 };
    ReadConfigString(FilePath, KeyPath, Default, Buffer, MAX_PATH);
    *Result = (Int16)ConfigSigned(Buffer, INT16_MIN, INT16_MAX);
}

Void ReadConfigInt32(
    CString FilePath,
    CString KeyPath,
    CString Default,
    Int32* Result
) {
    Char Buffer[MAX_PATH] = { 0 };
    ReadConfigString(FilePath, KeyPath, Default, Buffer, MAX_PATH);
    *Result = (Int32)ConfigSigned(Buffer, INT32_MIN, INT32_MAX);
}

Void ReadConfigInt64(
    CString FilePath,
    CString KeyPath,
    CString Default,
    Int64* Result
) {
    Char Buffer[MAX_PATH] = { 0 };
    ReadConfigString(FilePath, KeyPath, Default, Buffer, MAX_PATH);
    *Result = (Int64)ConfigSigned(Buffer, INT64_MIN, INT64_MAX);
}

Void ReadConfigUInt8(
    CString FilePath,
    CString KeyPath,
    CString Default,
    UInt8* Result
) {
    Char Buffer[MAX_PATH] = { 0 };
    ReadConfigString(FilePath, KeyPath, Default, Buffer, MAX_PATH);
    *Result = (UInt8)ConfigUnsigned(Buffer, UINT8_MAX);
}

Void ReadConfigUInt16(
    CString FilePath,
    CString KeyPath,
    CString Default,
    UInt16* Result
) {
    Char Buffer[MAX_PATH] = { 0 };
    ReadConfigString(FilePath, KeyPath, Default, Buffer, MAX_PATH);
    *Result = (UInt16)ConfigUnsigned(Buffer, UINT16_MAX);
}

Void ReadConfigUInt32(
    CString FilePath,
    CString KeyPath,
    CString Default,
    UInt32* Result
) {
    Char Buffer[MAX_PATH] = { 0 };
    ReadConfigString(FilePath, KeyPath, Default, Buffer, MAX_PATH);
    *Result = (UInt32)ConfigUnsigned(Buffer, UINT32_MAX);
}

Void ReadConfigUInt64(
    CString FilePath,
    CString KeyPath,
    CString Default,
    UInt64* Result
) {
    Char Buffer[MAX_PATH] = { 0 };
    ReadConfigString(FilePath, KeyPath, Default, Buffer, MAX_PATH);
    *Result = (UInt64)ConfigUnsigned(Buffer, UINT64_MAX);
}

#include "ServerOptions.h"
#include "Diagnostic.h"
#include <ctype.h>
#include <errno.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

typedef struct { const char *Section, *Key; size_t Offset, Capacity; int Type; Int64 Min; UInt64 Max; } Option;
static const Option Options[] = {
#define OPTION_TEXT(N,S,K,D) {S,K,offsetof(ServerOptions,N),sizeof(((ServerOptions*)0)->N),0,0,0},
#define OPTION_INT(N,S,K,D,L,H) {S,K,offsetof(ServerOptions,N),sizeof(Int64),1,L,H},
#define OPTION_UINT(N,S,K,D,L,H) {S,K,offsetof(ServerOptions,N),sizeof(UInt64),2,L,H},
#include "ServerOptionsDefinition.h"
#undef OPTION_TEXT
#undef OPTION_INT
#undef OPTION_UINT
};
static ServerOptions Current;
static Bool Initialized;
static void Defaults(ServerOptions* O) {
    memset(O,0,sizeof(*O));
#define OPTION_TEXT(N,S,K,D) snprintf(O->N,sizeof(O->N),"%s",D);
#define OPTION_INT(N,S,K,D,L,H) O->N=D;
#define OPTION_UINT(N,S,K,D,L,H) O->N=D;
#include "ServerOptionsDefinition.h"
#undef OPTION_TEXT
#undef OPTION_INT
#undef OPTION_UINT
}
const ServerOptions* ServerOptionsGet(void) {
    if (!Initialized) { Defaults(&Current); Initialized=true; }
    return &Current;
}
static char* Trim(char* Text) {
    while (isspace((unsigned char)*Text)) Text++;
    size_t N=strlen(Text); while(N && isspace((unsigned char)Text[N-1])) Text[--N]=0;
    return Text;
}
static int Equal(const char* A,const char* B) {
    while(*A && *B && tolower((unsigned char)*A)==tolower((unsigned char)*B)) {A++; B++;}
    return *A==*B;
}
Bool ServerOptionsLoad(const char* Path) {
    FILE* F=Path ? fopen(Path,"rb") : NULL;
    if(!F) return false;
    ServerOptions Next; Defaults(&Next);
    unsigned char Seen[sizeof(Options)/sizeof(Options[0])]={0};
    char Line[4096], Section[128]=""; Bool Ok=true;
    while(fgets(Line,sizeof(Line),F)) {
        if(!strchr(Line,'\n') && !feof(F)) {Ok=false; break;}
        char* V=Trim(Line);
        if((unsigned char)V[0]==0xef && (unsigned char)V[1]==0xbb && (unsigned char)V[2]==0xbf) V+=3;
        if(!*V || *V==';' || *V=='#') continue;
        if(*V=='[') {
            char* End=strchr(V,']'); if(!End) {Ok=false; break;}
            *End=0; V=Trim(V+1); if(strlen(V)>=sizeof(Section)) {Ok=false;break;}
            strcpy(Section,V); continue;
        }
        char* Sep=strchr(V,'='); if(!Sep) {Ok=false;break;}
        *Sep=0; char* Key=Trim(V); V=Trim(Sep+1);
        for(size_t I=0; I<sizeof(Options)/sizeof(Options[0]); I++) {
            const Option* O=&Options[I];
            if(!Equal(Section,O->Section) || !Equal(Key,O->Key)) continue;
            if(Seen[I]++) {Ok=false; break;}
            size_t N=strlen(V);
            if(N && (*V=='\'' || *V=='"')) {
                if(N<2 || V[N-1]!=*V) {Ok=false;break;}
                V[N-1]=0; V++; N-=2;
            }
            char* Destination=(char*)&Next+O->Offset;
            if(O->Type==0) {
                if(N>=O->Capacity) {Ok=false;break;}
                memcpy(Destination,V,N+1);
            } else {
                char* End; errno=0;
                if(!*V) {Ok=false;break;}
                if(O->Type==1) {
                    Int64 Number=strtoll(V,&End,10);
                    if(errno || *End || Number<O->Min || (Number>=0 && (UInt64)Number>O->Max)) {Ok=false;break;}
                    memcpy(Destination,&Number,sizeof(Number));
                } else {
                    UInt64 Number=strtoull(V,&End,10);
                    if(*V=='-' || errno || *End || Number<(UInt64)O->Min || Number>O->Max) {Ok=false;break;}
                    memcpy(Destination,&Number,sizeof(Number));
                }
            }
            break;
        }
        if(!Ok) break;
    }
    if(ferror(F)) Ok=false;
    fclose(F);
    if(strcmp(Next.LogMode,"all") && strcmp(Next.LogMode,"errors-connections")) Ok=false;
    if(Next.WarehouseTaxMin>Next.WarehouseTaxMax) Ok=false;
    if(!Ok) { LogMessage(LOG_LEVEL_ERROR,"Invalid INI options; configuration was not applied"); return false; }
    Current=Next; Initialized=true; return true;
}

#include <CoreLib/CoreLib.h>
#include <unistd.h>
int main(int argc, char **argv) {
    assert(argc==2);
    if (strcmp(argv[1],"hash")==0) {
        UInt8 salt[64], expected[64]={0x0a,0x60,0xf7,0xea,0x41,0x1c,0x0e,0x3c,0x00,0xd5,0xef,0x10,0x89,0xd9,0x4d,0xd1,0x7e,0x39,0xc1,0x13,0x65,0x9b,0x5c,0x30,0x15,0xc5,0x0b,0xc7,0x4d,0xa2,0x43,0x69,0xea,0xb6,0x51,0x58,0x38,0x1f,0x4c,0xc0,0xee,0x44,0x2e,0xec,0x4b,0x1b,0xf4,0x72,0xfe,0xe3,0x70,0xe1,0x33,0xd0,0x47,0x87,0xed,0x28,0x6e,0x57,0x09,0x0b,0x83,0xb3};
        for (int i=0;i<64;++i) salt[i]=(UInt8)i;
        assert(ValidatePasswordHash("Cabal123",salt,64,expected,64));
        assert(!ValidatePasswordHash("wrong",salt,64,expected,64));
        assert(!ValidatePasswordHash("Cabal123",salt,63,expected,64));
        UInt8 *newSalt=NULL,*hash=NULL; Int32 saltLength=0,hashLength=0;
        assert(CreatePasswordHash("Cabal123",&newSalt,&saltLength,&hash,&hashLength));
        assert(saltLength==64 && hashLength==64);
        assert(ValidatePasswordHash("Cabal123",newSalt,saltLength,hash,hashLength));
        free(newSalt); free(hash);
    } else if (strcmp(argv[1],"config")==0) {
        char path[128]; snprintf(path,sizeof(path),"config-fixture-%ld.ini",(long)getpid());
        FILE *stream=fopen(path,"w"); assert(stream);
        fputs("[World]\r\nHost = \"127.0.0.1\"\r\nCount = 17\r\n",stream); fclose(stream);
        char value[64]; UInt32 count=0;
        ReadConfigString(path,"world.host","missing",value,sizeof(value));
        assert(strcmp(value,"127.0.0.1")==0);
        ReadConfigUInt32(path,"World.Count","0",&count); assert(count==17);
        ReadConfigString(path,"World.Missing","\"Data\"",value,sizeof(value));
        assert(strcmp(value,"Data")==0);
        remove(path);
    } else {
        char path[128]; snprintf(path,sizeof(path),"file-fixture-%ld.bin",(long)getpid());
        FileRef file=FileCreate(path); assert(file);
        assert(FileWrite(file,(UInt8 *)"abc",3,false));
        assert(FileWrite(file,(UInt8 *)"de",2,true)); FileClose(file);
        file=FileOpen(path); assert(file); UInt8 *buffer=NULL; Int32 length=0;
        assert(FileRead(file,&buffer,&length)); assert(length==5 && memcmp(buffer,"abcde",5)==0 && buffer[5]==0);
        free(buffer); FileClose(file); assert(FileExists(path)); remove(path);
        char combined[MAX_PATH]; PathCombine("/tmp/with spaces","file.dat",combined);
        assert(strcmp(combined,"/tmp/with spaces/file.dat")==0);
        Timestamp before=GetMonotonicMilliseconds(); usleep(2000); assert(GetMonotonicMilliseconds()>=before);
        assert(strcmp(UInt32ToStringNoAlloc(UINT32_MAX),"4294967295")==0);
        assert(strcmp(Int32ToStringNoAlloc(INT32_MIN),"-2147483648")==0);
    }
    return 0;
}

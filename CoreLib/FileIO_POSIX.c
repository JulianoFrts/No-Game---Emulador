#include "FileIO.h"
#include "Diagnostic.h"
#ifndef _WIN32
static Char kPathBuffer[MAX_PATH];
FileRef FileOpen(CString path) { return fopen(path, "rb"); }
FileRef FileCreate(CString path) { return fopen(path, "w+b"); }
Void FileClose(FileRef file) { if (file) fclose((FILE *)file); }
Bool FileRead(FileRef file, UInt8 **destination, Int32 *length) {
    *destination = NULL; *length = 0;
    FILE *stream = file;
    if (!stream || fseek(stream, 0, SEEK_END) != 0) return false;
    long size = ftell(stream);
    if (size < 0 || size > INT32_MAX || fseek(stream, 0, SEEK_SET) != 0) return false;
    UInt8 *buffer = malloc((size_t)size + 1);
    if (!buffer) return false;
    if (fread(buffer, 1, (size_t)size, stream) != (size_t)size) { free(buffer); return false; }
    buffer[size] = 0; *destination = buffer; *length = (Int32)size;
    return true;
}
Bool FileWrite(FileRef file, UInt8 *source, Int32 length, Bool append) {
    if (!file || length < 0 || (!source && length)) return false;
    FILE *stream = file;
    if (fseek(stream, 0, append ? SEEK_END : SEEK_SET) != 0) return false;
    return fwrite(source, 1, (size_t)length, stream) == (size_t)length && fflush(stream) == 0;
}
Bool FileExists(CString path) { struct stat info; return path && stat(path, &info) == 0; }
Void PathCombine(CString directory, CString file, CString result) {
    assert(directory && file && result);
    Char combined[MAX_PATH]; size_t size = strlen(directory);
    int count = snprintf(combined, sizeof(combined), "%s%s%s", directory, size && directory[size-1] != '/' ? "/" : "", file);
    if (count < 0 || count >= sizeof(combined)) FatalError("Path exceeds configured capacity");
    memcpy(result, combined, (size_t)count+1);
}
CString PathCombineNoAlloc(CString directory, CString file) { PathCombine(directory, file, kPathBuffer); return kPathBuffer; }
Void PathAppend(CString path, CString extension) {
    size_t size = strlen(path), added = strlen(extension);
    if (size + added >= MAX_PATH) FatalError("Path exceeds configured capacity");
    memcpy(path + size, extension, added+1);
}
CString PathGetFileName(CString path) { CString name = strrchr(path, '/'); return name ? name+1 : path; }
#endif

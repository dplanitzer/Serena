//
//  stdio.h
//  libc
//
//  Created by Dietmar Planitzer on 8/23/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
//

#ifndef _STDIO_H
#define _STDIO_H 1

#if ___STDC_HOSTED__ != 1
#error "not supported in freestanding mode"
#endif

#include <_cmndef.h>
#include <_mbstate.h>
#include <_null.h>
#ifdef _POSIX_SOURCE
#include <_off.h>
#include <_ssize.h>
#endif
#include <_size.h>
#include <_va_list.h>
#include <kpi/_seek.h>

__CPP_BEGIN

#define EOF (-1)
#define FOPEN_MAX 16
#define FILENAME_MAX 1024  // must match PATH_MAX in kpi/syslimits.h
#define BUFSIZ  1024

#ifdef _POSIX_SOURCE
#define P_tmpdir "/tmp"
#endif
#define L_tmpnam 256
#define TMP_MAX 0x7ffffffe

#define _IONBF  0
#define _IOLBF  1
#define _IOFBF  2


typedef struct fpos_t {
    long long   offset;
    __mbstate_t mbstate;
} fpos_t;


// FILE is opaque. Its definition is private to libc
typedef struct __FILE FILE;


extern FILE* _Nonnull _Stdin;
extern FILE* _Nonnull _Stdout;
extern FILE* _Nonnull _Stderr;
#define stdin _Stdin
#define stdout _Stdout
#define stderr _Stderr


extern FILE * _Nullable fopen(const char * _Nonnull _Restrict filename, const char * _Nonnull _Restrict mode);
extern FILE * _Nullable freopen(const char * _Nullable _Restrict filename, const char * _Nonnull _Restrict mode, FILE * _Nonnull _Restrict s);

#ifdef _POSIX_SOURCE
extern FILE * _Nullable fdopen(int fd, const char * _Nonnull mode);
#endif

extern int fclose(FILE * _Nonnull s);

#ifdef _POSIX_SOURCE
extern int fileno(FILE * _Nonnull s);
#endif

extern void setbuf(FILE * _Nonnull _Restrict s, char * _Nullable _Restrict buffer);
extern int setvbuf(FILE * _Nonnull _Restrict s, char * _Nullable _Restrict buffer, int mode, size_t size);

extern void clearerr(FILE * _Nonnull s);
extern int feof(FILE * _Nonnull s);
extern int ferror(FILE * _Nonnull s);

extern long ftell(FILE * _Nonnull s);
extern int fseek(FILE * _Nonnull s, long offset, int whence);

#ifdef _POSIX_SOURCE
extern off_t ftello(FILE * _Nonnull s);
extern int fseeko(FILE * _Nonnull s, off_t offset, int whence);
#endif

extern int fgetpos(FILE * _Nonnull _Restrict s, fpos_t * _Nonnull _Restrict pos);
extern int fsetpos(FILE * _Nonnull s, const fpos_t * _Nonnull pos);

extern void rewind(FILE * _Nonnull s);

#ifdef _POSIX_SOURCE
extern ssize_t getline(char * _Nullable * _Nonnull _Restrict line, size_t * _Nonnull _Restrict n, FILE * _Nonnull _Restrict s);
extern ssize_t getdelim(char * _Nullable * _Nonnull _Restrict line, size_t * _Nonnull _Restrict n, int delimiter, FILE * _Nonnull _Restrict s);
#endif

extern int fgetc(FILE * _Nonnull s);
extern int getc(FILE * _Nonnull s);
#define getc(s) fgetc(s)

extern char * _Nullable fgets(char * _Nonnull _Restrict str, int count, FILE * _Nonnull _Restrict s);

extern int fputc(int ch, FILE * _Nonnull s);
extern int putc(int ch, FILE * _Nonnull s);
#define putc(ch, s) fputc(ch, s)

extern int fputs(const char * _Nonnull _Restrict str, FILE * _Nonnull _Restrict s);
extern int ungetc(int ch, FILE * _Nonnull s); // supports one character push back

extern size_t fread(void * _Nonnull _Restrict buffer, size_t size, size_t count, FILE * _Nonnull _Restrict s);
extern size_t fwrite(const void * _Nonnull _Restrict buffer, size_t size, size_t count, FILE * _Nonnull _Restrict s);

extern int fflush(FILE * _Nullable s);

extern int getchar(void);
// Deprecated: gets() can not know the size of 'str' and so it overflows 'str' if
// the input line is too long. C11 removed it. Use fgets(str, size, stdin) instead.
extern char * _Nullable gets(char * _Nonnull str);

extern int putchar(int ch);
extern int puts(const char * _Nonnull str);


// Integer and IEEE FP versions of printf()
extern int printf(const char * _Nonnull _Restrict format, ...);
extern int vprintf(const char * _Nonnull _Restrict format, __va_list ap);

extern int fprintf(FILE * _Nonnull _Restrict s, const char * _Nonnull _Restrict format, ...);
extern int vfprintf(FILE * _Nonnull _Restrict s, const char * _Nonnull _Restrict format, __va_list ap);

extern int sprintf(char * _Nonnull _Restrict buffer, const char * _Nonnull _Restrict format, ...);
extern int vsprintf(char * _Nonnull _Restrict buffer, const char * _Nonnull _Restrict format, __va_list ap);

extern int snprintf(char * _Nullable _Restrict buffer, size_t bufsiz, const char * _Nonnull _Restrict format, ...);
extern int vsnprintf(char * _Nullable _Restrict buffer, size_t bufsiz, const char * _Nonnull _Restrict format, __va_list ap);

#ifdef _POSIX_SOURCE
// POSIX.1-2024
extern int asprintf(char * _Nullable * _Nonnull str_ptr, const char * _Nonnull _Restrict format, ...);
extern int vasprintf(char * _Nullable * _Nonnull str_ptr, const char * _Nonnull _Restrict format, __va_list ap);
#endif

#ifdef __VBCC__
extern int __v0printf(const char * _Nonnull _Restrict format, ...);
extern int __v2printf(const char * _Nonnull _Restrict format, ...);
#pragma printflike printf

extern int __v0fprintf(FILE * _Nonnull _Restrict s, const char * _Nonnull _Restrict format, ...);
extern int __v2fprintf(FILE * _Nonnull _Restrict s, const char * _Nonnull _Restrict format, ...);
#pragma printflike fprintf

extern int __v2sprintf(char * _Nonnull _Restrict buffer, const char * _Nonnull _Restrict format, ...);
#pragma printflike sprintf

extern int __v2snprintf(char * _Nullable _Restrict buffer, size_t bufsiz, const char * _Nonnull _Restrict format, ...);
#pragma printflike snprintf

#ifdef _POSIX_SOURCE
extern int __v2asprintf(char * _Nullable * _Nonnull str_ptr, const char * _Nonnull _Restrict format, ...);
#pragma printflike asprintf
#endif
#endif


extern int scanf(const char * _Nonnull _Restrict format, ...);
extern int vscanf(const char * _Nonnull _Restrict format, __va_list ap);

extern int fscanf(FILE * _Nonnull _Restrict s, const char * _Nonnull _Restrict format, ...);
extern int vfscanf(FILE * _Nonnull _Restrict s, const char * _Nonnull _Restrict format, __va_list ap);

extern int sscanf(const char * _Nonnull _Restrict buffer, const char * _Nonnull _Restrict format, ...);
extern int vsscanf(const char * _Nonnull _Restrict buffer, const char * _Nonnull _Restrict format, __va_list ap);

#ifdef __VBCC__
extern int __v2scanf(const char * _Nonnull _Restrict format, ...);
#pragma scanflike scanf

extern int __v2fscanf(FILE * _Nonnull _Restrict s, const char * _Nonnull _Restrict format, ...);
#pragma scanflike fscanf

extern int __v2sscanf(const char * _Nonnull _Restrict buffer, const char * _Nonnull _Restrict format, ...);
#pragma scanflike sscanf
#endif


extern void perror(const char * _Nullable str);

extern int remove(const char* _Nonnull path);
extern int rename(const char* _Nonnull oldpath, const char* _Nonnull newpath);

extern char * _Nullable tmpnam(char * _Nullable filename);

extern FILE * _Nullable tmpfile(void);

__CPP_END

#endif /* _STDIO_H */

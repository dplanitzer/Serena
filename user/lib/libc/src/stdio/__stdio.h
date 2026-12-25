// SPDX-License-Identifier: MIT
//
// Copyright (c) 2023 Dietmar Planitzer
//

#ifndef __STDIO_H
#define __STDIO_H 1

#include <stdio.h>
#include <ext/stdio.h>
#include <_wchar.h>
#include <stdbool.h>
#include <stdint.h>
#include <errno.h>
#include <__stdlib.h>
#include <ext/queue.h>
#include <serena/mtx.h>


__CPP_BEGIN

// The definition of FILE. stdio.h only declares it (FILE is opaque outside of
// libc)
struct __FILE {
    deque_node_t                qe;
    FILE_Callbacks              cb;
    void* _Nullable             context;
    mtx_t                       lock;
    unsigned char* _Nullable    buffer;
    ssize_t                     bufferCapacity;
    ssize_t                     bufferCount;
    ssize_t                     bufferIndex;    // Index of next character to return from the buffer
    char                        ugb;            // pushed back byte (byte oriented streams)
    signed char                 ugbCount;
    signed char                 wugbCount;
    char                        reserved;
    unsigned int                wugb;           // pushed back wide character (wide oriented streams)
    __mbstate_t                 mbstate;
    // Not a bit field because these are used by every single stream operation and
    // accessing a bit field takes many more instructions than accessing a byte
    struct FILE_Flags {
        uint8_t mode;                   // __kStreamMode_Read, __kStreamMode_Write and __kStreamMode_Append only
        uint8_t direction;
        uint8_t orientation;
        uint8_t bufferMode;
        uint8_t bufferOwned;            // 1 -> buffer owned by stream; 0 -> buffer owned by user
        uint8_t hasError;
        uint8_t hasEof;
        uint8_t shouldFreeOnClose;
        uint8_t isUnlocked;             // 1 -> stream operations don't lock the stream (mode 'u')
    }                           flags;
};


typedef uint32_t __FILE_Mode;

enum {
    __kStreamMode_Read      = 0x01,     // Allow reading
    __kStreamMode_Write     = 0x02,     // Allow writing
    __kStreamMode_Append    = 0x04,     // Append to the file
    __kStreamMode_Exclusive = 0x08,     // Fail if file already exists instead of creating it
    __kStreamMode_Truncate  = 0x10,     // Truncate the file to 0 on open
    __kStreamMode_Create    = 0x20,     // Create the file if it doesn't exist
    __kStreamMode_Binary    =  0x0,     // Indicates that the data in the stream should be treated as binary (always active on Serena OS)
    __kStreamMode_Text      = 0x40,     // Indicates that the data in the stream should be treated as text

    // Internal flags
    __kStreamMode_FreeOnClose   = 0x1000,   // Call free() on the FILE object when closing with fclose()
    __kStreamMode_Reinit        = 0x2000,   // Re-initialize the provided stream object instead of initializing it from scratch
    __kStreamMode_NoLocking     = 0x4000,   // Stream operations will not lock the FILE object (thus the stream is not concurrency safe)
};

enum {
    __kStreamDirection_Unknown = 0,
    __kStreamDirection_In,
    __kStreamDirection_Out
};

enum {
    __kStreamOrientation_Unknown = 0,
    __kStreamOrientation_Byte,
    __kStreamOrientation_Wide
};


// FILE and subclassing:
// FILE is the abstract base class of all stream classes. A caveat that subclassers
// have to deal with is that freopen() exists. Freopen() must be able to convert
// any instance of a FILE subclass in place into a FD_File subclass.
// Consequently every subclass of FILE must allocate enough space to hold an
// FD_File even if the subclass itself is smaller.
// This macro here should be used to malloc() the correct amount of space for a
// FILE subclass. It ensures that there is always enough space to convert the
// allocated instance into an FD_File.
// If you use a __fopen_xxx_init() function then you should always pass a pointer
// to a structure which is typed as the subclass that you want to initialize and
// you should never call freopen() on an instance that was created with an init()
// call. Note that there's no problem as long as you never call freopen() on a
// FILE subclass instance. 
#define SIZE_OF_FILE_SUBCLASS(__type) \
((sizeof(__type) > sizeof(__FD_FILE)) ? sizeof(__type) : sizeof(__FD_FILE))


typedef struct __FD_FILE_Vars {
    int fd;
} __FD_FILE_Vars;

typedef struct __FD_FILE {
    FILE            super;
    __FD_FILE_Vars  v;
} __FD_FILE;


typedef struct __Memory_FILE_Vars {
    char* _Nullable store;
    size_t          currentCapacity;        // current capacity of the backing store
    size_t          maximumCapacity;        // maximum permissible backing store capacity
    size_t          eofPosition;            // may be > currentCapacity: the range [currentCapacity, eofPosition) is the zero-fill gap
    size_t          currentPosition;        // is kept in the range 0...eofPosition
    struct {
        unsigned int freeOnClose:1;
        unsigned int append:1;              // all writes go to the end of the file
    }               flags;
} __Memory_FILE_Vars;

typedef struct __Memory_FILE {
    FILE                super;
    __Memory_FILE_Vars  v;
} __Memory_FILE;


typedef int (*__file_func_t)(FILE* _Nonnull s);


extern const FILE_Callbacks __FILE_fd_callbacks;
extern const FILE_Callbacks __FILE_null_callbacks;
extern deque_t  __gOpenFiles;
extern mtx_t    __gOpenFilesLock;

#define __init_open_files_lock() \
mtx_init(&__gOpenFilesLock, mtx_plain)

#define __open_files_lock() \
mtx_lock(&__gOpenFilesLock)

#define __open_files_unlock() \
mtx_unlock(&__gOpenFilesLock)


extern int __fopen_parse_mode(const char* _Nonnull _Restrict mode, __FILE_Mode* _Nonnull _Restrict pOutMode);

extern int __fopen_init(FILE* _Nonnull _Restrict self, void* _Nullable context, const FILE_Callbacks* _Nonnull _Restrict callbacks, __FILE_Mode sm);
extern int __fdopen_init(__FD_FILE* _Nonnull self, int ioc, __FILE_Mode sm);
extern int __fopen_filename_init(__FD_FILE* _Nonnull _Restrict self, const char * _Nonnull _Restrict filename, __FILE_Mode sm);
extern int __fopen_memory_init(__Memory_FILE* _Nonnull _Restrict self, FILE_Memory * _Nonnull _Restrict mem, __FILE_Mode sm);
extern int __fopen_null_init(FILE* _Nonnull self, __FILE_Mode sm);

extern FILE * _Nullable __fopen_null(const char* mode);


// Adds 's' to the list of open streams if it isn't in the list already
extern void __freg_file(FILE* _Nonnull s);

// Removes 's' from the list of open streams. Returns false if 's' isn't in the
// list. 's' is not dereferenced in this case.
extern bool __fdreg_file(FILE* _Nonnull s);
extern int __iterate_open_files(__file_func_t _Nonnull f);
extern int __filemem(FILE * _Nonnull _Restrict s, FILE_MemoryQuery * _Nonnull _Restrict query);


extern ssize_t __fd_read(__FD_FILE_Vars* _Nonnull self, void* buf, ssize_t nbytes);
extern ssize_t __mem_read(__Memory_FILE_Vars* _Nonnull mp, void* pBuffer, ssize_t nBytesToRead);


// An unlocked stream must only be used by one vcpu at a time. 'isUnlocked' never
// changes while the stream is open. So a lock is always paired with an unlock.
#define __flock(__self) \
do { \
    if (!(__self)->flags.isUnlocked) { \
        mtx_lock(&(__self)->lock); \
    } \
} while(0)

#define __funlock(__self) \
do { \
    if (!(__self)->flags.isUnlocked) { \
        mtx_unlock(&(__self)->lock); \
    } \
} while(0)


// Wide oriented streams. Using a byte function on a wide oriented stream and
// vice versa is an error (C99 7.19.2p4)
#define __fensure_wide_oriented(__self) \
if ((__self)->flags.orientation == __kStreamOrientation_Byte) { \
    (__self)->flags.hasError = 1; \
    goto catch; \
} \
(__self)->flags.orientation = __kStreamOrientation_Wide;

#define __fensure_byte_oriented(__self) \
if ((__self)->flags.orientation == __kStreamOrientation_Wide) { \
    (__self)->flags.hasError = 1; \
    goto catch; \
} \
(__self)->flags.orientation = __kStreamOrientation_Byte;

// Switching away from the output direction writes the buffered data. A failure
// to do so is an I/O error and sets the error indicator.
#define __fensure_direction(__self, dir) \
if ((__self)->flags.direction != (dir)) { \
    if (__fsetdir(__self, dir) == EOF) { \
        (__self)->flags.hasError = 1; \
        goto catch; \
    } \
}

#define __fensure_writeable(__self) \
if (((__self)->flags.mode & __kStreamMode_Write) == 0) { \
    (__self)->flags.hasError = 1; \
    goto catch; \
}

#define __fensure_readable(__self) \
if (((__self)->flags.mode & __kStreamMode_Read) == 0) { \
    (__self)->flags.hasError = 1; \
    goto catch; \
}

// Read functions return right away if the end-of-file indicator is set (C11
// 7.21.7.1). The error indicator is sticky but it doesn't stop read or write
// functions from trying their operation.
#define __fensure_no_eof(__self) \
if ((__self)->flags.hasEof) { \
    goto catch; \
}

#define __fensure_seekable(__self) \
if ((__self)->cb.seek == NULL) { \
    errno = ESPIPE; \
    goto catch; \
}


#define __fdiscard_ugb(__self) \
(__self)->ugbCount = 0; \
(__self)->wugbCount = 0

#define __fdiscard_buf(__self) \
(__self)->bufferCount = 0; \
(__self)->bufferIndex = 0

// Wide characters. The stream data is UTF-8. Results:
// 1: success; 0: EOF before the first byte of a character; -1: I/O error;
// -2: encoding error (invalid UTF-8 or EOF in the middle of a character, wide
// character that isn't a valid code point). errno is EILSEQ then.
// Don't set the stream indicators.
#define __FWC_EOF       0
#define __FWC_IOERR     (-1)
#define __FWC_ENCERR    (-2)
extern int __fgetwc(FILE * _Nonnull _Restrict s, unsigned int * _Nonnull _Restrict pwc);
extern int __fputwc(unsigned int wc, FILE * _Nonnull s);

// Converts the wide format string of a wprintf/wscanf function to UTF-8
extern char * _Nullable __wfmt_to_mb(const wchar_t * _Nonnull wfmt, char * _Nonnull buf, size_t bufsize);
extern void __wfmt_free(char * _Nullable mbfmt, char * _Nonnull buf);

// Returns the pushed back character. Expects that 's' ugbCount > 0
extern int __fget_ugb(char* _Nonnull _Restrict pch, FILE * _Nonnull _Restrict s);
extern int __ungetc(int ch, FILE * _Nonnull s);

extern ssize_t __fwrite(FILE * _Nonnull _Restrict s, const void * _Restrict buffer, ssize_t nbytes);
extern int __fwrite_all(FILE * _Nonnull _Restrict s, const void * _Restrict buffer, size_t nbytes);
extern ssize_t __fgetc(char* _Nonnull _Restrict pch, FILE * _Nonnull _Restrict sm);
extern ssize_t __fputc(char ch, FILE * _Nonnull s);
extern off_t __fgetlogicalpos(FILE * _Nonnull s);
extern int __fseeko(FILE * _Nonnull s, off_t offset, int whence);
extern int __fsetdir(FILE * _Nonnull s, int dir);
extern void __fdiscard(FILE * _Nonnull s);
extern ssize_t __ffill(FILE * _Nonnull s);
extern int __fflush(FILE* _Nonnull s);
extern int __setvbuf(FILE * _Restrict s, char * _Restrict buffer, int mode, size_t size);
extern int __fclose(FILE* _Nonnull s);

extern char * _Nullable __tmpnam_r(char * _Nullable _Restrict filename, int* _Nullable _Restrict pOutFd);

__CPP_END

#endif /* __STDIO_H */

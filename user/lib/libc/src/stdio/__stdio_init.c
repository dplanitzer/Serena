//
//  __stdio_init.c
//  libc
//
//  Created by Dietmar Planitzer on 8/23/23.
//  Copyright © 2023 Dietmar Planitzer. All rights reserved.
//

#include "__stdio.h"
#include <stdlib.h>
#include <__stdlib.h>
#include <serena/file.h>

static __FD_FILE _StdinObj;
static __FD_FILE _StdoutObj;
static __FD_FILE _StderrObj;

FILE* _Stdin;
FILE* _Stdout;
FILE* _Stderr;

deque_t __gOpenFiles;
mtx_t   __gOpenFilesLock;


// Called by exit() after the atexit() handlers. It is not registered with
// atexit() so that all ATEXIT_MAX slots are available to the program.
void __stdio_exit(void)
{
    // Flush with the stream locks held in case another vcpu is still writing
    (void) fflush(NULL);
    // All open I/O channels will be automatically closed by the kernel when the
    // process terminates.
}


void __stdio_init(void)
{
    int ftype;
    int bufmod;
    size_t bufsiz;

    __init_open_files_lock();
    __gOpenFiles = DEQUE_INIT;
    
    _Stdin = (FILE*)&_StdinObj;
    _Stdout = (FILE*)&_StdoutObj;
    _Stderr = (FILE*)&_StderrObj;

    ftype = fd_type(FD_STDIN);
    if (ftype > FD_TYPE_INVALID) {
        __fdopen_init(&_StdinObj, FD_STDIN, __kStreamMode_Read);

        if (ftype == FD_TYPE_TERMINAL) {
            bufmod = _IOLBF;
            bufsiz = 256;
        }
        else {
            bufmod = _IOFBF;
            bufsiz = BUFSIZ;
        }

        __setvbuf(_Stdin, NULL, bufmod, bufsiz);
    }
    else {
        __fopen_null_init(_Stdin, __kStreamMode_Read);
    }

    ftype = fd_type(FD_STDOUT);
    if (ftype > FD_TYPE_INVALID) {
        __fdopen_init(&_StdoutObj, FD_STDOUT, __kStreamMode_Write);

        if (ftype == FD_TYPE_TERMINAL) {
            bufmod = _IOLBF;
            bufsiz = 256;
        }
        else {
            bufmod = _IOFBF;
            bufsiz = BUFSIZ;
        }

        __setvbuf(_Stdout, NULL, bufmod, bufsiz);
    }
    else {
        __fopen_null_init(_Stdout, __kStreamMode_Write);
    }

    if (fd_type(FD_STDERR) > FD_TYPE_INVALID) {
        __fdopen_init(&_StderrObj, FD_STDERR, __kStreamMode_Write);
    }
    else {
        __fopen_null_init(_Stderr, __kStreamMode_Write);
    }


    // Register the standard streams so that fflush(NULL) and exit() flush them
    // and fclose() recognizes them as open streams
    __freg_file(_Stdin);
    __freg_file(_Stdout);
    __freg_file(_Stderr);

}

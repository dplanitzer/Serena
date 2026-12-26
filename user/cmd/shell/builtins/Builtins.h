// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#ifndef Builtins_h
#define Builtins_h

#include <_cmndef.h>

struct Interpreter;

//
// Input:
// - serialized arguments
// - serialized environment variables
//
// Output:
// - one value on the op-stack (corresponding to a captured stdout)
// - status
//

extern int cmd_cd(struct Interpreter* _Nonnull ip, int argc, char** argv, char** envp);
extern int cmd_cls(struct Interpreter* _Nonnull ip, int argc, char** argv, char** envp);
extern int cmd_echo(struct Interpreter* _Nonnull ip, int argc, char** argv, char** envp);
extern int cmd_exists(InterpreterRef _Nonnull ip, int argc, char** argv, char** envp);
extern int cmd_exit(struct Interpreter* _Nonnull ip, int argc, char** argv, char** envp);
extern int cmd_file(struct Interpreter* _Nonnull ip, int argc, char** argv, char** envp);
extern int cmd_history(struct Interpreter* _Nonnull ip, int argc, char** argv, char** envp);
extern int cmd_id(struct Interpreter* _Nonnull ip, int argc, char** argv, char** envp);
extern int cmd_input(struct Interpreter* _Nonnull ip, int argc, char** argv, char** envp);
extern int cmd_list(InterpreterRef _Nonnull ip, int argc, char** argv, char** envp);
extern int cmd_load(InterpreterRef _Nonnull ip, int argc, char** argv, char** envp);
extern int cmd_logout(struct Interpreter* _Nonnull ip, int argc, char** argv, char** envp);
extern int cmd_popcd(struct Interpreter* _Nonnull ip, int argc, char** argv, char** envp);
extern int cmd_proc(struct Interpreter* _Nonnull ip, int argc, char** argv, char** envp);
extern int cmd_pushcd(struct Interpreter* _Nonnull ip, int argc, char** argv, char** envp);
extern int cmd_pwd(struct Interpreter* _Nonnull ip, int argc, char** argv, char** envp);
extern int cmd_save(struct Interpreter* _Nonnull ip, int argc, char** argv, char** envp);
extern int cmd_shutdown(InterpreterRef _Nonnull ip, int argc, char** argv, char** envp);
extern int cmd_uptime(struct Interpreter* _Nonnull ip, int argc, char** argv, char** envp);
extern int cmd_vars(struct Interpreter* _Nonnull ip, int argc, char** argv, char** envp);
extern int cmd_wait(struct Interpreter* _Nonnull ip, int argc, char** argv, char** envp);

#endif  /* Builtins_h */

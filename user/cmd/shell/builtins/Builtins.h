// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#ifndef Builtins_h
#define Builtins_h

#include <_cmndef.h>

struct Frame;
struct VM;

//
// Input:
// - arguments in the frame
//
// Output:
// - result and exit status in the frame
// - returns an error if the script can not go on and 0 otherwise
//

extern int cmd_cd(struct VM* _Nonnull vm, struct Frame* _Nonnull f);
extern int cmd_cls(struct VM* _Nonnull vm, struct Frame* _Nonnull f);
extern int cmd_count(struct VM* _Nonnull vm, struct Frame* _Nonnull f);
extern int cmd_echo(struct VM* _Nonnull vm, struct Frame* _Nonnull f);
extern int cmd_excom(struct VM* _Nonnull vm, struct Frame* _Nonnull f);
extern int cmd_exists(struct VM* _Nonnull vm, struct Frame* _Nonnull f);
extern int cmd_exit(struct VM* _Nonnull vm, struct Frame* _Nonnull f);
extern int cmd_file(struct VM* _Nonnull vm, struct Frame* _Nonnull f);
extern int cmd_first(struct VM* _Nonnull vm, struct Frame* _Nonnull f);
extern int cmd_glob(struct VM* _Nonnull vm, struct Frame* _Nonnull f);
extern int cmd_history(struct VM* _Nonnull vm, struct Frame* _Nonnull f);
extern int cmd_id(struct VM* _Nonnull vm, struct Frame* _Nonnull f);
extern int cmd_input(struct VM* _Nonnull vm, struct Frame* _Nonnull f);
extern int cmd_job(struct VM* _Nonnull vm, struct Frame* _Nonnull f);
extern int cmd_json(struct VM* _Nonnull vm, struct Frame* _Nonnull f);
extern int cmd_lines(struct VM* _Nonnull vm, struct Frame* _Nonnull f);
extern int cmd_list(struct VM* _Nonnull vm, struct Frame* _Nonnull f);
extern int cmd_load(struct VM* _Nonnull vm, struct Frame* _Nonnull f);
extern int cmd_logout(struct VM* _Nonnull vm, struct Frame* _Nonnull f);
extern int cmd_popcd(struct VM* _Nonnull vm, struct Frame* _Nonnull f);
extern int cmd_proc(struct VM* _Nonnull vm, struct Frame* _Nonnull f);
extern int cmd_pushcd(struct VM* _Nonnull vm, struct Frame* _Nonnull f);
extern int cmd_pwd(struct VM* _Nonnull vm, struct Frame* _Nonnull f);
extern int cmd_save(struct VM* _Nonnull vm, struct Frame* _Nonnull f);
extern int cmd_shutdown(struct VM* _Nonnull vm, struct Frame* _Nonnull f);
extern int cmd_uptime(struct VM* _Nonnull vm, struct Frame* _Nonnull f);
extern int cmd_vars(struct VM* _Nonnull vm, struct Frame* _Nonnull f);
extern int cmd_wait(struct VM* _Nonnull vm, struct Frame* _Nonnull f);

#endif  /* Builtins_h */

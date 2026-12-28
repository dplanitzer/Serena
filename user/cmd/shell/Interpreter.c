// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "Interpreter.h"
#include "Errors.h"
#include "Foreground.h"
#include "Utilities.h"
#include "builtins/Builtins.h"
#include <assert.h>
#include <flowterm.h>
#include <limits.h>
#include <stdbool.h>
#include <string.h>
#include <ext/stdlib.h>
#include <ext/stdio.h>
#include <serena/exception.h>
#include <serena/proc_event.h>
#include <serena/proc_waitchild.h>
#include <serena/proc_spawn.h>

//
// Notes:
//
// - Errors:
//   An interpreter function returns an error to its caller when it detects some
//   problem that stops it from being able to continue. It may leave the op-stack
//   in an undetermined state in this case. Errors are propagated up the call
//   chain to the next closest try-catch construct. The try-catch will clean up
//   the op-stack by dropping everything that was pushed onto the stack since the
//   try-catch invocation and it then continues with the catch block. Errors
//   propagate all the way up to the interpreter entry point if there's no try-
//   catch that wants to catch the error. The interpreter entry point drops
//   everything from the op-stack. Note that once we detect an error, that we do
//   not want to continue executing any more code because we do not want to
//   trigger unexpected side-effects, i.e. by executing an external command that
//   we should not execute because the invocation is lexically after the point
//   at which we've detected the error.
//
// - Expressions:
//   Every expression is expected to leave a single result value on the op-stack.
//   This value will be consumed by the parent expression. The value of a top-level
//   expression is printed to the console if the value is not Void.
//

static void Interpreter_DeclareInternalCommands(InterpreterRef _Nonnull self);
static void Interpreter_DeclareEnvironmentVariables(InterpreterRef _Nonnull self);
static int Interpreter_CompoundString(InterpreterRef _Nonnull self, CompoundString* _Nonnull str);
static int Interpreter_ArithmeticExpression(InterpreterRef _Nonnull self, Arithmetic* _Nonnull expr);
static inline int Interpreter_Block(InterpreterRef _Nonnull self, Block* _Nonnull block);


////////////////////////////////////////////////////////////////////////////////

InterpreterRef _Nonnull Interpreter_Create(rl_t _Nonnull lineReader, bool isLoginShell)
{
    InterpreterRef self = calloc(1, sizeof(Interpreter));
    
    self->allocator = StackAllocator_Create(1024, 8192);
    self->lineReader = lineReader;
    self->isLoginShell = isLoginShell;

    self->nameTable = NameTable_Create();
    Interpreter_DeclareInternalCommands(self);
    
    self->opStack = OpStack_Create();

    self->runStack = RunStack_Create();
    Interpreter_DeclareEnvironmentVariables(self);
    
    self->environCache = EnvironCache_Create(self->runStack);

    return self;
}

void Interpreter_Destroy(InterpreterRef _Nullable self)
{
    if (self) {
        while (self->cachedArgumentVectors) {
            ArgumentVector* av = self->cachedArgumentVectors;

            self->cachedArgumentVectors = av->next;
            ArgumentVector_Destroy(av);
        }

        EnvironCache_Destroy(self->environCache);
        self->environCache = NULL;

        RunStack_Destroy(self->runStack);
        self->runStack = NULL;

        OpStack_Destroy(self->opStack);
        self->opStack = NULL;
        
        NameTable_Destroy(self->nameTable);
        self->nameTable = NULL;

        StackAllocator_Destroy(self->allocator);
        self->allocator = NULL;

        CDEntry* cde = self->cdStackTos;
        while (cde) {
            CDEntry* pe = cde->prev;

            free(cde->path);
            free(cde);
            cde = pe;
        }

        self->lineReader = NULL;
        free(self);
    }
}

int Interpreter_IterateVariables(InterpreterRef _Nonnull self, RunStackIterator _Nonnull cb, void* _Nullable context)
{
    return RunStack_Iterate(self->runStack, cb, context);
}

// Returns the number of entries that currently exist in the history.
int Interpreter_GetHistoryCount(InterpreterRef _Nonnull self)
{
    return (self->lineReader) ? rl_history_count(self->lineReader) : 0;
}

// Returns a reference to the history entry at the given index. Entries are
// ordered ascending from oldest to newest.
const char* _Nonnull Interpreter_GetHistoryAt(InterpreterRef _Nonnull self, int idx)
{
    return (self->lineReader) ? rl_history_at(self->lineReader, idx) : "";
}


static void Interpreter_DeclareInternalCommands(InterpreterRef _Nonnull self)
{
    NameTable_DeclareName(self->nameTable, "cd", cmd_cd);
    NameTable_DeclareName(self->nameTable, "cls", cmd_cls);
    NameTable_DeclareName(self->nameTable, "echo", cmd_echo);
    NameTable_DeclareName(self->nameTable, "exists", cmd_exists);
    NameTable_DeclareName(self->nameTable, "exit", cmd_exit);
    NameTable_DeclareName(self->nameTable, "file", cmd_file);
    NameTable_DeclareName(self->nameTable, "history", cmd_history);
    NameTable_DeclareName(self->nameTable, "id", cmd_id);
    NameTable_DeclareName(self->nameTable, "input", cmd_input);
    NameTable_DeclareName(self->nameTable, "list", cmd_list);
    NameTable_DeclareName(self->nameTable, "load", cmd_load);
    NameTable_DeclareName(self->nameTable, "logout", cmd_logout);
    NameTable_DeclareName(self->nameTable, "popcd", cmd_popcd);
    NameTable_DeclareName(self->nameTable, "proc", cmd_proc);
    NameTable_DeclareName(self->nameTable, "pushcd", cmd_pushcd);
    NameTable_DeclareName(self->nameTable, "pwd", cmd_pwd);
    NameTable_DeclareName(self->nameTable, "save", cmd_save);
    NameTable_DeclareName(self->nameTable, "shutdown", cmd_shutdown);
    NameTable_DeclareName(self->nameTable, "uptime", cmd_uptime);
    NameTable_DeclareName(self->nameTable, "vars", cmd_vars);
    NameTable_DeclareName(self->nameTable, "wait", cmd_wait);
}

static void Interpreter_DeclareEnvironmentVariables(InterpreterRef _Nonnull self)
{
    int err = 0;
    Value val;
    char** envp = environ;

    while (*envp) {
        char* keyp = *envp;
        char* eqp = strchr(keyp, '=');
        char* valp = (eqp) ? eqp + 1 : NULL;

        if (valp) {
            Value_InitCString(&val, valp, kValueFlag_NoCopy);

            *eqp = '\0';
            err = RunStack_DeclareVariable(self->runStack, kVarModifier_Public | kVarModifier_Mutable, "global", keyp, &val);
            *eqp = '=';
            // We ignore non-fatal errors here and simply drop the erroneous
            // environment variable because we don't want the shell to die over
            // e.g. a simple redefinition...
        }

        envp++;
    }
}

static int Interpreter_PushVariable(InterpreterRef _Nonnull self, VarRef* _Nonnull vref)
{
    Variable* varp = RunStack_GetVariable(self->runStack, vref->scope, vref->name);
    
    if (varp) {
        OpStack_Push(self->opStack, &varp->value);
        return 0;
     }
     else {
        return EUNDEFVAR;
     }
}

static bool Interpreter_ExecuteInternalCommand(InterpreterRef _Nonnull self, int argc, char** argv, char** envp)
{
    Name* np = NameTable_GetName(self->nameTable, argv[0]);

    if (np) {
        np->cb(self, argc, argv, envp);
        return true;
    }

    return false;
}

static bool should_use_search_path(const char* _Nonnull path)
{
    // Series of dots with at least one slash
    while (*path == '.') {
        path++;
    }

    if (*path == '/') {
        return false;
    }

    return true;
}

static int Interpreter_ExecuteExternalCommand(InterpreterRef _Nonnull self, int argc, char** argv, char** envp)
{
    static const char* gSearchPath = "/System/Commands/";

    int err = 0;
    char* cmdPath = NULL;
    const bool needsSearchPath = should_use_search_path(argv[0]);
    const size_t searchPathLen = (needsSearchPath) ? strlen(gSearchPath) : 0;
    
    const size_t cmdPathLen = searchPathLen + strlen(argv[0]);
    if (cmdPathLen > PATH_MAX - 1) {
        err = ENAMETOOLONG;
        goto catch;
    }

    cmdPath = StackAllocator_Alloc(self->allocator, cmdPathLen + 1);
    if (cmdPath == NULL) {
        err = ENOMEM;
        goto catch;
    }
    if (needsSearchPath) {
        strcpy(cmdPath, gSearchPath);
        strcat(cmdPath, argv[0]);
    }
    else {
        strcpy(cmdPath, argv[0]);
    }


    // Spawn the external command
    proc_spawnres_t sres;
    proc_spawnattr_t sa;
    proc_spawnattr_init(&sa);
    proc_spawnattr_setobserved(&sa, true);
    if (Foreground_IsEnabled()) {
        // Ctrl-C should reach the command but not us
        proc_spawnattr_settype(&sa, SPAWN_GROUP_LEADER);
    }

    const int r = proc_spawn(NULL, cmdPath, argv, envp, &sa, NULL, &sres);
    err = (r == 0) ? 0 : errno;
    proc_spawnattr_destroy(&sa);
    if (err != 0) {
        goto catch;
    }


    // Wait for the command to complete its task
    proc_childstate_t ps;
    Foreground_SetCommand(sres.pid);
    err = (proc_waitchild(PROC_STATE_TERMINATED, PROC_CHILD_PID, sres.pid, 0, &ps) == 0) ? 0 : errno;
    Foreground_SetCommand(0);
    if (err != 0) {
        goto catch;
    }

    if (ps.reason != PROC_REASON_EXITED) {
        // The command had no chance to clean up the terminal (colors, cursor,
        // non-blocking input, etc)
        ft_reset();
    }
    if (ps.reason == PROC_REASON_EVENT && (ps.u.event == PROC_EVT_INTERRUPT || ps.u.event == PROC_EVT_QUIT)) {
        err = EINTERRUPTED;
        goto catch;
    }
    if (ps.reason == PROC_REASON_EXCEPTION) {
        if (ps.u.excptno == EXCPT_FORCED_ABORT) {
            fiprintf(stderr, "%s aborted.\n", argv[0]);
        }
        else {
            fiprintf(stderr, "%s crashed: %d\n", argv[0], ps.u.excptno);
        }
    }


    // XXX we always return Void for now (will change once we got value capture support)
    OpStack_PushVoid(self->opStack);

catch:
    return (err == ENOENT) ? ENOCMD : err;
}

static int Interpreter_SerializeValue(InterpreterRef _Nonnull self, const Value* vp)
{
    switch (vp->type) {
        case kValue_String:
            ArgumentVector_AppendBytes(self->argumentVector, Value_GetCharacters(vp), Value_GetLength(vp));
            return 0;

        case kValue_Bool:
        case kValue_Integer:
        case kValue_Void: {
            OpStack_Push(self->opStack, vp);

            Value* vtos = OpStack_GetTos(self->opStack);

            Value_ToString(vtos);
            ArgumentVector_AppendBytes(self->argumentVector, Value_GetCharacters(vtos), Value_GetLength(vtos));
            OpStack_Pop(self->opStack);
            return 0;
        }

        case kValue_Never:
            return ENOVAL;

        default:
            return ENOTIMPL;
    }
}

static int Interpreter_SerializeVariable(InterpreterRef _Nonnull self, const VarRef* vref)
{
    Variable* varp = RunStack_GetVariable(self->runStack, vref->scope, vref->name);

    return (varp) ? Interpreter_SerializeValue(self, &varp->value) : EUNDEFVAR;
}

static int Interpreter_SerializeCompoundString(InterpreterRef _Nonnull self, CompoundString* _Nonnull str)
{
    int err = 0;

    err = Interpreter_CompoundString(self, str);
    if (err == 0) {
        const Value* vp = OpStack_GetTos(self->opStack);
        ArgumentVector_AppendBytes(self->argumentVector, Value_GetCharacters(vp), Value_GetLength(vp));
        OpStack_Pop(self->opStack);
    }

    return err;
}

static int Interpreter_SerializeArithmeticExpression(InterpreterRef _Nonnull self, Arithmetic* _Nonnull expr)
{
    int err = 0;

    err = Interpreter_ArithmeticExpression(self, expr);
    if (err == 0) {
        Value* vp = OpStack_GetTos(self->opStack);

        Value_ToString(vp);
        ArgumentVector_AppendBytes(self->argumentVector, Value_GetCharacters(vp), Value_GetLength(vp));
        OpStack_Pop(self->opStack);
    }
    return err;
}

static int Interpreter_SerializeCommandFragment(InterpreterRef _Nonnull self, Atom* _Nonnull atom)
{
    switch (atom->type) {
        case kAtom_BacktickString:
        case kAtom_SingleQuoteString:
        case kAtom_Identifier:
        case kAtom_Integer:
            ArgumentVector_AppendBytes(self->argumentVector, Atom_GetString(atom), Atom_GetStringLength(atom));
            return 0;

        case kAtom_DoubleBacktickString:
        case kAtom_DoubleQuoteString:
            return Interpreter_SerializeCompoundString(self, atom->u.qstring);

        case kAtom_VariableReference:
            return Interpreter_SerializeVariable(self, atom->u.vref);

        case kAtom_ArithmeticExpression:
            return Interpreter_SerializeArithmeticExpression(self, atom->u.expr);

        default:
            return ENOTIMPL;
    }
}

// Converts the atoms of a command to argument strings. Note that a literal number is
// passed on exactly as it was written. E.g. 'echo 007' prints 007.
static int Interpreter_SerializeCommand(InterpreterRef _Nonnull self, Atom* _Nonnull atoms, bool* _Nonnull pOutIsForcedExternal)
{
    int err = 0;
    Atom* atom = atoms;
    bool isFirstArg = true;

    *pOutIsForcedExternal = false;
    ArgumentVector_Open(self->argumentVector);

    while (atom && err == 0) {
        bool isFirstAtom = true;

        // We always pick up the first atom in an non-whitespace-separated-atom-sequence
        // The 2nd, 3rd, etc we only pick up if they don't have leading whitespace
        while (atom && (!atom->hasLeadingWhitespace || isFirstAtom)) {
            err = Interpreter_SerializeCommandFragment(self, atom);
            if (err != 0) {
                goto catch;
            }

            if (isFirstArg && (atom->type == kAtom_BacktickString || atom->type == kAtom_DoubleBacktickString)) {
                *pOutIsForcedExternal = true;
            }

            atom = atom->next;
            isFirstAtom = false;
        }

        ArgumentVector_EndOfArg(self->argumentVector);
        isFirstArg = false;
    }

    ArgumentVector_Close(self->argumentVector);
    return 0;

catch:
    return err;
}

// Every command gets an argument vector of its own because an argument may contain
// another command. E.g. 'echo a (load b)'. Returns the argument vector of the
// enclosing command, which has to be passed to EndArguments().
static ArgumentVector* _Nullable Interpreter_BeginArguments(InterpreterRef _Nonnull self)
{
    ArgumentVector* outerArgs = self->argumentVector;
    ArgumentVector* args = self->cachedArgumentVectors;

    if (args) {
        self->cachedArgumentVectors = args->next;
        args->next = NULL;
    }
    else {
        args = ArgumentVector_Create();
    }
    self->argumentVector = args;

    return outerArgs;
}

static void Interpreter_EndArguments(InterpreterRef _Nonnull self, ArgumentVector* _Nullable outerArgs)
{
    ArgumentVector* args = self->argumentVector;

    args->next = self->cachedArgumentVectors;
    self->cachedArgumentVectors = args;
    self->argumentVector = outerArgs;
}

static int Interpreter_Command(InterpreterRef _Nonnull self, CommandArithmetic* _Nonnull cmd)
{
    int err = 0;
    bool isForcedExternal;
    ArgumentVector* outerArgs = Interpreter_BeginArguments(self);

    // Create the command argument vector by converting all atoms in the command
    // expression into argument strings.
    err = Interpreter_SerializeCommand(self, cmd->atoms, &isForcedExternal);
    if (err != 0) {
        goto catch;
    }
    
    const int argc = ArgumentVector_GetArgc(self->argumentVector);
    char** argv = ArgumentVector_GetArgv(self->argumentVector);
    char** envp = EnvironCache_GetEnvironment(self->environCache);


    // Check whether this is a builtin command and execute it, if so
    if (!isForcedExternal) {
        if (Interpreter_ExecuteInternalCommand(self, argc, argv, envp)) {
            goto catch;
        }
    }


    // Not a builtin command. Look for an external command
    err = Interpreter_ExecuteExternalCommand(self, argc, argv, envp);

catch:
    Interpreter_EndArguments(self, outerArgs);
    return err;
}

static int Interpreter_CompoundString(InterpreterRef _Nonnull self, CompoundString* _Nonnull str)
{
    int err = 0;
    Segment* seg = str->segs;
    size_t nComponents = 0;

    while (seg && err == 0) {
        switch (seg->type) {
            case kSegment_EscapeSequence:
            case kSegment_String:
                OpStack_Push(self->opStack, &AS(seg, LiteralSegment)->value);
                break;

            case kSegment_ArithmeticExpression:
                err = Interpreter_ArithmeticExpression(self, AS(seg, ArithmeticSegment)->expr);
                break;

            case kSegment_VarRef:
                err = Interpreter_PushVariable(self, AS(seg, VarRefSegment)->vref);
                break;

            default:
                err = ENOTIMPL;
                break;
        }

        seg = seg->next;
        nComponents++;
    }

    if (err == 0) {
        if (nComponents > 0) {
            ValueArray_ToString(OpStack_GetNth(self->opStack, nComponents - 1), nComponents);
            OpStack_PopSome(self->opStack, nComponents - 1);
        } else {
            OpStack_PushCString(self->opStack, "");
        }
    }
    return err;
}

static int Interpreter_BoolExpression(InterpreterRef _Nonnull self, Arithmetic* _Nonnull expr, Value* _Nullable * _Nonnull pOutValue)
{
    int err = Interpreter_ArithmeticExpression(self, expr);
    
    if (err == 0) {
        Value* vp = OpStack_GetTos(self->opStack);

        *pOutValue = vp;
        if (vp->type != kValue_Bool) {
            err = ETYPEMISMATCH;
        }
    }
    return err; 
}

static int Interpreter_Disjunction(InterpreterRef _Nonnull self, Arithmetic* _Nonnull expr)
{
    int err = 0;
    Value* lhs_r;
    Value* rhs;

    err = Interpreter_BoolExpression(self, AS(expr, BinaryArithmetic)->lhs, &lhs_r);
    if(err == 0) {
        if (!lhs_r->u.b) {
            err = Interpreter_BoolExpression(self, AS(expr, BinaryArithmetic)->rhs, &rhs);
            if (err == 0) {
                // Evaluating the rhs may have moved the op-stack. Re-fetch the lhs
                lhs_r = OpStack_GetNth(self->opStack, 1);
                lhs_r->u.b = rhs->u.b;
                OpStack_Pop(self->opStack);
            }
        }
    }

    return err;
}

static int Interpreter_Conjunction(InterpreterRef _Nonnull self, Arithmetic* _Nonnull expr)
{
    int err = 0;
    Value* lhs_r;
    Value* rhs;

    err = Interpreter_BoolExpression(self, AS(expr, BinaryArithmetic)->lhs, &lhs_r);
    if (err == 0) {
        if (lhs_r->u.b) {
            err = Interpreter_BoolExpression(self, AS(expr, BinaryArithmetic)->rhs, &rhs);
            if (err == 0) {
                // Evaluating the rhs may have moved the op-stack. Re-fetch the lhs
                lhs_r = OpStack_GetNth(self->opStack, 1);
                lhs_r->u.b = rhs->u.b;
                OpStack_Pop(self->opStack);
            }
        }
    }

    return err;
}

static int Interpreter_BinaryOp(InterpreterRef _Nonnull self, Arithmetic* _Nonnull expr)
{
    int err = 0;

    err = Interpreter_ArithmeticExpression(self, AS(expr, BinaryArithmetic)->lhs);
    if (err == 0) {
        err = Interpreter_ArithmeticExpression(self, AS(expr, BinaryArithmetic)->rhs);
        if (err == 0) {
            err = Value_BinaryOp(OpStack_GetNth(self->opStack, 1), OpStack_GetTos(self->opStack), expr->type - kArithmetic_Equals);
            OpStack_Pop(self->opStack);
        }
    }
    return err;
}

static int Interpreter_UnaryOp(InterpreterRef _Nonnull self, Arithmetic* _Nonnull expr)
{
    int err = 0;

    err = Interpreter_ArithmeticExpression(self, AS(expr, UnaryArithmetic)->expr);
    if (err == 0) {
        err = Value_UnaryOp(OpStack_GetTos(self->opStack), expr->type - kArithmetic_Negative);
    }
    return err;
}

static int Interpreter_IfThen(InterpreterRef _Nonnull self, IfArithmetic* _Nonnull expr)
{
    int err = 0;
    Value* cond_r;

    err = Interpreter_BoolExpression(self, expr->cond, &cond_r);
    if (err == 0) {
        const bool isTrue = cond_r->u.b;

        OpStack_Pop(self->opStack);

        if (isTrue) {
            // Execute the then block
            err = Interpreter_Block(self, expr->thenBlock);
        }
        else {
            // Execute the else block if it exists and push Void otherwise
            if (expr->elseBlock) {
                err = Interpreter_Block(self, expr->elseBlock);
            }
            else {
                OpStack_PushVoid(self->opStack);
            }
        }
    }
    return err;
}

static int Interpreter_While(InterpreterRef _Nonnull self, WhileArithmetic* _Nonnull expr)
{
    int err = 0;
    Value* cond_r;
    bool didLoopProduceValue = false;
    const size_t baseCount = OpStack_GetCount(self->opStack);

    self->loopNestingCount++;
    while (true) {        
        // The loop body may be empty
        if (Foreground_IsInterrupted()) {
            err = EINTERRUPTED;
            break;
        }

        err = Interpreter_BoolExpression(self, expr->cond, &cond_r);
        if (err != 0) {
            break;
        }

        const bool isTrue = cond_r->u.b;
        
        OpStack_Pop(self->opStack);
        if (!isTrue) {
            break;
        }

        if (didLoopProduceValue) {
            // Remove the result of the loop body from the previous iteration
            OpStack_Pop(self->opStack);
            didLoopProduceValue = false;
        }

        // Note that 'break' and 'continue' may leave operands of expressions that
        // were only partially evaluated on the op-stack. E.g.
        // 1 + if $x { continue } else { 2 }
        err = Interpreter_Block(self, expr->body);
        if (err != 0) {
            if (err == ECONTINUE) {
                // The result of a continue expression is Void. It has not pushed
                // a value on the op-stack
                OpStack_PopToCount(self->opStack, baseCount);
                continue;
            }
            else if (err == EBREAK) {
                // The break expression already pushed a value on the op-stack
                Value result;

                Value_InitCopy(&result, OpStack_GetTos(self->opStack));
                OpStack_PopToCount(self->opStack, baseCount);
                OpStack_Push(self->opStack, &result);
                Value_Deinit(&result);
                didLoopProduceValue = true;
                err = 0;
                break;
            }
            else {
                break;
            }
        }
        didLoopProduceValue = true;
    }
    self->loopNestingCount--;

    if (!didLoopProduceValue) {
        // The result of a loop that has never executed its loop body is Void
        OpStack_PushVoid(self->opStack);
    }

    return err;
}

static int Interpreter_ArithmeticExpression(InterpreterRef _Nonnull self, Arithmetic* _Nonnull expr)
{
    // Every recursion goes through here. Note that a long chain of operators like
    // 1 + 1 + 1... is nested too: ((1 + 1) + 1)...
    if (is_stack_low(self->stackLimit)) {
        return ETOODEEP;
    }

    switch (expr->type) {
        case kArithmetic_Pipeline:
            return ENOTIMPL;

        case kArithmetic_Disjunction:
            return Interpreter_Disjunction(self, expr);

        case kArithmetic_Conjunction: 
            return Interpreter_Conjunction(self, expr);

        case kArithmetic_Equals:
        case kArithmetic_NotEquals:
        case kArithmetic_LessEquals:
        case kArithmetic_GreaterEquals:
        case kArithmetic_Less:
        case kArithmetic_Greater:
        case kArithmetic_Addition:
        case kArithmetic_Subtraction:
        case kArithmetic_Multiplication:
        case kArithmetic_Division:
        case kArithmetic_Modulo:
            return Interpreter_BinaryOp(self, expr);

        case kArithmetic_Parenthesized:
        case kArithmetic_Positive:
            return Interpreter_ArithmeticExpression(self, AS(expr, UnaryArithmetic)->expr);

        case kArithmetic_Negative:
        case kArithmetic_Not:
            return Interpreter_UnaryOp(self, expr);

        case kArithmetic_Literal:
            OpStack_Push(self->opStack, &AS(expr, LiteralArithmetic)->value);
            return 0;

        case kArithmetic_CompoundString:
            return Interpreter_CompoundString(self, AS(expr, CompoundStringArithmetic)->string);

        case kArithmetic_VarRef:
            return Interpreter_PushVariable(self, AS(expr, VarRefArithmetic)->vref);
            
        case kArithmetic_Command:
            return Interpreter_Command(self, AS(expr, CommandArithmetic));

        case kArithmetic_If:
            return Interpreter_IfThen(self, AS(expr, IfArithmetic));

        case kArithmetic_While:
            return Interpreter_While(self, AS(expr, WhileArithmetic));

        default:
            return ENOTIMPL;
    }
}

// Supported assignment forms:
//  $VAR_NAME = expr
static int Interpreter_Assignment(InterpreterRef _Nonnull self, AssignmentExpression* _Nonnull stmt)
{
    if (stmt->lvalue->type != kArithmetic_VarRef) {
        return ENOTLVALUE;
    }

    VarRef* lvref = AS(stmt->lvalue, VarRefArithmetic)->vref;
    Variable* lvar = RunStack_GetVariable(self->runStack, lvref->scope, lvref->name);
    if (lvar == NULL) {
        return EUNDEFVAR;
    }
    if ((lvar->modifiers & kVarModifier_Mutable) == 0) {
        return EIMMUTABLE;
    }

    int err = Interpreter_ArithmeticExpression(self, stmt->rvalue);
    if (err == 0) {
        Value_Deinit(&lvar->value);
        Value_InitCopy(&lvar->value, OpStack_GetTos(self->opStack));
        OpStack_Pop(self->opStack);

        if ((lvar->modifiers & kVarModifier_Public) == kVarModifier_Public) {
            // Child processes should see the new value
            RunStack_DidChangePublicVariable(self->runStack);
        }

        // Result is Void
        OpStack_PushVoid(self->opStack);
    }

    return err;
}

static int Interpreter_VarDeclExpression(InterpreterRef _Nonnull self, VarDeclExpression* _Nonnull decl)
{
    int err = 0;
    
    err = Interpreter_ArithmeticExpression(self, decl->expr);
    if (err == 0) {
        const Value* vp = OpStack_GetTos(self->opStack);

        err = RunStack_DeclareVariable(self->runStack, decl->modifiers, decl->vref->scope, decl->vref->name, vp);
        if (err == 0) {
            OpStack_Pop(self->opStack);

            // Result is Void
            OpStack_PushVoid(self->opStack);
        }
    }

    return err;
}

static int Interpreter_BreakExpression(InterpreterRef _Nonnull self, BreakExpression* _Nonnull expr)
{
    int err = 0;

    if (self->loopNestingCount == 0) {
        return ENOTLOOP;
    }

    if (expr->expr) {
        err = Interpreter_ArithmeticExpression(self, AS(expr->expr, Arithmetic));
    }
    else {
        OpStack_PushVoid(self->opStack);
    }

    return (err == 0) ? EBREAK : err;
}

static int Interpreter_Expression(InterpreterRef _Nonnull self, Expression* _Nonnull expr)
{
    switch (expr->type) {
        case kExpression_Null:
            OpStack_PushVoid(self->opStack);
            return 0;

        case kExpression_ArithmeticExpression:
            return Interpreter_ArithmeticExpression(self, AS(expr, ArithmeticExpression)->expr);

        case kExpression_Assignment:
            return Interpreter_Assignment(self, AS(expr, AssignmentExpression));

        case kExpression_VarDecl:
            return Interpreter_VarDeclExpression(self, AS(expr, VarDeclExpression));

        case kExpression_Continue:
            // This op does not push a value on the op-stack. It will cause the
            // enclosing loop to start the next iteration
            return (self->loopNestingCount > 0) ? ECONTINUE : ENOTLOOP;

        case kExpression_Break:
            return Interpreter_BreakExpression(self, AS(expr, BreakExpression));

        default:
            return ENOTIMPL;
    }
}

// Prints the value on top of the op-stack
static void Interpreter_PrintResult(InterpreterRef _Nonnull self)
{
    const Value* rp = OpStack_GetTos(self->opStack);

    switch (rp->type) {
        case kValue_Void:
            break;

        case kValue_Never:
            puts("No value");
            break;

        default:
            Value_Write(rp, stdout);
            putchar('\n');
            break;
    }
}

static int Interpreter_ExpressionList(InterpreterRef _Nonnull self, ExpressionList* _Nonnull exprList, bool bPrintResults)
{
    int err = 0;
    Expression* expr = exprList->exprs;

    if (expr) {
        while (expr) {
            err = Interpreter_Expression(self, expr);
            if (err == 0 && Foreground_IsInterrupted()) {
                err = EINTERRUPTED;
            }
            if (err != 0) {
                break;
            }

            if (bPrintResults) {
                Interpreter_PrintResult(self);
            }

            expr = expr->next;
            if (expr) {
                // Result of an expression list is the result of the last expression
                OpStack_Pop(self->opStack);
            }
        }
    }
    else {
        // Result of an empty expression list is Void
        OpStack_PushVoid(self->opStack);
    }

    return err;
}

static inline int Interpreter_Block(InterpreterRef _Nonnull self, Block* _Nonnull block)
{
    int err = 0;

    RunStack_PushScope(self->runStack);
    err = Interpreter_ExpressionList(self, &block->exprs, false);
    RunStack_PopScope(self->runStack);

    return err;
}

// Interprets 'script' and executes all its expressions.
int Interpreter_Execute(InterpreterRef _Nonnull self, Script* _Nonnull script, ExecuteOptions options)
{
    int err = 0;
    const bool bPushScope = (options & kExecute_PushScope) == kExecute_PushScope;
    const bool bInteractive = (options & kExecute_Interactive) == kExecute_Interactive;

    //Script_Print(script);
    //putchar('\n');

    if (bPushScope) {
        RunStack_PushScope(self->runStack);
    }

    self->stackLimit = stack_limit();
    self->isInteractive = bInteractive;
    err = Interpreter_ExpressionList(self, &script->exprs, bInteractive);

    if (bPushScope) {
        RunStack_PopScope(self->runStack);
    }

    OpStack_PopAll(self->opStack);
    StackAllocator_DeallocAll(self->allocator);
    return err;
}

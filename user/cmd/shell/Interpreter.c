// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "Interpreter.h"
#include "Args.h"
#include "Errors.h"
#include "Foreground.h"
#include "Redirector.h"
#include "Utilities.h"
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ext/stdio.h>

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
//   expression is printed to the console in interactive mode if the value is not
//   Void. A script warns the user if a value that is not Void is ignored.
//
// - Captured values:
//   The parameter 'isCaptured' tells an expression whether its value is needed. The
//   output of a command turns into its value in this case. Otherwise it goes to the
//   terminal. The value of a statement is not needed. Neither is the value of an
//   expression in a block, except for the last one if the value of the block is needed.
//

typedef struct LoopState {
    size_t  baseCount;          // Size of the op-stack before the loop
    bool    hasValue;           // The result of the previous iteration is on the op-stack
    bool    isDone;             // The loop body has executed a break
    bool    isCaptured;
    bool    wasLoopCaptured;
} LoopState;


static int Interpreter_CompoundString(InterpreterRef _Nonnull self, CompoundString* _Nonnull str);
static int Interpreter_ArithmeticExpression(InterpreterRef _Nonnull self, Arithmetic* _Nonnull expr, bool isCaptured);
static inline int Interpreter_Block(InterpreterRef _Nonnull self, Block* _Nonnull block, bool isCaptured);
static int Interpreter_ExpressionList(InterpreterRef _Nonnull self, ExpressionList* _Nonnull exprList, bool bPrintResults, bool isCaptured);
static int Interpreter_CallFunction(void* _Nonnull context, Frame* _Nonnull f, Function* _Nonnull function);


////////////////////////////////////////////////////////////////////////////////

InterpreterRef _Nonnull Interpreter_Create(VM* _Nonnull vm)
{
    InterpreterRef self = calloc(1, sizeof(Interpreter));

    self->vm = vm;
    vm->functionCallback = Interpreter_CallFunction;
    vm->functionContext = self;
    return self;
}

void Interpreter_Destroy(InterpreterRef _Nullable self)
{
    if (self) {
        self->vm->functionCallback = NULL;
        self->vm->functionContext = NULL;
        self->vm = NULL;
        free(self);
    }
}

static int Interpreter_PushVariable(InterpreterRef _Nonnull self, VarRef* _Nonnull vref)
{
    Variable* varp = RunStack_GetVariable(self->vm->runStack, vref->scope, vref->name);
    
    if (varp) {
        return OpStack_Push(self->vm->opStack, &varp->value);
     }
     else {
        return EUNDEFVAR;
     }
}

// Converts the top-most 'count' values to a single string
static int Interpreter_ConcatValues(InterpreterRef _Nonnull self, size_t count)
{
    if (count == 0) {
        return OpStack_PushCString(self->vm->opStack, "");
    }

    ValueArray_ToString(OpStack_GetNth(self->vm->opStack, count - 1), count);
    return OpStack_PopSome(self->vm->opStack, count - 1);
}

static int Interpreter_CommandFragment(InterpreterRef _Nonnull self, Atom* _Nonnull atom)
{
    switch (atom->type) {
        case kAtom_BacktickString:
        case kAtom_SingleQuoteString:
        case kAtom_Identifier:
        case kAtom_Integer:
            return OpStack_PushString(self->vm->opStack, Atom_GetString(atom), Atom_GetStringLength(atom));

        case kAtom_DoubleBacktickString:
        case kAtom_DoubleQuoteString:
            return Interpreter_CompoundString(self, atom->u.qstring);

        case kAtom_VariableReference:
            return Interpreter_PushVariable(self, atom->u.vref);

        case kAtom_ArithmeticExpression:
            return Interpreter_ArithmeticExpression(self, atom->u.expr, true);

        default:
            return ENOTIMPL;
    }
}

static bool is_unquoted_text(const Atom* _Nonnull atom)
{
    return (atom->type == kAtom_Identifier || atom->type == kAtom_Integer) ? true : false;
}

// Pushes the name of the command and its arguments on the op-stack. A word is made up of
// an atom and all the atoms that follow it without whitespace in between:
//
// - a single variable, expression or quoted string keeps its type
// - unquoted text turns into an integer, bool or null if this doesn't change the text. E.g.
//   'echo 007' still prints 007
// - everything else is a string
static int Interpreter_Command(InterpreterRef _Nonnull self, CommandArithmetic* _Nonnull cmd, bool isCaptured)
{
    int err = 0;
    Atom* atom = cmd->atoms;
    bool isForcedExternal = false;
    size_t nWords = 0;

    while (atom) {
        const bool isWord = is_unquoted_text(atom);
        bool isLiteral = true;
        size_t nAtoms = 0;

        do {
            if (nWords == 0 && (atom->type == kAtom_BacktickString || atom->type == kAtom_DoubleBacktickString)) {
                isForcedExternal = true;
            }

            if (!is_unquoted_text(atom)) {
                isLiteral = false;
            }

            err = Interpreter_CommandFragment(self, atom);
            if (err != 0) {
                return err;
            }

            atom = atom->next;
            nAtoms++;
        } while (atom && !atom->hasLeadingWhitespace);

        // The name of a command is always a string
        if (nAtoms > 1 || nWords == 0) {
            err = Interpreter_ConcatValues(self, nAtoms);
            if (err != 0) {
                return err;
            }
        }

        if (nWords > 0) {
            Value* vp = OpStack_GetTos(self->vm->opStack);

            if (isLiteral) {
                Value_FromLiteral(vp);
            }
            if (isWord) {
                vp->flags |= kValueFlag_Word;
            }
        }
        nWords++;
    }

    return VM_Call(self->vm, nWords - 1, isForcedExternal, isCaptured);
}

// Pushes the path of the file as a string.
static int Interpreter_RedirectionPath(InterpreterRef _Nonnull self, const Redirection* _Nonnull redir)
{
    size_t nAtoms = 0;

    for (Atom* atom = redir->atoms; atom; atom = atom->next) {
        const int err = Interpreter_CommandFragment(self, atom);

        if (err != 0) {
            return err;
        }
        nAtoms++;
    }

    if (nAtoms > 1) {
        return Interpreter_ConcatValues(self, nAtoms);
    }

    // Don't write to a file named 'null' if a variable is null
    Value* vp = OpStack_GetTos(self->vm->opStack);
    if (vp->type == kValue_Void || vp->type == kValue_Array || vp->type == kValue_Dictionary) {
        return ETYPEMISMATCH;
    }
    Value_ToString(vp);

    return 0;
}

// Raises an exception that tells the user which file is the problem.
static int Interpreter_RaiseFileError(InterpreterRef _Nonnull self, const char* _Nullable path, int err)
{
    Exception* ex = &self->vm->exception;
    char* msg = NULL;

    (void)asiprintf(&msg, "%s: %s", (path) ? path : "redirection", shell_strerror(err));

    VM_ClearException(self->vm);
    ex->message = msg;
    ex->status = EXIT_FAILURE;

    return err;
}

// Writes the value of a command or block whose output is redirected. It would get lost
// otherwise. Doesn't add a newline to text that already ends with one. So 'load a > b'
// creates an exact copy.
static void Interpreter_WriteRedirectedValue(InterpreterRef _Nonnull self)
{
    const Value* vp = OpStack_GetTos(self->vm->opStack);
    FILE* out = self->vm->out;

    if (vp->type == kValue_Void || vp->type == kValue_Never) {
        return;
    }

    Value_Write(vp, out);
    if (vp->type == kValue_String) {
        const size_t len = Value_GetLength(vp);

        if (len > 0 && Value_GetCharacters(vp)[len - 1] == '\n') {
            return;
        }
    }
    fputc('\n', out);
}

static int Interpreter_Redirect(InterpreterRef _Nonnull self, RedirectArithmetic* _Nonnull expr, bool isCaptured)
{
    OpStack* opStack = self->vm->opStack;
    const size_t baseCount = OpStack_GetCount(opStack);
    const bool isOutput = ((expr->streams & kStream_Out) != 0) ? true : false;
    Redirector redirector;
    size_t count = 0;
    int err = 0;

    // Do this first because a path may be the output of a command
    for (const Redirection* rp = expr->redirs; rp; rp = rp->next) {
        err = Interpreter_RedirectionPath(self, rp);
        if (err != 0) {
            return err;
        }
        count++;
    }

    Redirector_Begin(&redirector, self->vm);
    for (const Redirection* rp = expr->redirs; rp; rp = rp->next) {
        const char* path = Value_GetCharacters(OpStack_GetNth(opStack, --count));

        err = Redirector_Redirect(&redirector, self->vm, rp->streams, rp->isAppend, path);
        if (err != 0) {
            Interpreter_RaiseFileError(self, path, err);
            break;
        }
    }
    OpStack_PopToCount(opStack, baseCount);

    if (err == 0) {
        err = Interpreter_ArithmeticExpression(self, expr->expr, (isOutput) ? false : isCaptured);
    }
    if (err == 0 && isOutput) {
        // Everything has gone to the file
        Interpreter_WriteRedirectedValue(self);
        OpStack_Pop(opStack);
        err = OpStack_PushVoid(opStack);
    }

    const int closeErr = Redirector_End(&redirector, self->vm);
    if (err == 0 && closeErr != 0) {
        err = Interpreter_RaiseFileError(self, NULL, closeErr);
    }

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
                err = OpStack_Push(self->vm->opStack, &AS(seg, LiteralSegment)->value);
                break;

            case kSegment_ArithmeticExpression:
                err = Interpreter_ArithmeticExpression(self, AS(seg, ArithmeticSegment)->expr, true);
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

    return (err == 0) ? Interpreter_ConcatValues(self, nComponents) : err;
}

static int Interpreter_BoolExpression(InterpreterRef _Nonnull self, Arithmetic* _Nonnull expr, Value* _Nullable * _Nonnull pOutValue)
{
    // The output of a command is never a Bool. So show it to the user
    int err = Interpreter_ArithmeticExpression(self, expr, false);
    
    if (err == 0) {
        Value* vp = OpStack_GetTos(self->vm->opStack);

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
                lhs_r->u.b = rhs->u.b;
                OpStack_Pop(self->vm->opStack);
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
                lhs_r->u.b = rhs->u.b;
                OpStack_Pop(self->vm->opStack);
            }
        }
    }

    return err;
}

static int Interpreter_BinaryOp(InterpreterRef _Nonnull self, Arithmetic* _Nonnull expr)
{
    int err = 0;

    err = Interpreter_ArithmeticExpression(self, AS(expr, BinaryArithmetic)->lhs, true);
    if (err == 0) {
        err = Interpreter_ArithmeticExpression(self, AS(expr, BinaryArithmetic)->rhs, true);
        if (err == 0) {
            err = Value_BinaryOp(OpStack_GetNth(self->vm->opStack, 1), OpStack_GetTos(self->vm->opStack), expr->type - kArithmetic_Equals);
            OpStack_Pop(self->vm->opStack);
        }
    }
    return err;
}

static int Interpreter_UnaryOp(InterpreterRef _Nonnull self, Arithmetic* _Nonnull expr)
{
    int err = 0;

    err = Interpreter_ArithmeticExpression(self, AS(expr, UnaryArithmetic)->expr, true);
    if (err == 0) {
        err = Value_UnaryOp(OpStack_GetTos(self->vm->opStack), expr->type - kArithmetic_Negative);
    }
    return err;
}

static int Interpreter_IfThen(InterpreterRef _Nonnull self, IfArithmetic* _Nonnull expr, bool isCaptured)
{
    int err = 0;
    Value* cond_r;

    err = Interpreter_BoolExpression(self, expr->cond, &cond_r);
    if (err == 0) {
        const bool isTrue = cond_r->u.b;

        OpStack_Pop(self->vm->opStack);

        if (isTrue) {
            // Execute the then block
            err = Interpreter_Block(self, expr->thenBlock, isCaptured);
        }
        else {
            // Execute the else block if it exists and push Void otherwise
            if (expr->elseBlock) {
                err = Interpreter_Block(self, expr->elseBlock, isCaptured);
            }
            else {
                err = OpStack_PushVoid(self->vm->opStack);
            }
        }
    }
    return err;
}

static void Interpreter_BeginLoop(InterpreterRef _Nonnull self, LoopState* _Nonnull ls, bool isCaptured)
{
    ls->baseCount = OpStack_GetCount(self->vm->opStack);
    ls->hasValue = false;
    ls->isDone = false;
    ls->isCaptured = isCaptured;
    ls->wasLoopCaptured = self->isLoopCaptured;

    self->loopNestingCount++;
    self->isLoopCaptured = isCaptured;
}

static int Interpreter_EndLoop(InterpreterRef _Nonnull self, const LoopState* _Nonnull ls, int err)
{
    self->loopNestingCount--;
    self->isLoopCaptured = ls->wasLoopCaptured;

    if (err == 0 && !ls->hasValue) {
        // The result of a loop that has never executed its loop body is Void
        err = OpStack_PushVoid(self->vm->opStack);
    }

    return err;
}

// Executes the loop body once. The result of the body replaces the one of the previous
// iteration on the op-stack. Sets 'isDone' if the loop should end.
static int Interpreter_LoopBody(InterpreterRef _Nonnull self, LoopState* _Nonnull ls, Block* _Nonnull body)
{
    if (ls->hasValue) {
        // Remove the result of the loop body from the previous iteration
        OpStack_Pop(self->vm->opStack);
        ls->hasValue = false;
    }

    // Note that 'break' and 'continue' may leave operands of expressions that
    // were only partially evaluated on the op-stack. E.g.
    // 1 + if $x { continue } else { 2 }
    int err = Interpreter_Block(self, body, ls->isCaptured);

    if (err == 0) {
        ls->hasValue = true;
    }
    else if (err == ECONTINUE) {
        // The result of a continue expression is Void. It has not pushed
        // a value on the op-stack
        OpStack_PopToCount(self->vm->opStack, ls->baseCount);
        err = 0;
    }
    else if (err == EBREAK) {
        // The break expression already pushed a value on the op-stack
        Value result;

        Value_InitCopy(&result, OpStack_GetTos(self->vm->opStack));
        OpStack_PopToCount(self->vm->opStack, ls->baseCount);
        err = OpStack_Push(self->vm->opStack, &result);
        Value_Deinit(&result);
        if (err == 0) {
            ls->hasValue = true;
            ls->isDone = true;
        }
    }

    return err;
}

static int Interpreter_While(InterpreterRef _Nonnull self, WhileArithmetic* _Nonnull expr, bool isCaptured)
{
    int err = 0;
    LoopState ls;
    Value* cond_r;

    Interpreter_BeginLoop(self, &ls, isCaptured);
    while (err == 0 && !ls.isDone) {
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

        OpStack_Pop(self->vm->opStack);
        if (!isTrue) {
            break;
        }

        err = Interpreter_LoopBody(self, &ls, expr->body);
    }

    return Interpreter_EndLoop(self, &ls, err);
}

static int Interpreter_For(InterpreterRef _Nonnull self, ForArithmetic* _Nonnull expr, bool isCaptured)
{
    LoopState ls;
    Value array;
    int err = Interpreter_ArithmeticExpression(self, expr->array, true);

    if (err != 0) {
        return err;
    }

    // Our copy doesn't change if the loop body assigns to the variable that holds the array
    Value_InitCopy(&array, OpStack_GetTos(self->vm->opStack));
    OpStack_Pop(self->vm->opStack);
    if (array.type != kValue_Array) {
        Value_Deinit(&array);
        return ETYPEMISMATCH;
    }

    const size_t count = Value_GetCount(&array);

    Interpreter_BeginLoop(self, &ls, isCaptured);
    for (size_t i = 0; i < count && err == 0 && !ls.isDone; i++) {
        if (Foreground_IsInterrupted()) {
            err = EINTERRUPTED;
            break;
        }

        // Every iteration gets a new variable
        RunStack_PushScope(self->vm->runStack);
        (void)RunStack_DeclareVariable(self->vm->runStack, 0, NULL, expr->vref->name, Value_GetElement(&array, i));
        err = Interpreter_LoopBody(self, &ls, expr->body);
        RunStack_PopScope(self->vm->runStack);
    }
    Value_Deinit(&array);

    return Interpreter_EndLoop(self, &ls, err);
}

// Creates an array or a dictionary
static int Interpreter_Array(InterpreterRef _Nonnull self, ArrayArithmetic* _Nonnull expr)
{
    const size_t baseCount = OpStack_GetCount(self->vm->opStack);
    const ArrayElement* ep = expr->elements;
    size_t count = 0;
    Value array;
    int err;

    while (ep) {
        err = Interpreter_ArithmeticExpression(self, ep->expr, true);
        if (err != 0) {
            return err;
        }

        count++;
        ep = ep->next;
    }

    const Value* values = (count > 0) ? OpStack_GetNth(self->vm->opStack, count - 1) : NULL;
    if (expr->super.type == kArithmetic_Dictionary) {
        err = Value_InitDictionary(&array, values, count);
    }
    else {
        err = Value_InitArray(&array, values, count);
    }
    if (err == 0) {
        OpStack_PopToCount(self->vm->opStack, baseCount);
        err = OpStack_Push(self->vm->opStack, &array);
        Value_Deinit(&array);
    }

    return err;
}

static int Interpreter_Index(InterpreterRef _Nonnull self, BinaryArithmetic* _Nonnull expr)
{
    int err = Interpreter_ArithmeticExpression(self, expr->lhs, true);

    if (err == 0) {
        err = Interpreter_ArithmeticExpression(self, expr->rhs, true);
    }
    if (err == 0) {
        Value* array = OpStack_GetNth(self->vm->opStack, 1);
        const Value* ep;

        err = Value_LookupElement(array, OpStack_GetTos(self->vm->opStack), &ep);
        if (err == 0) {
            Value element;

            Value_InitCopy(&element, ep);
            Value_Deinit(array);
            *array = element;
            OpStack_Pop(self->vm->opStack);
        }
    }

    return err;
}

// Returns true if 'err' is an exception that a script can handle. 'break' and 'continue'
// are not errors and Ctrl-C always stops the script.
static bool is_exception(int err)
{
    switch (err) {
        case 0:
        case EBREAK:
        case ECONTINUE:
        case ERETURN:
        case EINTERRUPTED:
            return false;

        default:
            return true;
    }
}

static void Interpreter_DeclareCatchVariable(InterpreterRef _Nonnull self, const char* _Nonnull name, const char* _Nullable str)
{
    Value val;

    if (str) {
        Value_InitCString(&val, str, 0);
    }
    else {
        Value_InitVoid(&val);
    }

    // Can not fail because the scope is new
    (void)RunStack_DeclareVariable(self->vm->runStack, 0, NULL, name, &val);
    Value_Deinit(&val);
}

// Executes a catch block. The block has access to these variables:
//
// $command     name of the command that has failed; null if it wasn't a command
// $status      exit status of the command; 1 if it wasn't a command
// $message     description of the error
static int Interpreter_Catch(InterpreterRef _Nonnull self, int err, Block* _Nonnull block, bool isCaptured)
{
    const Exception* ex = &self->vm->exception;
    Value status;

    // The variables live in a scope of their own. So the block may declare variables
    // with the same names
    RunStack_PushScope(self->vm->runStack);

    Interpreter_DeclareCatchVariable(self, "command", ex->command);
    Interpreter_DeclareCatchVariable(self, "message", (ex->message) ? ex->message : shell_strerror(err));
    Value_InitInteger(&status, (ex->status != 0) ? ex->status : EXIT_FAILURE);
    (void)RunStack_DeclareVariable(self->vm->runStack, 0, NULL, "status", &status);

    VM_ClearException(self->vm);
    err = Interpreter_Block(self, block, isCaptured);

    RunStack_PopScope(self->vm->runStack);

    return err;
}

static int Interpreter_Try(InterpreterRef _Nonnull self, TryArithmetic* _Nonnull expr, bool isCaptured)
{
    const bool isOptional = (expr->super.type == kArithmetic_TryOptional) ? true : false;
    const size_t baseCount = OpStack_GetCount(self->vm->opStack);
    const int err = (expr->block) ? Interpreter_Block(self, expr->block, isCaptured) : Interpreter_ArithmeticExpression(self, expr->expr, isCaptured);

    if (!is_exception(err)) {
        return err;
    }
    if (Foreground_IsInterrupted()) {
        // The command has probably failed because of the Ctrl-C
        return EINTERRUPTED;
    }
    if (!isOptional && expr->catchBlock == NULL) {
        return err;
    }

    // Drop the operands of expressions that were only partially evaluated
    OpStack_PopToCount(self->vm->opStack, baseCount);

    if (isOptional) {
        VM_ClearException(self->vm);
        return OpStack_PushVoid(self->vm->opStack);
    }
    else {
        return Interpreter_Catch(self, err, expr->catchBlock, isCaptured);
    }
}

static int Interpreter_ArithmeticExpression(InterpreterRef _Nonnull self, Arithmetic* _Nonnull expr, bool isCaptured)
{
    // Every recursion goes through here. Note that a long chain of operators like
    // 1 + 1 + 1... is nested too: ((1 + 1) + 1)...
    if (is_stack_low(self->vm->stackLimit)) {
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
            return Interpreter_ArithmeticExpression(self, AS(expr, UnaryArithmetic)->expr, true);

        case kArithmetic_Negative:
        case kArithmetic_Not:
            return Interpreter_UnaryOp(self, expr);

        case kArithmetic_Literal:
            return OpStack_Push(self->vm->opStack, &AS(expr, LiteralArithmetic)->value);

        case kArithmetic_CompoundString:
            return Interpreter_CompoundString(self, AS(expr, CompoundStringArithmetic)->string);

        case kArithmetic_VarRef:
            return Interpreter_PushVariable(self, AS(expr, VarRefArithmetic)->vref);
            
        case kArithmetic_Command:
            return Interpreter_Command(self, AS(expr, CommandArithmetic), isCaptured);

        case kArithmetic_If:
            return Interpreter_IfThen(self, AS(expr, IfArithmetic), isCaptured);

        case kArithmetic_While:
            return Interpreter_While(self, AS(expr, WhileArithmetic), isCaptured);

        case kArithmetic_For:
            return Interpreter_For(self, AS(expr, ForArithmetic), isCaptured);

        case kArithmetic_Do:
            return Interpreter_Block(self, AS(expr, DoArithmetic)->block, isCaptured);

        case kArithmetic_Redirect:
            return Interpreter_Redirect(self, AS(expr, RedirectArithmetic), isCaptured);

        case kArithmetic_Array:
        case kArithmetic_Dictionary:
            return Interpreter_Array(self, AS(expr, ArrayArithmetic));

        case kArithmetic_Index:
            return Interpreter_Index(self, AS(expr, BinaryArithmetic));

        case kArithmetic_Try:
        case kArithmetic_TryOptional:
            return Interpreter_Try(self, AS(expr, TryArithmetic), isCaptured);

        default:
            return ENOTIMPL;
    }
}

// Pushes the indices of an lvalue like $a[1][2] on the op-stack and returns the variable
// and the number of indices.
static int Interpreter_PushIndices(InterpreterRef _Nonnull self, Arithmetic* _Nonnull lvalue, VarRef* _Nullable * _Nonnull pOutVarRef, size_t* _Nonnull pOutCount)
{
    if (is_stack_low(self->vm->stackLimit)) {
        return ETOODEEP;
    }

    switch (lvalue->type) {
        case kArithmetic_VarRef:
            *pOutVarRef = AS(lvalue, VarRefArithmetic)->vref;
            *pOutCount = 0;
            return 0;

        case kArithmetic_Index: {
            int err = Interpreter_PushIndices(self, AS(lvalue, BinaryArithmetic)->lhs, pOutVarRef, pOutCount);

            if (err == 0) {
                err = Interpreter_ArithmeticExpression(self, AS(lvalue, BinaryArithmetic)->rhs, true);
                (*pOutCount)++;
            }
            return err;
        }

        default:
            return ENOTLVALUE;
    }
}

// Supported assignment forms:
//  $VAR_NAME = expr
//  $VAR_NAME[expr]... = expr
static int Interpreter_Assignment(InterpreterRef _Nonnull self, AssignmentExpression* _Nonnull stmt)
{
    const size_t baseCount = OpStack_GetCount(self->vm->opStack);
    VarRef* lvref = NULL;
    size_t nIndices = 0;
    int err = Interpreter_PushIndices(self, stmt->lvalue, &lvref, &nIndices);

    if (err != 0) {
        return err;
    }

    Variable* lvar;
    err = RunStack_GetMutableVariable(self->vm->runStack, lvref->scope, lvref->name, &lvar);
    if (err != 0) {
        return err;
    }

    err = Interpreter_ArithmeticExpression(self, stmt->rvalue, true);
    if (err != 0) {
        return err;
    }

    const Value* rvalue = OpStack_GetTos(self->vm->opStack);
    if (nIndices > 0) {
        err = Value_SetElement(&lvar->value, OpStack_GetNth(self->vm->opStack, nIndices), nIndices, rvalue);
        if (err != 0) {
            return err;
        }
    }
    else {
        Value_Deinit(&lvar->value);
        Value_InitCopy(&lvar->value, rvalue);
    }
    OpStack_PopToCount(self->vm->opStack, baseCount);

    if ((lvar->modifiers & kVarModifier_Public) == kVarModifier_Public) {
        // Child processes should see the new value
        RunStack_DidChangePublicVariable(self->vm->runStack);
    }

    // Result is Void
    return OpStack_PushVoid(self->vm->opStack);
}

static int Interpreter_VarDeclExpression(InterpreterRef _Nonnull self, VarDeclExpression* _Nonnull decl)
{
    int err = 0;
    
    err = Interpreter_ArithmeticExpression(self, decl->expr, true);
    if (err == 0) {
        const Value* vp = OpStack_GetTos(self->vm->opStack);

        err = RunStack_DeclareVariable(self->vm->runStack, decl->modifiers, decl->vref->scope, decl->vref->name, vp);
        if (err == 0) {
            OpStack_Pop(self->vm->opStack);

            // Result is Void
            err = OpStack_PushVoid(self->vm->opStack);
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
        err = Interpreter_ArithmeticExpression(self, AS(expr->expr, Arithmetic), self->isLoopCaptured);
    }
    else {
        err = OpStack_PushVoid(self->vm->opStack);
    }

    return (err == 0) ? EBREAK : err;
}

static int Interpreter_ReturnExpression(InterpreterRef _Nonnull self, BreakExpression* _Nonnull expr)
{
    if (!self->isInFunction) {
        return ENOTFUN;
    }

    const int err = (expr->expr) ? Interpreter_ArithmeticExpression(self, expr->expr, self->isFunctionCaptured) : OpStack_PushVoid(self->vm->opStack);

    return (err == 0) ? ERETURN : err;
}

// Raises an exception that is described by a string. It looks like the current function has
// failed.
static int Interpreter_ThrowExpression(InterpreterRef _Nonnull self, BreakExpression* _Nonnull expr)
{
    const int err = Interpreter_ArithmeticExpression(self, expr->expr, true);

    if (err != 0) {
        return err;
    }

    const Value* vp = OpStack_GetTos(self->vm->opStack);
    if (vp->type != kValue_String) {
        return ETYPEMISMATCH;
    }

    const Frame* f = self->vm->currentFrame;
    Exception* ex = &self->vm->exception;

    VM_ClearException(self->vm);
    ex->command = (f) ? strdup(f->name) : NULL;
    ex->message = strdup(Value_GetCharacters(vp));
    ex->status = EXIT_FAILURE;

    return ETHROWN;
}

static int Interpreter_DeclareParameter(InterpreterRef _Nonnull self, Frame* _Nonnull f, const FunctionParam* _Nonnull p, const FunctionArg* _Nonnull arg)
{
    RunStack* runStack = self->vm->runStack;
    Value val;

    if (p->label && p->type == kValue_Bool) {
        if (arg->flagState != kFlag_Missing || p->defaultExpr == NULL) {
            Value_InitBool(&val, (arg->flagState != kFlag_Missing) ? arg->flag : false);
            return RunStack_DeclareVariable(runStack, 0, NULL, p->name, &val);
        }
    }
    else if (arg->value) {
        return RunStack_DeclareVariable(runStack, 0, NULL, p->name, arg->value);
    }

    if (p->isVarArg) {
        int err = Value_InitArray(&val, NULL, 0);

        if (err == 0) {
            err = RunStack_DeclareVariable(runStack, 0, NULL, p->name, &val);
            Value_Deinit(&val);
        }
        return err;
    }

    // The expression may use the parameters in front of this one. Its value remains on the
    // op-stack until the function returns
    const int err = Interpreter_ArithmeticExpression(self, p->defaultExpr, true);
    if (err != 0) {
        return err;
    }

    const Value* vp = OpStack_GetTos(self->vm->opStack);
    if (vp->type != p->type) {
        Frame_SetError(f, "parameter '$%s': the default value has the wrong type", p->name);
        return ECMDFAILED;
    }
    return RunStack_DeclareVariable(runStack, 0, NULL, p->name, vp);
}

// Runs a function. It has its own scope, which holds the parameters and local variables.
static int Interpreter_CallFunction(void* _Nonnull context, Frame* _Nonnull f, Function* _Nonnull function)
{
    InterpreterRef self = context;
    RunStack* runStack = self->vm->runStack;
    const Interpreter savedState = *self;
    FunctionArg args[MAX_FUNCTION_PARAMS];
    FunctionMark mark;
    int err = 0;

    for (size_t i = 0; i < function->paramCount; i++) {
        const FunctionParam* p = &function->params[i];

        args[i].value = NULL;
        if (p->label && p->type == kValue_Bool) {
            args[i].flagState = kFlag_Missing;
        }
    }
    if (!Frame_ParseArgs(self->vm, f, function->argParams, args)) {
        return 0;
    }

    // The loops of the caller are none of our business
    self->loopNestingCount = 0;
    self->isLoopCaptured = false;
    self->isFunctionCaptured = f->isCaptured;
    self->isInFunction = true;

    RunStack_BeginFunction(runStack, &mark);
    for (size_t i = 0; i < function->paramCount && err == 0; i++) {
        err = Interpreter_DeclareParameter(self, f, &function->params[i], &args[i]);
    }

    if (err == 0) {
        err = Interpreter_ExpressionList(self, &function->body->exprs, false, f->isCaptured);
    }
    if (err == 0 || err == ERETURN) {
        Frame_SetResult(f, OpStack_GetTos(self->vm->opStack));
        err = 0;
    }

    RunStack_EndFunction(runStack, &mark);
    *self = savedState;

    return err;
}

static int Interpreter_Expression(InterpreterRef _Nonnull self, Expression* _Nonnull expr, bool isCaptured)
{
    switch (expr->type) {
        case kExpression_Null:
            return OpStack_PushVoid(self->vm->opStack);

        case kExpression_ArithmeticExpression:
            return Interpreter_ArithmeticExpression(self, AS(expr, ArithmeticExpression)->expr, isCaptured);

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

        case kExpression_Return:
            return Interpreter_ReturnExpression(self, AS(expr, BreakExpression));

        case kExpression_Throw:
            return Interpreter_ThrowExpression(self, AS(expr, BreakExpression));

        default:
            return ENOTIMPL;
    }
}

// Prints the value on top of the op-stack
static void Interpreter_PrintResult(InterpreterRef _Nonnull self)
{
    const Value* rp = OpStack_GetTos(self->vm->opStack);
    FILE* out = self->vm->out;

    switch (rp->type) {
        case kValue_Void:
            break;

        case kValue_Never:
            fputs("No value\n", out);
            break;

        default:
            Value_Write(rp, out);
            fputc('\n', out);
            break;
    }
}

// Called before the result of 'expr', which is on top of the op-stack, is dropped. Tells
// the user about it if this happens in a script, since it is probably a mistake. The
// user is told only once per expression because it may be inside of a loop.
static void Interpreter_WillIgnoreResult(InterpreterRef _Nonnull self, Expression* _Nonnull expr)
{
    const Value* rp = OpStack_GetTos(self->vm->opStack);

    if (!self->vm->isInteractive && rp->type != kValue_Void && !expr->didWarn) {
        expr->didWarn = true;
        fiprintf(stderr, "Warning: line %d: result is ignored.\n", expr->line);
    }
}

static int Interpreter_ExpressionList(InterpreterRef _Nonnull self, ExpressionList* _Nonnull exprList, bool bPrintResults, bool isCaptured)
{
    int err = 0;
    Expression* expr = exprList->exprs;

    if (expr) {
        while (expr) {
            // Only the value of the last expression is passed on
            err = Interpreter_Expression(self, expr, (expr->next == NULL) ? isCaptured : false);
            if ((err == 0 || is_exception(err)) && Foreground_IsInterrupted()) {
                err = EINTERRUPTED;
            }
            if (err != 0) {
                if (is_exception(err) && self->vm->exception.line == 0) {
                    // This is the innermost expression
                    self->vm->exception.line = expr->line;
                }
                break;
            }

            if (bPrintResults) {
                Interpreter_PrintResult(self);
            }

            if (expr->next) {
                // Result of an expression list is the result of the last expression
                Interpreter_WillIgnoreResult(self, expr);
                OpStack_Pop(self->vm->opStack);
            }
            expr = expr->next;
        }
    }
    else {
        // Result of an empty expression list is Void
        err = OpStack_PushVoid(self->vm->opStack);
    }

    return err;
}

static inline int Interpreter_Block(InterpreterRef _Nonnull self, Block* _Nonnull block, bool isCaptured)
{
    int err = 0;

    RunStack_PushScope(self->vm->runStack);
    err = Interpreter_ExpressionList(self, &block->exprs, false, isCaptured);
    RunStack_PopScope(self->vm->runStack);

    return err;
}

// Interprets 'script' and executes all its expressions.
// Declares all functions of the script. So a function may be called before its declaration.
static int Interpreter_DeclareFunctions(InterpreterRef _Nonnull self, Script* _Nonnull script)
{
    Function* fp = script->functions;

    while (fp) {
        const int err = NameTable_DeclareFunction(self->vm->nameTable, script, fp);

        if (err != 0) {
            self->vm->exception.command = strdup(fp->name);
            self->vm->exception.line = fp->line;
            return err;
        }
        fp = fp->next;
    }

    return 0;
}

int Interpreter_Execute(InterpreterRef _Nonnull self, Script* _Nonnull script, ExecuteOptions options)
{
    int err = 0;
    const bool bPushScope = (options & kExecute_PushScope) == kExecute_PushScope;
    const bool bInteractive = (options & kExecute_Interactive) == kExecute_Interactive;

    //Script_Print(script);
    //putchar('\n');

    VM_Begin(self->vm, bInteractive);
    if (bPushScope) {
        RunStack_PushScriptScope(self->vm->runStack);
    }

    err = Interpreter_DeclareFunctions(self, script);
    if (err == 0) {
        err = Interpreter_ExpressionList(self, &script->exprs, bInteractive, false);
    }
    if (err == 0 && script->exprs.lastExpr) {
        Interpreter_WillIgnoreResult(self, script->exprs.lastExpr);
    }

    if (bPushScope) {
        RunStack_PopScope(self->vm->runStack);
    }

    VM_End(self->vm);
    return err;
}

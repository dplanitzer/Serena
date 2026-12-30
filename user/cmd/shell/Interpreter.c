// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "Interpreter.h"
#include "Args.h"
#include "CommandStream.h"
#include "Errors.h"
#include "Glob.h"
#include "Job.h"
#include "Redirector.h"
#include "Stream.h"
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
//   The parameter 'capture' tells an expression whether its value is needed. The
//   output of a command turns into its value in this case. Otherwise it goes to the
//   terminal. The value of a statement is not needed. Neither is the value of an
//   expression in a block, except for the last one if the value of the block is needed.
//
// - Streams:
//   The left side of a pipe is evaluated with kCapture_Stream. Its value may be a stream,
//   which is then read by the command on the right side while it is running. The value may
//   only be a stream if this mode was requested. The value of a loop and everything inside
//   of a 'try' is never a stream, since the errors of a stream show up after the expression
//   that has created it is done.
//
// - Background commands:
//   'expr&' runs on another vcpu with a VM and an interpreter of its own. See Job.h. It
//   belongs to the innermost scope: a 'do' block, the body of a function, an expression with
//   a redirection, another background command, a script or the prompt. A scope waits at its
//   end for its background commands and it stops them if it is left early. If one of them
//   fails then the scope raises the exception. It looks for a failure after every expression,
//   except inside of a 'try': the 'try' would sometimes catch the exception and sometimes
//   not. The scope of the prompt doesn't end before the shell exits.
//

typedef struct LoopState {
    size_t      baseCount;          // Size of the op-stack before the loop
    bool        hasValue;           // The result of the previous iteration is on the op-stack
    bool        isDone;             // The loop body has executed a break
    CaptureMode capture;
    CaptureMode savedLoopCapture;
} LoopState;


static int Interpreter_CompoundString(InterpreterRef _Nonnull self, CompoundString* _Nonnull str);
static int Interpreter_ArithmeticExpression(InterpreterRef _Nonnull self, Arithmetic* _Nonnull expr, CaptureMode capture);
static inline int Interpreter_Block(InterpreterRef _Nonnull self, Block* _Nonnull block, CaptureMode capture);
static int Interpreter_ExpressionList(InterpreterRef _Nonnull self, ExpressionList* _Nonnull exprList, bool bPrintResults, CaptureMode capture);
static int Interpreter_CallFunction(void* _Nonnull context, Frame* _Nonnull f, Function* _Nonnull function);
static int Interpreter_RaiseFileError(InterpreterRef _Nonnull self, const char* _Nullable path, int err);


////////////////////////////////////////////////////////////////////////////////

InterpreterRef _Nonnull Interpreter_Create(VM* _Nonnull vm)
{
    InterpreterRef self = calloc(1, sizeof(Interpreter));

    self->vm = vm;
    vm->functionCallback = Interpreter_CallFunction;
    vm->functionContext = self;

    self->promptScope = malloc(sizeof(JobScope));
    JobScope_Init(self->promptScope, NULL);
    self->promptScope->isPrompt = true;
    self->jobScope = self->promptScope;

    return self;
}

void Interpreter_Destroy(InterpreterRef _Nullable self)
{
    if (self) {
        JobScope_StopAll(self->promptScope, self->vm);
        free(self->promptScope);
        self->promptScope = NULL;

        self->vm->functionCallback = NULL;
        self->vm->functionContext = NULL;
        self->vm = NULL;
        free(self);
    }
}

static void Interpreter_BeginScope(InterpreterRef _Nonnull self, JobScope* _Nonnull scope)
{
    JobScope_Init(scope, self->jobScope);
    self->jobScope = scope;
}

// 'err' is the error with which the scope is left. Returns the error that should be passed on.
static int Interpreter_EndScope(InterpreterRef _Nonnull self, JobScope* _Nonnull scope, int err)
{
    self->jobScope = scope->parent;

    if (scope->jobs) {
        if (err == 0) {
            err = JobScope_Wait(scope, self->vm);
        }
        JobScope_StopAll(scope, self->vm);
    }

    return err;
}

// Pushes the value of $input: what the active function receives from the command to its left
// in a pipe. It is null if there is no such command.
static int Interpreter_PushInput(InterpreterRef _Nonnull self, CaptureMode capture)
{
    Frame* f = self->vm->currentFrame;

    if (f == NULL && self->vm->hasOuterInput) {
        return EBKGINPUT;
    }
    if (f == NULL || f->input == NULL) {
        return OpStack_PushVoid(self->vm->opStack);
    }

    if (f->input->type == kValue_Stream) {
        if (f->isInputTaken) {
            return EINPUTUSED;
        }

        if (capture == kCapture_Stream) {
            f->isInputTaken = true;
        }
        else {
            Value val;
            const int err = Stream_Collect(f->input->u.stream, &val);

            if (err != 0) {
                f->isInputTaken = true;
                return err;
            }

            // The function may use it more than once
            Value_Deinit(f->input);
            *f->input = val;
        }
    }

    return OpStack_Push(self->vm->opStack, f->input);
}

static int Interpreter_PushVariable(InterpreterRef _Nonnull self, VarRef* _Nonnull vref, CaptureMode capture)
{
    if (vref->isInput) {
        return Interpreter_PushInput(self, capture);
    }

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
        case kAtom_EscapedCharacter:
        case kAtom_Integer:
            return OpStack_PushString(self->vm->opStack, Atom_GetString(atom), Atom_GetStringLength(atom));

        case kAtom_DoubleBacktickString:
        case kAtom_DoubleQuoteString:
            return Interpreter_CompoundString(self, atom->u.qstring);

        case kAtom_VariableReference:
            return Interpreter_PushVariable(self, atom->u.vref, kCapture_Value);

        case kAtom_ArithmeticExpression:
            return Interpreter_ArithmeticExpression(self, atom->u.expr, kCapture_Value);

        default:
            return ENOTIMPL;
    }
}

static bool is_unquoted_text(const Atom* _Nonnull atom)
{
    return (atom->type == kAtom_Identifier || atom->type == kAtom_EscapedCharacter || atom->type == kAtom_Integer) ? true : false;
}

// Returns the first atom of the word that follows the one that starts at 'atom'.
static Atom* _Nullable get_next_word(const Atom* _Nonnull atom)
{
    Atom* next = atom->next;

    while (next && !next->hasLeadingWhitespace) {
        next = next->next;
    }
    return next;
}

// Returns true if the unquoted text of the word that starts at 'atom' has a character that is
// special in a pattern.
static bool is_pattern_word(const Atom* _Nonnull atom)
{
    do {
        if (atom->isPattern) {
            return true;
        }
        atom = atom->next;
    } while (atom && !atom->hasLeadingWhitespace);

    return false;
}

// Returns true if there is a difference between the text of the word and its pattern. See
// Interpreter_PushPattern(). A word that is just a quoted string, a variable or an expression
// is a pattern as a whole.
static bool has_literal_text(const Atom* _Nonnull atom)
{
    bool hasUnquoted = false;
    bool hasLiteral = false;

    do {
        if (is_unquoted_text(atom)) {
            hasUnquoted = true;
        }
        if (atom->type != kAtom_Identifier && atom->type != kAtom_Integer) {
            hasLiteral = true;
        }
        atom = atom->next;
    } while (atom && !atom->hasLeadingWhitespace);

    return (hasUnquoted && hasLiteral) ? true : false;
}

// Pushes the word that starts at 'atom' as a pattern. Only the characters of the unquoted text
// are special. Everything else, like the value of a variable, is escaped.
static int Interpreter_PushPattern(InterpreterRef _Nonnull self, Atom* _Nonnull atom)
{
    size_t nAtoms = 0;

    do {
        const int err = Interpreter_CommandFragment(self, atom);
        if (err != 0) {
            return err;
        }

        Value* vp = OpStack_GetTos(self->vm->opStack);
        Value_ToString(vp);
        char* text = Glob_CopyEscaped(Value_GetCharacters(vp), (atom->type != kAtom_Identifier && atom->type != kAtom_Integer) ? true : false);
        Value_Deinit(vp);
        Value_InitCString(vp, text, 0);
        free(text);

        atom = atom->next;
        nAtoms++;
    } while (atom && !atom->hasLeadingWhitespace);

    return Interpreter_ConcatValues(self, nAtoms);
}

// Turns the pattern on top of the op-stack back into the text of the word.
static void Interpreter_PatternToText(InterpreterRef _Nonnull self)
{
    Value* vp = OpStack_GetTos(self->vm->opStack);
    char* text = strdup(Value_GetCharacters(vp));

    Glob_RemoveEscapes(text);
    Value_Deinit(vp);
    Value_InitCString(vp, text, 0);
    free(text);
}

// Replaces the pattern on top of the op-stack with the paths of the files that match it. They
// are not words. It is an error if there is no such file: passing the pattern on would hide a
// mistake and passing nothing is dangerous. E.g. 'list *.txt' would list everything.
static int Interpreter_ExpandPattern(InterpreterRef _Nonnull self, size_t* _Nonnull pOutCount)
{
    OpStack* opStack = self->vm->opStack;
    GlobMatches matches;
    Value pattern;

    Value_InitCopy(&pattern, OpStack_GetTos(opStack));
    OpStack_Pop(opStack);
    GlobMatches_Init(&matches);

    int err = Glob_Find(self->vm, Value_GetCharacters(&pattern), &matches);
    if (err == 0 && matches.count == 0) {
        err = ENOMATCH;
    }
    for (size_t i = 0; i < matches.count && err == 0; i++) {
        if (OpStack_Push(opStack, &matches.values[i]) != 0) {
            err = ETOOMANYMATCHES;
        }
    }
    *pOutCount = matches.count;

    if (err != 0 && err != EINTERRUPTED) {
        Interpreter_RaiseFileError(self, Value_GetCharacters(&pattern), err);
    }

    GlobMatches_Deinit(&matches);
    Value_Deinit(&pattern);
    return err;
}

// Returns true if the command 'name' does the expansion of patterns itself.
static bool Interpreter_TakesPatterns(InterpreterRef _Nonnull self, const char* _Nonnull name)
{
    const Name* np = NameTable_GetName(self->vm->nameTable, name);

    return (np && np->takesPatterns) ? true : false;
}

// Pushes the name of the command and its arguments on the op-stack. A word is made up of
// an atom and all the atoms that follow it without whitespace in between:
//
// - a single variable, expression or quoted string keeps its type
// - unquoted text turns into an integer, bool or null if this doesn't change the text. E.g.
//   'echo 007' still prints 007
// - everything else is a string
//
// A word with a pattern in its unquoted text is replaced with the files that match it. So a
// single word may become more than one argument.
//
// 'input' is the value of the left side if the command is part of a pipe.
static int Interpreter_Command(InterpreterRef _Nonnull self, CommandArithmetic* _Nonnull cmd, CaptureMode capture, Value* _Nullable input)
{
    int err = 0;
    Atom* atom = cmd->atoms;
    bool isForcedExternal = false;
    size_t nWords = 0;

    while (atom) {
        const bool isWord = is_unquoted_text(atom);
        bool isLiteral = true;
        size_t nAtoms = 0;

        // The name of a command is never a pattern
        if (nWords > 0 && (is_pattern_word(atom) || has_literal_text(atom))) {
            const char* name = Value_GetCharacters(OpStack_GetNth(self->vm->opStack, nWords - 1));
            const bool takesPatterns = (!isForcedExternal && Interpreter_TakesPatterns(self, name)) ? true : false;

            if (takesPatterns || is_pattern_word(atom)) {
                size_t nArgs = 1;

                err = Interpreter_PushPattern(self, atom);
                if (err != 0) {
                    return err;
                }

                if (!takesPatterns && Glob_HasWildcard(Value_GetCharacters(OpStack_GetTos(self->vm->opStack)))) {
                    err = Interpreter_ExpandPattern(self, &nArgs);
                    if (err != 0) {
                        return err;
                    }
                }
                else {
                    if (!takesPatterns) {
                        // Just text. E.g. a '[' without a ']'
                        Interpreter_PatternToText(self);
                    }
                    if (isWord) {
                        OpStack_GetTos(self->vm->opStack)->flags |= kValueFlag_Word;
                    }
                }

                nWords += nArgs;
                atom = get_next_word(atom);
                continue;
            }
        }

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

    self->vm->canDetach = (cmd == self->detachable) ? true : false;
    return VM_Call(self->vm, nWords - 1, isForcedExternal, capture, input);
}

// Pushes the path of the file as a string.
static int Interpreter_RedirectionPath(InterpreterRef _Nonnull self, const Redirection* _Nonnull redir)
{
    size_t nAtoms = 0;

    if (is_pattern_word(redir->atoms)) {
        const int err = Interpreter_PushPattern(self, redir->atoms);

        if (err != 0) {
            return err;
        }

        const char* pattern = Value_GetCharacters(OpStack_GetTos(self->vm->opStack));
        if (Glob_HasWildcard(pattern)) {
            return Interpreter_RaiseFileError(self, pattern, EREDIRPATTERN);
        }
        Interpreter_PatternToText(self);
        return 0;
    }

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

static int Interpreter_Redirect(InterpreterRef _Nonnull self, RedirectArithmetic* _Nonnull expr, CaptureMode capture, Value* _Nullable input)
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
        const CaptureMode exprCapture = (isOutput) ? kCapture_None : capture;
        JobScope scope;

        // The files have to stay open until the background commands are done
        Interpreter_BeginScope(self, &scope);

        if (expr->expr->type == kArithmetic_Command) {
            err = Interpreter_Command(self, AS(expr->expr, CommandArithmetic), exprCapture, input);
        }
        else {
            err = Interpreter_ArithmeticExpression(self, expr->expr, exprCapture);
        }
        err = Interpreter_EndScope(self, &scope, err);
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
                err = Interpreter_ArithmeticExpression(self, AS(seg, ArithmeticSegment)->expr, kCapture_Value);
                break;

            case kSegment_VarRef:
                err = Interpreter_PushVariable(self, AS(seg, VarRefSegment)->vref, kCapture_Value);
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
    int err = Interpreter_ArithmeticExpression(self, expr, kCapture_None);
    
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

    err = Interpreter_ArithmeticExpression(self, AS(expr, BinaryArithmetic)->lhs, kCapture_Value);
    if (err == 0) {
        err = Interpreter_ArithmeticExpression(self, AS(expr, BinaryArithmetic)->rhs, kCapture_Value);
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

    err = Interpreter_ArithmeticExpression(self, AS(expr, UnaryArithmetic)->expr, kCapture_Value);
    if (err == 0) {
        err = Value_UnaryOp(OpStack_GetTos(self->vm->opStack), expr->type - kArithmetic_Negative);
    }
    return err;
}

static int Interpreter_IfThen(InterpreterRef _Nonnull self, IfArithmetic* _Nonnull expr, CaptureMode capture)
{
    int err = 0;
    Value* cond_r;

    err = Interpreter_BoolExpression(self, expr->cond, &cond_r);
    if (err == 0) {
        const bool isTrue = cond_r->u.b;

        OpStack_Pop(self->vm->opStack);

        if (isTrue) {
            // Execute the then block
            err = Interpreter_Block(self, expr->thenBlock, capture);
        }
        else {
            // Execute the else block if it exists and push Void otherwise
            if (expr->elseBlock) {
                err = Interpreter_Block(self, expr->elseBlock, capture);
            }
            else {
                err = OpStack_PushVoid(self->vm->opStack);
            }
        }
    }
    return err;
}

static CaptureMode without_stream(CaptureMode capture)
{
    return (capture == kCapture_Stream) ? kCapture_Value : capture;
}

static void Interpreter_BeginLoop(InterpreterRef _Nonnull self, LoopState* _Nonnull ls, CaptureMode capture)
{
    ls->baseCount = OpStack_GetCount(self->vm->opStack);
    ls->hasValue = false;
    ls->isDone = false;
    ls->capture = without_stream(capture);
    ls->savedLoopCapture = self->loopCapture;

    self->loopNestingCount++;
    self->loopCapture = ls->capture;
}

static int Interpreter_EndLoop(InterpreterRef _Nonnull self, const LoopState* _Nonnull ls, int err)
{
    self->loopNestingCount--;
    self->loopCapture = ls->savedLoopCapture;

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
    int err = Interpreter_Block(self, body, ls->capture);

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

static int Interpreter_While(InterpreterRef _Nonnull self, WhileArithmetic* _Nonnull expr, CaptureMode capture)
{
    int err = 0;
    LoopState ls;
    Value* cond_r;

    Interpreter_BeginLoop(self, &ls, capture);
    while (err == 0 && !ls.isDone) {
        // The loop body may be empty
        if (Interrupt_IsRaised(&self->vm->interrupt)) {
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

static int Interpreter_For(InterpreterRef _Nonnull self, ForArithmetic* _Nonnull expr, CaptureMode capture)
{
    LoopState ls;
    ElementReader reader;
    Value element;
    // A pipe is read while the loop is running
    int err = Interpreter_ArithmeticExpression(self, expr->array, kCapture_Stream);

    if (err != 0) {
        return err;
    }

    // The reader has its own copy, which doesn't change if the loop body assigns to the
    // variable that holds the array
    err = ElementReader_Init(&reader, OpStack_GetTos(self->vm->opStack));
    OpStack_Pop(self->vm->opStack);
    if (err != 0) {
        return err;
    }

    Interpreter_BeginLoop(self, &ls, capture);
    while (err == 0 && !ls.isDone) {
        if (Interrupt_IsRaised(&self->vm->interrupt)) {
            err = EINTERRUPTED;
            break;
        }

        err = ElementReader_Next(&reader, &element);
        if (err != 0 || element.type == kValue_Never) {
            break;
        }

        // Every iteration gets a new variable
        RunStack_PushScope(self->vm->runStack);
        (void)RunStack_DeclareVariable(self->vm->runStack, 0, NULL, expr->vref->name, &element);
        Value_Deinit(&element);
        err = Interpreter_LoopBody(self, &ls, expr->body);
        RunStack_PopScope(self->vm->runStack);
    }
    if (err == 0) {
        // Nobody reads the rest after a 'break'
        err = ElementReader_Close(&reader, true);
    }
    ElementReader_Deinit(&reader);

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
        err = Interpreter_ArithmeticExpression(self, ep->expr, kCapture_Value);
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
    int err = Interpreter_ArithmeticExpression(self, expr->lhs, kCapture_Value);

    if (err == 0) {
        err = Interpreter_ArithmeticExpression(self, expr->rhs, kCapture_Value);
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
static int Interpreter_Catch(InterpreterRef _Nonnull self, int err, Block* _Nonnull block, CaptureMode capture)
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
    err = Interpreter_Block(self, block, capture);

    RunStack_PopScope(self->vm->runStack);

    return err;
}

static int Interpreter_Try(InterpreterRef _Nonnull self, TryArithmetic* _Nonnull expr, CaptureMode capture)
{
    const bool isOptional = (expr->super.type == kArithmetic_TryOptional) ? true : false;
    const size_t baseCount = OpStack_GetCount(self->vm->opStack);
    const CaptureMode savedFunctionCapture = self->functionCapture;

    // We wouldn't see the errors of a stream. This includes one that is returned with 'return'
    capture = without_stream(capture);
    self->functionCapture = without_stream(self->functionCapture);
    self->jobScope->tryCount++;
    const int err = (expr->block) ? Interpreter_Block(self, expr->block, capture) : Interpreter_ArithmeticExpression(self, expr->expr, capture);
    self->jobScope->tryCount--;
    self->functionCapture = savedFunctionCapture;

    if (!is_exception(err)) {
        return err;
    }
    if (Interrupt_IsRaised(&self->vm->interrupt)) {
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
        return Interpreter_Catch(self, err, expr->catchBlock, capture);
    }
}

// Executes a pipe. 'a | b | c' is '(a | b) | c'. The left side is started first. The right
// side then pulls the data out of it. An external command on the left side is running from
// the start.
static int Interpreter_Pipeline(InterpreterRef _Nonnull self, BinaryArithmetic* _Nonnull expr, CaptureMode capture)
{
    OpStack* opStack = self->vm->opStack;
    const size_t baseCount = OpStack_GetCount(opStack);
    Value result;

    int err = Interpreter_ArithmeticExpression(self, expr->lhs, kCapture_Stream);
    if (err != 0) {
        return err;
    }

    Value* input = OpStack_GetTos(opStack);
    if (expr->rhs->type == kArithmetic_Redirect) {
        err = Interpreter_Redirect(self, AS(expr->rhs, RedirectArithmetic), capture, input);
    }
    else {
        err = Interpreter_Command(self, AS(expr->rhs, CommandArithmetic), capture, input);
    }

    Value_InitVoid(&result);
    if (err == 0) {
        Value_InitCopy(&result, OpStack_GetTos(opStack));
    }
    OpStack_PopToCount(opStack, baseCount + 1);

    // Nobody reads the rest of the input, unless the result is a stream that still needs it
    if (input->type == kValue_Stream && !Stream_IsShared(input->u.stream)) {
        const int inputErr = Stream_Close(input->u.stream, (err != EINTERRUPTED) ? true : false);

        // The leftmost failure is most likely the reason for the other ones
        if (inputErr != 0 && err != EINTERRUPTED) {
            err = inputErr;
        }
    }
    OpStack_Pop(opStack);

    if (err == 0) {
        err = OpStack_Push(opStack, &result);
    }
    Value_Deinit(&result);

    return err;
}

static int Interpreter_Do(InterpreterRef _Nonnull self, DoArithmetic* _Nonnull expr, CaptureMode capture)
{
    JobScope scope;

    Interpreter_BeginScope(self, &scope);
    const int err = Interpreter_Block(self, expr->block, capture);
    return Interpreter_EndScope(self, &scope, err);
}

static int Interpreter_ArithmeticExpression(InterpreterRef _Nonnull self, Arithmetic* _Nonnull expr, CaptureMode capture)
{
    // Every recursion goes through here. Note that a long chain of operators like
    // 1 + 1 + 1... is nested too: ((1 + 1) + 1)...
    if (is_stack_low(self->vm->stackLimit)) {
        return ETOODEEP;
    }

    switch (expr->type) {
        case kArithmetic_Pipeline:
            return Interpreter_Pipeline(self, AS(expr, BinaryArithmetic), capture);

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
            return Interpreter_ArithmeticExpression(self, AS(expr, UnaryArithmetic)->expr, (capture == kCapture_Stream) ? kCapture_Stream : kCapture_Value);

        case kArithmetic_Positive:
            return Interpreter_ArithmeticExpression(self, AS(expr, UnaryArithmetic)->expr, kCapture_Value);

        case kArithmetic_Negative:
        case kArithmetic_Not:
            return Interpreter_UnaryOp(self, expr);

        case kArithmetic_Literal:
            return OpStack_Push(self->vm->opStack, &AS(expr, LiteralArithmetic)->value);

        case kArithmetic_CompoundString:
            return Interpreter_CompoundString(self, AS(expr, CompoundStringArithmetic)->string);

        case kArithmetic_VarRef:
            return Interpreter_PushVariable(self, AS(expr, VarRefArithmetic)->vref, capture);
            
        case kArithmetic_Command:
            return Interpreter_Command(self, AS(expr, CommandArithmetic), capture, NULL);

        case kArithmetic_If:
            return Interpreter_IfThen(self, AS(expr, IfArithmetic), capture);

        case kArithmetic_While:
            return Interpreter_While(self, AS(expr, WhileArithmetic), capture);

        case kArithmetic_For:
            return Interpreter_For(self, AS(expr, ForArithmetic), capture);

        case kArithmetic_Do:
            return Interpreter_Do(self, AS(expr, DoArithmetic), capture);

        case kArithmetic_Redirect:
            return Interpreter_Redirect(self, AS(expr, RedirectArithmetic), capture, NULL);

        case kArithmetic_Array:
        case kArithmetic_Dictionary:
            return Interpreter_Array(self, AS(expr, ArrayArithmetic));

        case kArithmetic_Index:
            return Interpreter_Index(self, AS(expr, BinaryArithmetic));

        case kArithmetic_Try:
        case kArithmetic_TryOptional:
            return Interpreter_Try(self, AS(expr, TryArithmetic), capture);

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
                err = Interpreter_ArithmeticExpression(self, AS(lvalue, BinaryArithmetic)->rhs, kCapture_Value);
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

    if (lvref->isInput) {
        return ERESERVED;
    }

    Variable* lvar;
    err = RunStack_GetMutableVariable(self->vm->runStack, lvref->scope, lvref->name, &lvar);
    if (err != 0) {
        return err;
    }

    err = Interpreter_ArithmeticExpression(self, stmt->rvalue, kCapture_Value);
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
    
    err = Interpreter_ArithmeticExpression(self, decl->expr, kCapture_Value);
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
        err = Interpreter_ArithmeticExpression(self, AS(expr->expr, Arithmetic), self->loopCapture);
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

    const int err = (expr->expr) ? Interpreter_ArithmeticExpression(self, expr->expr, self->functionCapture) : OpStack_PushVoid(self->vm->opStack);

    return (err == 0) ? ERETURN : err;
}

// Raises an exception that is described by a string. It looks like the current function has
// failed.
static int Interpreter_ThrowExpression(InterpreterRef _Nonnull self, BreakExpression* _Nonnull expr)
{
    const int err = Interpreter_ArithmeticExpression(self, expr->expr, kCapture_Value);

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
    const int err = Interpreter_ArithmeticExpression(self, p->defaultExpr, kCapture_Value);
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
    JobScope scope;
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
    self->loopCapture = kCapture_None;
    self->functionCapture = f->capture;
    self->isInFunction = true;
    self->script = function->script;

    RunStack_BeginFunction(runStack, &mark);
    Interpreter_BeginScope(self, &scope);
    for (size_t i = 0; i < function->paramCount && err == 0; i++) {
        err = Interpreter_DeclareParameter(self, f, &function->params[i], &args[i]);
    }

    if (err == 0) {
        err = Interpreter_ExpressionList(self, &function->body->exprs, false, f->capture);
    }
    err = Interpreter_EndScope(self, &scope, err);
    if (err == 0 || err == ERETURN) {
        Frame_SetResult(f, OpStack_GetTos(self->vm->opStack));
        err = 0;
    }

    RunStack_EndFunction(runStack, &mark);
    *self = savedState;

    return err;
}

static int Interpreter_Expression(InterpreterRef _Nonnull self, Expression* _Nonnull expr, CaptureMode capture)
{
    switch (expr->type) {
        case kExpression_Null:
            return OpStack_PushVoid(self->vm->opStack);

        case kExpression_ArithmeticExpression:
            return Interpreter_ArithmeticExpression(self, AS(expr, ArithmeticExpression)->expr, capture);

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

// Starts a background command. Its value is Void.
static int Interpreter_BackgroundExpression(InterpreterRef _Nonnull self, Expression* _Nonnull expr)
{
    const int err = JobScope_StartJob(self->jobScope, self->vm, self->script, expr);

    return (err == 0) ? OpStack_PushVoid(self->vm->opStack) : err;
}

// Raises the exception of a background command of the current scope if one has failed.
static int Interpreter_CheckBackground(InterpreterRef _Nonnull self)
{
    JobScope* scope = self->jobScope;

    return (scope->jobs && scope->tryCount == 0 && !scope->isPrompt) ? JobScope_TakeFailure(scope, self->vm) : 0;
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

static int Interpreter_ExpressionList(InterpreterRef _Nonnull self, ExpressionList* _Nonnull exprList, bool bPrintResults, CaptureMode capture)
{
    int err = 0;
    Expression* expr = exprList->exprs;

    if (expr) {
        while (expr) {
            // Only the value of the last expression is passed on
            if (expr->isAsync) {
                err = Interpreter_BackgroundExpression(self, expr);
            }
            else {
                err = Interpreter_Expression(self, expr, (expr->next == NULL) ? capture : kCapture_None);
            }
            if (err == 0) {
                err = Interpreter_CheckBackground(self);
            }
            if ((err == 0 || is_exception(err)) && Interrupt_IsRaised(&self->vm->interrupt)) {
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

static inline int Interpreter_Block(InterpreterRef _Nonnull self, Block* _Nonnull block, CaptureMode capture)
{
    int err = 0;

    RunStack_PushScope(self->vm->runStack);
    err = Interpreter_ExpressionList(self, &block->exprs, false, capture);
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

// Returns the command for which the shell waits if the whole script is a single command or pipe.
// We are not able to leave the middle of anything else.
static CommandArithmetic* _Nullable get_detachable_command(const Script* _Nonnull script)
{
    Expression* expr = script->exprs.exprs;

    if (expr == NULL || expr->next || expr->isAsync || expr->type != kExpression_ArithmeticExpression) {
        return NULL;
    }

    Arithmetic* arith = AS(expr, ArithmeticExpression)->expr;
    for (;;) {
        switch (arith->type) {
            case kArithmetic_Command:
                return AS(arith, CommandArithmetic);

            case kArithmetic_Pipeline:
                arith = AS(arith, BinaryArithmetic)->rhs;
                break;

            case kArithmetic_Redirect:
                arith = AS(arith, RedirectArithmetic)->expr;
                break;

            default:
                return NULL;
        }
    }
}

// Turns the command that the user has suspended with Ctrl-Z into a job.
static int Interpreter_AdoptDetachedCommand(InterpreterRef _Nonnull self, Script* _Nonnull script)
{
    Stream* stream = self->vm->detachedStream;
    bool isDetached;

    self->vm->detachedStream = NULL;
    int err = JobScope_AdoptCommand(self->promptScope, self->vm, script, script->exprs.exprs, stream);
    if (err != 0) {
        // Better than to lose the command
        fiprintf(stderr, "Error: can not suspend the command: %s.\n", shell_strerror(err));
        CommandStream_Resume(stream);
        err = CommandStream_Run(stream, false, &isDetached);
        Stream_Release(stream);
    }

    return err;
}

int Interpreter_Execute(InterpreterRef _Nonnull self, Script* _Nonnull script, ExecuteOptions options)
{
    int err = 0;
    const bool bPushScope = (options & kExecute_PushScope) == kExecute_PushScope;
    const bool bInteractive = (options & kExecute_Interactive) == kExecute_Interactive;
    JobScope scope;

    //Script_Print(script);
    //putchar('\n');

    VM_Begin(self->vm, bInteractive);
    if (bPushScope) {
        RunStack_PushScriptScope(self->vm->runStack);
        Interpreter_BeginScope(self, &scope);
    }
    self->script = script;
    self->detachable = (bInteractive) ? get_detachable_command(script) : NULL;

    err = Interpreter_DeclareFunctions(self, script);
    if (err == 0) {
        err = Interpreter_ExpressionList(self, &script->exprs, bInteractive, kCapture_None);
    }
    if (self->vm->detachedStream) {
        const int adoptErr = Interpreter_AdoptDetachedCommand(self, script);

        err = (err == 0) ? adoptErr : err;
    }
    if (err == 0 && script->exprs.lastExpr) {
        Interpreter_WillIgnoreResult(self, script->exprs.lastExpr);
    }

    if (bPushScope) {
        err = Interpreter_EndScope(self, &scope, err);
        RunStack_PopScope(self->vm->runStack);
    }
    self->script = NULL;
    self->detachable = NULL;

    VM_End(self->vm);
    return err;
}

int Interpreter_ExecuteBackground(InterpreterRef _Nonnull self, Script* _Nonnull script, struct Expression* _Nonnull expr)
{
    JobScope scope;

    VM_Begin(self->vm, self->vm->isInteractive);
    self->script = script;

    Interpreter_BeginScope(self, &scope);
    int err = Interpreter_ArithmeticExpression(self, AS(expr, ArithmeticExpression)->expr, kCapture_None);
    err = Interpreter_EndScope(self, &scope, err);

    if ((err == 0 || is_exception(err)) && Interrupt_IsRaised(&self->vm->interrupt)) {
        err = EINTERRUPTED;
    }
    if (err == 0) {
        Interpreter_WillIgnoreResult(self, expr);
    }
    else if (is_exception(err) && self->vm->exception.line == 0) {
        self->vm->exception.line = expr->line;
    }

    VM_End(self->vm);
    return err;
}

static bool Interpreter_IsExternalName(InterpreterRef _Nonnull self, const Atom* _Nonnull firstAtom)
{
    const Atom* atom = firstAtom;
    size_t len = 0;

    do {
        switch (atom->type) {
            case kAtom_BacktickString:
                return true;

            case kAtom_SingleQuoteString:
            case kAtom_Identifier:
            case kAtom_EscapedCharacter:
            case kAtom_Integer:
                len += Atom_GetStringLength(atom);
                break;

            default:
                return false;
        }
        atom = atom->next;
    } while (atom && !atom->hasLeadingWhitespace);

    char* name = malloc(len + 1);
    *name = '\0';
    for (const Atom* ap = firstAtom; ap != atom; ap = ap->next) {
        strcat(name, Atom_GetString(ap));
    }
    const bool r = (NameTable_GetName(self->vm->nameTable, name) == NULL) ? true : false;
    free(name);

    return r;
}

bool Interpreter_IsExternalCommand(InterpreterRef _Nonnull self, const struct Expression* _Nonnull expr)
{
    if (expr->type != kExpression_ArithmeticExpression) {
        return false;
    }

    const Arithmetic* arith = AS(expr, ArithmeticExpression)->expr;
    for (;;) {
        // The left side of a pipe may be another pipe. The right side is always a command
        const Arithmetic* cmd = (arith->type == kArithmetic_Pipeline) ? AS(arith, BinaryArithmetic)->rhs : arith;

        if (cmd->type == kArithmetic_Redirect) {
            cmd = AS(cmd, RedirectArithmetic)->expr;
        }
        if (cmd->type == kArithmetic_Pipeline && cmd != arith) {
            // The output of a whole pipe is redirected
            arith = cmd;
            continue;
        }
        if (cmd->type != kArithmetic_Command || !Interpreter_IsExternalName(self, AS(cmd, CommandArithmetic)->atoms)) {
            return false;
        }
        if (arith->type != kArithmetic_Pipeline) {
            return true;
        }
        arith = AS(arith, BinaryArithmetic)->lhs;
    }
}

void Interpreter_ReportJobs(InterpreterRef _Nonnull self)
{
    JobScope_ReportEnded(self->promptScope);
}

void Interpreter_StopBackground(InterpreterRef _Nonnull self)
{
    for (JobScope* scope = self->jobScope; scope; scope = scope->parent) {
        JobScope_StopAll(scope, self->vm);
    }
}

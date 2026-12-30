// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "Parser.h"
#include "Utilities.h"
#include <assert.h>
#include <ctype.h>
#include <stdbool.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>


#define peek(__id) (Lexer_GetToken(&self->lexer)->id == (__id))
#define consume() Lexer_ConsumeToken(&self->lexer)

#define match(__id) Parser_Match(self, __id)
#define matchAndSwitchMode(__id, __mode) Parser_MatchAndSwitchMode(self, __id, __mode)

static int Parser_VarReference(Parser* _Nonnull self, VarRef* _Nullable * _Nonnull pOutVarRef);
static int Parser_EscapedArithmeticExpression(Parser* _Nonnull self, Arithmetic* _Nullable * _Nonnull pOutExpr);
static int Parser_ParenthesizedArithmeticExpression(Parser* _Nonnull self, Arithmetic* _Nullable * _Nonnull pOutExpr);
static int Parser_ArithmeticExpression(Parser* _Nonnull self, Arithmetic* _Nullable * _Nonnull _Nonnull pOutExpr);
static int Parser_Block(Parser* _Nonnull self, Block* _Nullable * _Nonnull pOutBlock);
static int Parser_HeaderExpression(Parser* _Nonnull self, Arithmetic* _Nullable * _Nonnull pOutExpr);


Parser* _Nonnull Parser_Create(void)
{
    Parser* self = calloc(1, sizeof(Parser));

    Lexer_Init(&self->lexer);
    return self;
}

void Parser_Destroy(Parser* _Nullable self)
{
    if (self) {
        Lexer_Deinit(&self->lexer);
        self->allocator = NULL;
        self->constantsPool = NULL;

        free(self);
    }
}

static int Parser_Match(Parser* _Nonnull self, TokenId id)
{
    const Token* t = Lexer_GetToken(&self->lexer);

    if (t->id == id) {
        Lexer_ConsumeToken(&self->lexer);
        return 0;
    }
    else {
        return ESYNTAX;
    }
}

static int Parser_MatchAndSwitchMode(Parser* _Nonnull self, TokenId id, LexerMode mode)
{
    if (Lexer_GetToken(&self->lexer)->id != id) {
        return ESYNTAX;
    }
    Lexer_SetMode(&self->lexer, mode);
    Lexer_ConsumeToken(&self->lexer);
    return 0;
}


//
// doubleQuotedString
//     : DOUBLE_QUOTE 
//         ( STRING_SEGMENT(dq_mode)
//         | ESCAPE_SEQUENCE(dq_mode)
//         | escapedArithmeticExpression(dq_mode)
//         | VAR_NAME(dq_mode)
//       )* DOUBLE_QUOTE(dq_mode)
//     ;
static int Parser_CompoundString(Parser* _Nonnull self, bool isBacktick, CompoundString* _Nullable * _Nonnull pOutStr)
{
    int err = 0;
    CompoundString* str = NULL;
    Segment* seg = NULL;
    TokenId quoteToken = (isBacktick) ? kToken_DoubleBacktick : kToken_DoubleQuote;
    const LexerMode savedMode = Lexer_GetMode(&self->lexer);
    LexerMode lexerMode = (isBacktick) ? kLexerMode_DoubleBacktick : kLexerMode_DoubleQuote;
    Value v;
    bool done = false;

    err = matchAndSwitchMode(quoteToken, lexerMode);
    if (err != 0) {
        goto catch;
    }
    str = CompoundString_Create(self->allocator);

    while(!done) {
        const Token* t = Lexer_GetToken(&self->lexer);

        switch (t->id) {
            case kToken_StringSegment:
                ConstantsPool_GetStringValue(self->constantsPool, t->u.string, t->length, &v);
                seg = Segment_CreateLiteral(self->allocator, kSegment_String, &v);
                consume();
                break;

            case kToken_EscapeSequence:
                if (t->isIncomplete) {
                    err = ESYNTAX;
                    goto catch;
                }
                ConstantsPool_GetStringValue(self->constantsPool, t->u.string, t->length, &v);
                seg = Segment_CreateLiteral(self->allocator, kSegment_EscapeSequence, &v);
                consume();
                break;

            case kToken_EscapedExpression: {
                Arithmetic* expr = NULL;
                err = Parser_EscapedArithmeticExpression(self, &expr);
                if (err != 0) {
                    goto catch;
                }
                seg = Segment_CreateArithmeticExpression(self->allocator, expr);
                break;
            }

            case kToken_VariableName: {
                VarRef* vref = NULL;
                err = Parser_VarReference(self, &vref);
                if (err != 0) {
                    goto catch;
                }
                seg = Segment_CreateVarRef(self->allocator, vref);
                break;
            }

            default:
                if (t->id == quoteToken) {
                    done = true;
                    break;
                }
                err = ESYNTAX;
                goto catch;
        }

        if (seg) {
            CompoundString_AddSegment(str, seg);
            seg = NULL;
        }
    }
    Lexer_SetMode(&self->lexer, savedMode);
    consume();

    *pOutStr = str;
    return 0;

catch:
    Lexer_SetMode(&self->lexer, savedMode);
    *pOutStr = NULL;
    return err;
}

//
// escapedArithmeticExpression
//     : ESCAPED_EXPRESSION arithmeticExpression CLOSE_PARA
//     ;
static int Parser_EscapedArithmeticExpression(Parser* _Nonnull self, Arithmetic* _Nullable * _Nonnull pOutExpr)
{
    int err = 0;
    LexerMode savedMode = Lexer_GetMode(&self->lexer);
    Arithmetic* expr = NULL;

    err = matchAndSwitchMode(kToken_EscapedExpression, kLexerMode_Default);
    if (err != 0) {
        goto catch;
    }
    err = Parser_ArithmeticExpression(self, &expr);
    if (err != 0) {
        goto catch;
    }
    err = matchAndSwitchMode(kToken_ClosingParenthesis, savedMode);
    if (err != 0) {
        goto catch;
    }

    *pOutExpr = expr;
    return 0;

catch:
    Lexer_SetMode(&self->lexer, savedMode);
    *pOutExpr = NULL;
    return err;
}

//
// parenthesizedArithmeticExpression
//     : OPEN_PARA arithmeticExpression CLOSE_PARA
//     ;
static int Parser_ParenthesizedArithmeticExpression(Parser* _Nonnull self, Arithmetic* _Nullable * _Nonnull pOutExpr)
{
    int err = 0;
    const LexerMode savedMode = Lexer_GetMode(&self->lexer);
    Arithmetic* expr = NULL;

    err = matchAndSwitchMode(kToken_OpeningParenthesis, kLexerMode_Default);
    if (err != 0) {
        goto catch;
    }
    err = Parser_ArithmeticExpression(self, &expr);
    if (err != 0) {
        goto catch;
    }
    err = matchAndSwitchMode(kToken_ClosingParenthesis, savedMode);
    if (err != 0) {
        goto catch;
    }

    *pOutExpr = expr;
    return 0;

catch:
    *pOutExpr = NULL;
    return err;
}

//
// arrayLiteral
//     : OPEN_BRACKET (arithmeticExpression (COMMA arithmeticExpression)* COMMA?)? CLOSE_BRACKET
//     ;
static int Parser_ArrayLiteral(Parser* _Nonnull self, Arithmetic* _Nullable * _Nonnull pOutExpr)
{
    int err = 0;
    const LexerMode savedMode = Lexer_GetMode(&self->lexer);
    Arithmetic* array = Arithmetic_CreateArray(self->allocator, Lexer_GetToken(&self->lexer)->hasLeadingWhitespace, kArithmetic_Array);
    Arithmetic* expr = NULL;

    err = matchAndSwitchMode(kToken_OpeningBracket, kLexerMode_Literal);
    if (err != 0) {
        goto catch;
    }

    while (!peek(kToken_ClosingBracket)) {
        err = Parser_ArithmeticExpression(self, &expr);
        if (err != 0) {
            goto catch;
        }
        ArrayArithmetic_AddElement(AS(array, ArrayArithmetic), self->allocator, expr);

        if (!peek(kToken_Comma)) {
            break;
        }
        consume();
    }

    err = matchAndSwitchMode(kToken_ClosingBracket, savedMode);
    if (err != 0) {
        goto catch;
    }

    *pOutExpr = array;
    return 0;

catch:
    *pOutExpr = NULL;
    return err;
}

//
// dictionaryEntry
//     : arithmeticExpression COLON arithmeticExpression
//     ;
//
// dictionaryLiteral
//     : OPEN_BRACE (dictionaryEntry (COMMA dictionaryEntry)* COMMA?)? CLOSE_BRACE
//     ;
static int Parser_DictionaryLiteral(Parser* _Nonnull self, Arithmetic* _Nullable * _Nonnull pOutExpr)
{
    int err = 0;
    const LexerMode savedMode = Lexer_GetMode(&self->lexer);
    Arithmetic* dict = Arithmetic_CreateArray(self->allocator, Lexer_GetToken(&self->lexer)->hasLeadingWhitespace, kArithmetic_Dictionary);
    Arithmetic* expr = NULL;

    err = matchAndSwitchMode(kToken_OpeningBrace, kLexerMode_Literal);
    if (err != 0) {
        goto catch;
    }

    while (!peek(kToken_ClosingBrace)) {
        err = Parser_ArithmeticExpression(self, &expr);
        if (err != 0) {
            goto catch;
        }
        ArrayArithmetic_AddElement(AS(dict, ArrayArithmetic), self->allocator, expr);

        err = match(kToken_Colon);
        if (err != 0) {
            goto catch;
        }

        err = Parser_ArithmeticExpression(self, &expr);
        if (err != 0) {
            goto catch;
        }
        ArrayArithmetic_AddElement(AS(dict, ArrayArithmetic), self->allocator, expr);

        if (!peek(kToken_Comma)) {
            break;
        }
        consume();
    }

    err = matchAndSwitchMode(kToken_ClosingBrace, savedMode);
    if (err != 0) {
        goto catch;
    }

    *pOutExpr = dict;
    return 0;

catch:
    *pOutExpr = NULL;
    return err;
}

//
// indices
//     : (OPEN_BRACKET arithmeticExpression CLOSE_BRACKET)*
//     ;
//
// There must be no whitespace in front of a bracket. Replaces 'pInOutExpr' with an
// expression that applies the indices to it.
static int Parser_Indices(Parser* _Nonnull self, Arithmetic* _Nonnull * _Nonnull pInOutExpr)
{
    const LexerMode savedMode = Lexer_GetMode(&self->lexer);

    while (peek(kToken_OpeningBracket) && !Lexer_GetToken(&self->lexer)->hasLeadingWhitespace) {
        Arithmetic* idx = NULL;
        int err = matchAndSwitchMode(kToken_OpeningBracket, kLexerMode_Literal);

        if (err == 0) {
            err = Parser_ArithmeticExpression(self, &idx);
        }
        if (err == 0) {
            err = matchAndSwitchMode(kToken_ClosingBracket, savedMode);
        }
        if (err != 0) {
            return err;
        }

        *pInOutExpr = Arithmetic_CreateBinary(self->allocator, (*pInOutExpr)->hasLeadingWhitespace, kArithmetic_Index, *pInOutExpr, idx);
    }

    return 0;
}

//
// varReference
//     : VAR_NAME
//     ;
static int Parser_VarReference(Parser* _Nonnull self, VarRef* _Nullable * _Nonnull pOutVarRef)
{
    int err = 0;
    const Token* t = Lexer_GetToken(&self->lexer);

    if (t->id != kToken_VariableName) {
        err = ESYNTAX;
        goto catch;
    }

    *pOutVarRef = VarRef_Create(self->allocator, t->u.string);
    if ((*pOutVarRef)->isInput) {
        self->usesInput = true;
    }
    consume();
    return 0;

catch:
    *pOutVarRef = NULL;
    return err;
}

static const char* _Nonnull get_op2_token_string(TokenId id)
{
    switch (id) {
        case kToken_EqualEqual:         return "==";
        case kToken_GreaterEqual:       return ">=";
        case kToken_LessEqual:          return "<=";
        case kToken_NotEqual:           return "!=";
        default:                        abort(); break;
    }
}

//
// commandPrimaryFragment
//     : SINGLE_BACKTICK_STRING
//         | SLASH
//         | IDENTIFIER
//         | doubleBacktickString
//         ;
//     ;
static int Parser_CommandPrimaryFragment(Parser* _Nonnull self, Atom* _Nullable * _Nonnull pOutAtom)
{
    int err = 0;
    const Token* t = Lexer_GetToken(&self->lexer);
    const bool hasLeadingWhitespace = t->hasLeadingWhitespace;

    *pOutAtom = NULL;

    switch (t->id) {
        case kToken_BacktickString:
            if (t->isIncomplete) {
                err = ESYNTAX;
                goto catch;
            }
            *pOutAtom = Atom_CreateWithString(self->allocator, kAtom_BacktickString, t->u.string, t->length, hasLeadingWhitespace);
            consume();
            break;

        case kToken_DoubleBacktick: {
            CompoundString* str = NULL;
            err = Parser_CompoundString(self, true, &str);
            if (err != 0) {
                goto catch;
            }
            *pOutAtom = Atom_CreateWithCompoundString(self->allocator, kAtom_DoubleBacktickString, str, hasLeadingWhitespace);
            break;
        }

        case kToken_Slash:
            *pOutAtom = Atom_CreateWithCharacter(self->allocator, kAtom_Identifier, t->id, hasLeadingWhitespace);
            consume();
            break;

        case kToken_Identifier:
            if (t->isIncomplete) {
                err = ESYNTAX;
                goto catch;
            }
            *pOutAtom = Atom_CreateWithString(self->allocator, (t->isEscaped) ? kAtom_EscapedCharacter : kAtom_Identifier, t->u.string, t->length, hasLeadingWhitespace);
            consume();
            break;

        default:
            break;
    }

catch:
    return err;
}

//
// commandSecondaryFragment
//     : IDENTIFIER
//     | BREAK
//     | CATCH
//     | CONTINUE
//     | DO
//     | ELSE
//     | FALSE
//     | FOR
//     | FUN
//     | IF
//     | INTERNAL
//     | LET
//     | NULL
//     | VAR
//     | WHILE
//     | PUBLIC
//     | RETURN
//     | THROW
//     | TRUE
//     | ASSIGNMENT
//     | PERCENT
//     | PLUS
//     | MINUS
//     | ASTERISK
//     | SLASH
//     | EQEQ
//     | NOEQ
//     | LEEQ
//     | GREQ
//     | VAR_NAME
//     | SINGLE_BACKTICK_STRING
//     | doubleBacktickString
//     | literal
//     | (VAR_NAME | parenthesizedArithmeticExpression | arrayLiteral | dictionaryLiteral) indices
//     ;
static int Parser_CommandSecondaryFragment(Parser* _Nonnull self, Atom* _Nullable * _Nonnull pOutAtom)
{
    int err = 0;
    const Token* t = Lexer_GetToken(&self->lexer);
    const bool hasLeadingWhitespace = t->hasLeadingWhitespace;

    *pOutAtom = NULL;

    switch (t->id) {
        case kToken_Assignment:
        case kToken_Asterisk:
        case kToken_Bang:
        case kToken_Minus:
        case kToken_Percent:
        case kToken_Plus:
        case kToken_Slash:
            *pOutAtom = Atom_CreateWithCharacter(self->allocator, kAtom_Identifier, t->id, hasLeadingWhitespace);
            consume();
            break;

        case kToken_EqualEqual:
        case kToken_GreaterEqual:
        case kToken_LessEqual:
        case kToken_NotEqual:
            *pOutAtom = Atom_CreateWithString(self->allocator, kAtom_Identifier, get_op2_token_string(t->id), 2, hasLeadingWhitespace);
            consume();
            break;

        case kToken_BacktickString:
            if (t->isIncomplete) {
                err = ESYNTAX;
                goto catch;
            }
            *pOutAtom = Atom_CreateWithString(self->allocator, kAtom_BacktickString, t->u.string, t->length, hasLeadingWhitespace);
            consume();
            break;

        case kToken_DoubleBacktick: {
            CompoundString* str = NULL;
            err = Parser_CompoundString(self, true, &str);
            if (err != 0) {
                goto catch;
            }
            *pOutAtom = Atom_CreateWithCompoundString(self->allocator, kAtom_DoubleBacktickString, str, hasLeadingWhitespace);
            break;
        }

        case kToken_SingleQuoteString:
            if (t->isIncomplete) {
                err = ESYNTAX;
                goto catch;
            }
            *pOutAtom = Atom_CreateWithString(self->allocator, kAtom_SingleQuoteString, t->u.string, t->length, hasLeadingWhitespace);
            consume();
            break;

        case kToken_DoubleQuote: {
            CompoundString* str = NULL;
            err = Parser_CompoundString(self, t->id == kToken_DoubleBacktick, &str);
            if (err != 0) {
                goto catch;
            }
            *pOutAtom = Atom_CreateWithCompoundString(self->allocator, kAtom_DoubleQuoteString, str, hasLeadingWhitespace);
            break;
        }

        case kToken_Integer:
            *pOutAtom = Atom_CreateWithString(self->allocator, kAtom_Integer, t->text, t->length, hasLeadingWhitespace);
            consume();
            break;

        case kToken_Identifier:
        case kToken_Break:
        case kToken_Catch:
        case kToken_Continue:
        case kToken_Do:
        case kToken_Else:
        case kToken_False:
        case kToken_For:
        case kToken_Fun:
        case kToken_If:
        case kToken_Internal:
        case kToken_Let:
        case kToken_Null:
        case kToken_Public:
        case kToken_Return:
        case kToken_Throw:
        case kToken_True:
        case kToken_Try:
        case kToken_TryOptional:
        case kToken_Var:
        case kToken_While:
            if (t->isIncomplete) {
                err = ESYNTAX;
                goto catch;
            }
            *pOutAtom = Atom_CreateWithString(self->allocator, (t->isEscaped) ? kAtom_EscapedCharacter : kAtom_Identifier, t->u.string, t->length, hasLeadingWhitespace);
            consume();
            break;

        case kToken_OpeningParenthesis: {
            Arithmetic* expr = NULL;
            err = Parser_ParenthesizedArithmeticExpression(self, &expr);
            if (err != 0) {
                goto catch;
            }
            err = Parser_Indices(self, &expr);
            if (err != 0) {
                goto catch;
            }
            *pOutAtom = Atom_CreateWithArithmeticExpression(self->allocator, expr, hasLeadingWhitespace);
            break;
        }

        case kToken_OpeningBracket: {
            if (!hasLeadingWhitespace) {
                // Just text. E.g. 5[a] or "foo"[1]
                *pOutAtom = Atom_CreateWithCharacter(self->allocator, kAtom_Identifier, t->id, hasLeadingWhitespace);
                consume();
                break;
            }

            Arithmetic* expr = NULL;
            err = Parser_ArrayLiteral(self, &expr);
            if (err != 0) {
                goto catch;
            }
            err = Parser_Indices(self, &expr);
            if (err != 0) {
                goto catch;
            }
            *pOutAtom = Atom_CreateWithArithmeticExpression(self->allocator, expr, hasLeadingWhitespace);
            break;
        }

        case kToken_OpeningBrace: {
            if (!hasLeadingWhitespace || Lexer_GetMode(&self->lexer) == kLexerMode_Header) {
                // The command ends here. A block follows if this is a header
                break;
            }

            Arithmetic* expr = NULL;
            err = Parser_DictionaryLiteral(self, &expr);
            if (err != 0) {
                goto catch;
            }
            err = Parser_Indices(self, &expr);
            if (err != 0) {
                goto catch;
            }
            *pOutAtom = Atom_CreateWithArithmeticExpression(self->allocator, expr, hasLeadingWhitespace);
            break;
        }

        case kToken_VariableName: {
            VarRef* vref = NULL;
            err = Parser_VarReference(self, &vref);
            if (err != 0) {
                goto catch;
            }

            if (peek(kToken_OpeningBracket) && !Lexer_GetToken(&self->lexer)->hasLeadingWhitespace) {
                Arithmetic* expr = Arithmetic_CreateVarRef(self->allocator, hasLeadingWhitespace, vref);

                err = Parser_Indices(self, &expr);
                if (err != 0) {
                    goto catch;
                }
                *pOutAtom = Atom_CreateWithArithmeticExpression(self->allocator, expr, hasLeadingWhitespace);
            }
            else {
                *pOutAtom = Atom_CreateWithVarRef(self->allocator, vref, hasLeadingWhitespace);
            }
            break;
        }

        default:
            break;
    }

catch:
    return err;
}

// Returns true if a redirection starts at the current token. 'err' and 'all' are only
// special if they are a word of their own that is directly followed by a '>'.
static bool Parser_IsRedirection(Parser* _Nonnull self)
{
    const Token* t = Lexer_GetToken(&self->lexer);

    switch (t->id) {
        case kToken_Less:
        case kToken_Greater:
            return true;

        case kToken_Identifier:
            return (t->hasLeadingWhitespace && (!strcmp(t->u.string, "err") || !strcmp(t->u.string, "all"))
                && Lexer_IsFollowedByGreater(&self->lexer)) ? true : false;

        default:
            return false;
    }
}

//
// redirection
//     : (LESS | ('err' | 'all')? GREATER GREATER?) commandSecondaryFragment+
//     ;
static int Parser_Redirection(Parser* _Nonnull self, RedirectArithmetic* _Nonnull expr)
{
    const Token* t = Lexer_GetToken(&self->lexer);
    uint8_t streams = kStream_Out;
    bool isAppend = false;

    if (t->id == kToken_Less) {
        streams = kStream_In;
    }
    else if (t->id == kToken_Identifier) {
        streams = (t->u.string[0] == 'e') ? kStream_Err : (kStream_Out | kStream_Err);
        consume();
    }
    consume();

    if (streams != kStream_In && peek(kToken_Greater) && !Lexer_GetToken(&self->lexer)->hasLeadingWhitespace) {
        isAppend = true;
        consume();
    }

    if ((expr->streams & streams) != 0) {
        return EREDIRTWICE;
    }
    if (peek(kToken_GreaterEqual) || peek(kToken_LessEqual)) {
        return ESYNTAX;
    }


    // The path is a single word
    Redirection* rp = RedirectArithmetic_AddRedirection(expr, self->allocator, streams, isAppend);
    do {
        Atom* atom;
        const int err = Parser_CommandSecondaryFragment(self, &atom);

        if (err != 0) {
            return err;
        }
        if (atom == NULL) {
            break;
        }
        Redirection_AddAtom(rp, atom);
    } while (!Lexer_GetToken(&self->lexer)->hasLeadingWhitespace);

    return (rp->atoms) ? 0 : ESYNTAX;
}

// Parses the redirections that follow a command or a do block, if there are any.
static int Parser_Redirections(Parser* _Nonnull self, Arithmetic* _Nonnull * _Nonnull pInOutExpr)
{
    Atom* atom;

    if (!Parser_IsRedirection(self)) {
        return 0;
    }
    if (Lexer_GetMode(&self->lexer) == kLexerMode_Header) {
        // This is most likely supposed to be a comparison. E.g. 'if count $a > 10 {'
        return EREDIRCOND;
    }

    Arithmetic* expr = Arithmetic_CreateRedirect(self->allocator, (*pInOutExpr)->hasLeadingWhitespace, *pInOutExpr);
    while (Parser_IsRedirection(self)) {
        const int err = Parser_Redirection(self, AS(expr, RedirectArithmetic));

        if (err != 0) {
            return err;
        }
    }

    const int err = Parser_CommandSecondaryFragment(self, &atom);
    if (err != 0) {
        return err;
    }
    if (atom) {
        return EREDIRNOTLAST;
    }

    *pInOutExpr = expr;
    return 0;
}

//
// command
//     : commandPrimaryFragment commandSecondaryFragment* redirection*
//     ;
static int Parser_Command(Parser* _Nonnull self, Arithmetic* _Nullable * _Nonnull pOutCmd)
{
    int err = 0;
    Arithmetic* expr = NULL;
    Atom* atom = NULL;

    expr = Arithmetic_CreateCommand(self->allocator);
    CommandArithmetic* cmd = AS(expr, CommandArithmetic);


    // Primary fragment is required
    err = Parser_CommandPrimaryFragment(self, &atom);
    if (err != 0) {
        goto catch;
    }
    if (atom == NULL) {
        err = ESYNTAX;
        goto catch;
    }
    CommandArithmetic_AddAtom(cmd, atom);


    // Secondary fragments are optional
    bool isName = true;
    for (;;) {
        const Token* t = Lexer_GetToken(&self->lexer);

        if (t->hasLeadingWhitespace) {
            isName = false;
        }
        if (isName && t->id == kToken_OpeningParenthesis) {
            // 'foo(1)' looks like a function call. Tell the user instead of running a
            // command named 'foo1'
            err = ENOTCALL;
            goto catch;
        }

        if (Parser_IsRedirection(self)) {
            break;
        }
        if (Lexer_GetMode(&self->lexer) == kLexerMode_Header && (t->id == kToken_GreaterEqual || t->id == kToken_LessEqual)) {
            err = EREDIRCOND;
            goto catch;
        }

        err = Parser_CommandSecondaryFragment(self, &atom);
        if (err != 0) {
            goto catch;
        }
        if (atom == NULL) {
            break;
        }

        CommandArithmetic_AddAtom(cmd, atom);
        atom = NULL;
    }

    err = Parser_Redirections(self, &expr);
    if (err != 0) {
        goto catch;
    }

    *pOutCmd = expr;
    return 0;

catch:
    *pOutCmd = NULL;
    return err;
}

//
// literal
//     : FALSE
//     | NULL
//     | TRUE
//     | INTEGER
//     | SINGLE_QUOTED_STRING
//     | doubleQuotedString
//     ;
static int Parser_Literal(Parser* _Nonnull self, Arithmetic* _Nullable * _Nonnull pOutExpr)
{
    int err = 0;
    const Token* t = Lexer_GetToken(&self->lexer);
    const bool hasLeadingWhitespace = t->hasLeadingWhitespace;
    Arithmetic* expr = NULL;
    Value v;

    switch (t->id) {
        case kToken_False:
            Value_InitBool(&v, false);
            *pOutExpr = Arithmetic_CreateLiteral(self->allocator, hasLeadingWhitespace, &v);
            consume();
            break;

        case kToken_Null:
            Value_InitVoid(&v);
            *pOutExpr = Arithmetic_CreateLiteral(self->allocator, hasLeadingWhitespace, &v);
            consume();
            break;

        case kToken_True:
            Value_InitBool(&v, true);
            *pOutExpr = Arithmetic_CreateLiteral(self->allocator, hasLeadingWhitespace, &v);
            consume();
            break;
            
        case kToken_Integer:
            Value_InitInteger(&v, t->u.i32);
            *pOutExpr = Arithmetic_CreateLiteral(self->allocator, hasLeadingWhitespace, &v);
            consume();
            break;

        case kToken_SingleQuoteString:
            if (t->isIncomplete) {
                err = ESYNTAX;
                goto catch;
            }
            ConstantsPool_GetStringValue(self->constantsPool, t->u.string, t->length, &v);
            *pOutExpr = Arithmetic_CreateLiteral(self->allocator, hasLeadingWhitespace, &v);
            consume();
            break;

        case kToken_DoubleQuote: {
            CompoundString* str = NULL;
            err = Parser_CompoundString(self, false, &str);
            if (err != 0) {
                goto catch;
            }
            *pOutExpr = Arithmetic_CreateCompoundString(self->allocator, hasLeadingWhitespace, str);
            break;
        }

        default:
            err = ESYNTAX;
            goto catch;
    }
    return 0;

catch:
    *pOutExpr = NULL;
    return err;
}

// Moves on to the next 'id' token if it is the current token or only separated from
// it by newlines. Otherwise stays at the current token, since a newline terminates
// the expression in this case, and returns false.
static bool Parser_SkipToKeyword(Parser* _Nonnull self, TokenId id)
{
    LexerMark mark;

    if (peek(kToken_Newline)) {
        Lexer_GetMark(&self->lexer, &mark);

        while (peek(kToken_Newline)) {
            consume();
        }

        if (!peek(id)) {
            Lexer_ReturnToMark(&self->lexer, &mark);
        }
    }

    return peek(id);
}

//
// ifExpression
//    : IF arithmeticExpression block (NL* ELSE block)?
//    ;
static int Parser_IfExpression(Parser* _Nonnull self, Arithmetic* _Nullable * _Nonnull pOutExpr)
{
    int err = 0;
    Arithmetic* condExpr = NULL;
    Block* thenBlock = NULL;
    Block* elseBlock = NULL;

    err = match(kToken_If);
    if (err != 0) {
        goto catch;
    }
    const bool hasLeadingWhitespace = Lexer_GetToken(&self->lexer)->hasLeadingWhitespace;

    err = Parser_HeaderExpression(self, &condExpr);
    if (err != 0) {
        goto catch;
    }
    err = Parser_Block(self, &thenBlock);
    if (err != 0) {
        goto catch;
    }
    if (Parser_SkipToKeyword(self, kToken_Else)) {
        consume();
        err = Parser_Block(self, &elseBlock);
        if (err != 0) {
            goto catch;
        }
    }

    *pOutExpr = Arithmetic_CreateIfThen(self->allocator, hasLeadingWhitespace, condExpr, thenBlock, elseBlock);
    return 0;

catch:
    *pOutExpr = NULL;
    return err;
}

//
// whileExpression
//     : WHILE arithmeticExpression block
//     ;
static int Parser_WhileExpression(Parser* _Nonnull self, Arithmetic* _Nullable * _Nonnull pOutExpr)
{
    int err = 0;
    Arithmetic* condExpr = NULL;
    Block* bodyBlock = NULL;

    err = match(kToken_While);
    if (err != 0) {
        goto catch;
    }
    const bool hasLeadingWhitespace = Lexer_GetToken(&self->lexer)->hasLeadingWhitespace;

    err = Parser_HeaderExpression(self, &condExpr);
    if (err != 0) {
        goto catch;
    }
    err = Parser_Block(self, &bodyBlock);
    if (err != 0) {
        goto catch;
    }

    *pOutExpr = Arithmetic_CreateWhile(self->allocator, hasLeadingWhitespace, condExpr, bodyBlock);
    return 0;

catch:
    *pOutExpr = NULL;
    return err;
}

// Parses the expression between if/while/for and the block. A '{' ends a command and starts
// the block there. This doesn't apply to expressions in parentheses, brackets or braces.
static int Parser_HeaderExpression(Parser* _Nonnull self, Arithmetic* _Nullable * _Nonnull pOutExpr)
{
    const LexerMode savedMode = Lexer_GetMode(&self->lexer);

    if (savedMode == kLexerMode_Default) {
        Lexer_SetMode(&self->lexer, kLexerMode_Header);
    }
    const int err = Parser_ArithmeticExpression(self, pOutExpr);
    Lexer_SetMode(&self->lexer, savedMode);

    return err;
}

//
// forExpression
//     : FOR VAR_NAME 'in' arithmeticExpression block
//     ;
static int Parser_ForExpression(Parser* _Nonnull self, Arithmetic* _Nullable * _Nonnull pOutExpr)
{
    int err = 0;
    const bool hasLeadingWhitespace = Lexer_GetToken(&self->lexer)->hasLeadingWhitespace;
    VarRef* vref = NULL;
    Arithmetic* array = NULL;
    Block* bodyBlock = NULL;

    err = match(kToken_For);
    if (err != 0) {
        goto catch;
    }
    err = Parser_VarReference(self, &vref);
    if (err != 0) {
        goto catch;
    }
    if (vref->isInput) {
        err = ERESERVED;
        goto catch;
    }
    // The variable is always local to the loop. 'in' is only special in this place
    if (vref->scope[0] != '\0' || !peek(kToken_Identifier) || strcmp(Lexer_GetToken(&self->lexer)->u.string, "in")) {
        err = ESYNTAX;
        goto catch;
    }
    consume();

    err = Parser_HeaderExpression(self, &array);
    if (err != 0) {
        goto catch;
    }
    err = Parser_Block(self, &bodyBlock);
    if (err != 0) {
        goto catch;
    }

    *pOutExpr = Arithmetic_CreateFor(self->allocator, hasLeadingWhitespace, vref, array, bodyBlock);
    return 0;

catch:
    *pOutExpr = NULL;
    return err;
}

//
// doExpression
//     : DO block redirection*
//     ;
static int Parser_DoExpression(Parser* _Nonnull self, Arithmetic* _Nullable * _Nonnull pOutExpr)
{
    const bool hasLeadingWhitespace = Lexer_GetToken(&self->lexer)->hasLeadingWhitespace;
    Block* block = NULL;
    int err = match(kToken_Do);

    if (err == 0) {
        err = Parser_Block(self, &block);
    }

    if (err == 0) {
        *pOutExpr = Arithmetic_CreateDo(self->allocator, hasLeadingWhitespace, block);
        err = Parser_Redirections(self, pOutExpr);
    }
    if (err != 0) {
        *pOutExpr = NULL;
    }
    return err;
}

//
// tryExpression
//     : TRY block (NL* CATCH block)?
//     ;
static int Parser_TryExpression(Parser* _Nonnull self, Arithmetic* _Nullable * _Nonnull pOutExpr)
{
    int err = 0;
    const bool hasLeadingWhitespace = Lexer_GetToken(&self->lexer)->hasLeadingWhitespace;
    Block* block = NULL;
    Block* catchBlock = NULL;

    err = match(kToken_Try);
    if (err != 0) {
        goto catch;
    }
    err = Parser_Block(self, &block);
    if (err != 0) {
        goto catch;
    }
    if (Parser_SkipToKeyword(self, kToken_Catch)) {
        consume();
        err = Parser_Block(self, &catchBlock);
        if (err != 0) {
            goto catch;
        }
    }

    *pOutExpr = Arithmetic_CreateTry(self->allocator, hasLeadingWhitespace, block, catchBlock);
    return 0;

catch:
    *pOutExpr = NULL;
    return err;
}

//
// tryOptionalExpression
//     : TRY_OPTIONAL (block | arithmeticExpression)
//     ;
static int Parser_TryOptionalExpression(Parser* _Nonnull self, Arithmetic* _Nullable * _Nonnull pOutExpr)
{
    int err = 0;
    const bool hasLeadingWhitespace = Lexer_GetToken(&self->lexer)->hasLeadingWhitespace;
    Arithmetic* expr = NULL;
    Block* block = NULL;

    err = match(kToken_TryOptional);
    if (err != 0) {
        goto catch;
    }

    if (peek(kToken_OpeningBrace)) {
        err = Parser_Block(self, &block);
    }
    else {
        err = Parser_ArithmeticExpression(self, &expr);
    }
    if (err != 0) {
        goto catch;
    }

    *pOutExpr = Arithmetic_CreateTryOptional(self->allocator, hasLeadingWhitespace, expr, block);
    return 0;

catch:
    *pOutExpr = NULL;
    return err;
}

//
// primaryExpression
//     : literal
//     | (VAR_NAME | parenthesizedArithmeticExpression | arrayLiteral | dictionaryLiteral) indices
//     | conditionalExpression
//     | loopExpression
//     | tryExpression
//     | doExpression
//    ;
static int Parser_PrimaryExpression(Parser* _Nonnull self, Arithmetic* _Nullable * _Nonnull pOutExpr)
{
    int err = 0;
    const Token* t = Lexer_GetToken(&self->lexer);
    const bool hasLeadingWhitespace = t->hasLeadingWhitespace;
    Arithmetic* expr = NULL;

    switch (t->id) {
        case kToken_VariableName: {
            VarRef* vref = NULL;
            err = Parser_VarReference(self, &vref);
            if (err != 0) {
                goto catch;
            }
            expr = Arithmetic_CreateVarRef(self->allocator, hasLeadingWhitespace, vref);
            err = Parser_Indices(self, &expr);
            if (err != 0) {
                goto catch;
            }
            *pOutExpr = expr;
            break;
        }

        case kToken_OpeningParenthesis: {
            err = Parser_ParenthesizedArithmeticExpression(self, &expr);
            if (err != 0) {
                goto catch;
            }
            expr = Arithmetic_CreateUnary(self->allocator, hasLeadingWhitespace, kArithmetic_Parenthesized, expr);
            err = Parser_Indices(self, &expr);
            if (err != 0) {
                goto catch;
            }
            *pOutExpr = expr;
            break;
        }

        case kToken_OpeningBracket:
            err = Parser_ArrayLiteral(self, &expr);
            if (err != 0) {
                goto catch;
            }
            err = Parser_Indices(self, &expr);
            if (err != 0) {
                goto catch;
            }
            *pOutExpr = expr;
            break;

        case kToken_OpeningBrace:
            err = Parser_DictionaryLiteral(self, &expr);
            if (err != 0) {
                goto catch;
            }
            err = Parser_Indices(self, &expr);
            if (err != 0) {
                goto catch;
            }
            *pOutExpr = expr;
            break;

        case kToken_Do:
            err = Parser_DoExpression(self, pOutExpr);
            if (err != 0) {
                goto catch;
            }
            break;

        case kToken_For:
            err = Parser_ForExpression(self, pOutExpr);
            if (err != 0) {
                goto catch;
            }
            break;

        case kToken_If:
            err = Parser_IfExpression(self, pOutExpr);
            if (err != 0) {
                goto catch;
            }
            break;

        case kToken_While:
            err = Parser_WhileExpression(self, pOutExpr);
            if (err != 0) {
                goto catch;
            }
            break;

        case kToken_Try:
            err = Parser_TryExpression(self, pOutExpr);
            if (err != 0) {
                goto catch;
            }
            break;

        default:
            err = Parser_Literal(self, pOutExpr);
            if (err != 0) {
                goto catch;
            }
            break;
    }
    return 0;

catch:
    *pOutExpr = NULL;
    return err;
}

//
// prefixUnaryExpression
//     : prefixOperator* primaryExpression
//     ;
static int Parser_PrefixUnaryExpression(Parser* _Nonnull self, Arithmetic* _Nullable * _Nonnull pOutExpr)
{
    int err = 0;
    Arithmetic* firstExpr = NULL;
    Arithmetic* curExpr = NULL;
    Arithmetic* expr = NULL;

    // Grab all prefix operators
    for (;;) {
        const Token* t = Lexer_GetToken(&self->lexer);
        const bool hasLeadingWhitespace = t->hasLeadingWhitespace;
        bool done = false;
        ArithmeticType type;

        switch (t->id) {
            case kToken_Plus:   type = kArithmetic_Positive; break;
            case kToken_Minus:  type = kArithmetic_Negative; break;
            case kToken_Bang:   type = kArithmetic_Not; break;
            default:            done = true; break;
        }
        if (done) {
            break;
        }

        consume();
        expr = Arithmetic_CreateUnary(self->allocator, hasLeadingWhitespace, type, NULL);
        if (curExpr) {
            AS(curExpr, UnaryArithmetic)->expr = expr;
            curExpr = expr;
        }
        else {
            firstExpr = expr;
            curExpr = expr;
        }
        expr = NULL;
    }


    // Grab the value the operators apply to
    err = Parser_PrimaryExpression(self, &expr);
    if (err != 0) {
        goto catch;
    }
    if (curExpr) {
        AS(curExpr, UnaryArithmetic)->expr = expr;
        *pOutExpr = firstExpr;
    }
    else {
        *pOutExpr = expr;
    }
    
    return 0;

catch:
    *pOutExpr = NULL;
    return err;
}

//
// multiplication
//     : prefixUnaryExpression (multiplicationOperator prefixUnaryExpression)*
//     ;
static int Parser_Multiplication(Parser* _Nonnull self, Arithmetic* _Nullable * _Nonnull pOutExpr)
{
    int err = 0;
    Arithmetic* expr = NULL;
    Arithmetic* lhs = NULL;
    Arithmetic* rhs = NULL;

    err = Parser_PrefixUnaryExpression(self, &lhs);
    if (err != 0) {
        goto catch;
    }

    for (;;) {
        const Token* t = Lexer_GetToken(&self->lexer);
        const bool hasLeadingWhitespace = t->hasLeadingWhitespace;
        ArithmeticType type;
        bool done = false;

        switch (t->id) {
            case kToken_Asterisk:   type = kArithmetic_Multiplication; break;
            case kToken_Slash:      type = kArithmetic_Division; break;
            case kToken_Percent:    type = kArithmetic_Modulo; break;
            default:                done = true; break;
        }
        if (done) {
            break;
        }

        consume();
        err = Parser_PrefixUnaryExpression(self, &rhs);
        if (err != 0) {
            goto catch;
        }
        expr = Arithmetic_CreateBinary(self->allocator, hasLeadingWhitespace, type, lhs, rhs);
        lhs = expr;
        expr = NULL;
    }

    *pOutExpr = lhs;
    return 0;

catch:
    *pOutExpr = NULL;
    return err;
}

//
// addition
//     : multiplication (additionOperator multiplication)*
//     ;
static int Parser_Addition(Parser* _Nonnull self, Arithmetic* _Nullable * _Nonnull pOutExpr)
{
    int err = 0;
    Arithmetic* expr = NULL;
    Arithmetic* lhs = NULL;
    Arithmetic* rhs = NULL;

    err = Parser_Multiplication(self, &lhs);
    if (err != 0) {
        goto catch;
    }

    for (;;) {
        const Token* t = Lexer_GetToken(&self->lexer);
        const bool hasLeadingWhitespace = t->hasLeadingWhitespace;
        ArithmeticType type;
        bool done = false;

        switch (t->id) {
            case kToken_Plus:   type = kArithmetic_Addition; break;
            case kToken_Minus:  type = kArithmetic_Subtraction; break;
            default:            done = true; break;
        }
        if (done) {
            break;
        }

        consume();
        err = Parser_Multiplication(self, &rhs);
        if (err != 0) {
            goto catch;
        }
        expr = Arithmetic_CreateBinary(self->allocator, hasLeadingWhitespace, type, lhs, rhs);
        lhs = expr;
        expr = NULL;
    }

    *pOutExpr = lhs;
    return 0;

catch:
    *pOutExpr = NULL;
    return err;
}

//
// comparison
//     : addition (comparisonOperator addition)*
//     ;
static int Parser_Comparison(Parser* _Nonnull self, Arithmetic* _Nullable * _Nonnull pOutExpr)
{
    int err = 0;
    Arithmetic* expr = NULL;
    Arithmetic* lhs = NULL;
    Arithmetic* rhs = NULL;

    err = Parser_Addition(self, &lhs);
    if (err != 0) {
        goto catch;
    }

    for (;;) {
        const Token* t = Lexer_GetToken(&self->lexer);
        const bool hasLeadingWhitespace = t->hasLeadingWhitespace;
        ArithmeticType type;
        bool done = false;

        switch (t->id) {
            case kToken_EqualEqual:     type = kArithmetic_Equals; break;
            case kToken_NotEqual:       type = kArithmetic_NotEquals; break;
            case kToken_LessEqual:      type = kArithmetic_LessEquals; break;
            case kToken_GreaterEqual:   type = kArithmetic_GreaterEquals; break;
            case kToken_Less:           type = kArithmetic_Less; break;
            case kToken_Greater:        type = kArithmetic_Greater; break;
            default:                    done = true; break;
        }
        if (done) {
            break;
        }

        consume();
        err = Parser_Addition(self, &rhs);
        if (err != 0) {
            goto catch;
        }
        expr = Arithmetic_CreateBinary(self->allocator, hasLeadingWhitespace, type, lhs, rhs);
        lhs = expr;
        expr = NULL;
    }

    *pOutExpr = lhs;
    return 0;

catch:
    *pOutExpr = NULL;
    return err;
}

//
// logicalOperand
//     : comparison
//     | command
//     ;
static int Parser_LogicalOperand(Parser* _Nonnull self, Arithmetic* _Nullable * _Nonnull pOutExpr)
{
    switch (Lexer_GetToken(&self->lexer)->id) {
        case kToken_BacktickString:
        case kToken_DoubleBacktick:
        case kToken_Slash:
        case kToken_Identifier:
            if (Lexer_GetMode(&self->lexer) == kLexerMode_Literal) {
                // It wouldn't be obvious where the command ends. Unquoted text is
                // probably supposed to be a string
                *pOutExpr = NULL;
                return ENOTQUOTED;
            }
            return Parser_Command(self, pOutExpr);

        default:
            return Parser_Comparison(self, pOutExpr);
    }
}

//
// pipeline
//     : logicalOperand (BAR command)*
//     ;
static int Parser_Pipeline(Parser* _Nonnull self, Arithmetic* _Nullable * _Nonnull pOutExpr)
{
    Arithmetic* lhs = NULL;
    Arithmetic* rhs = NULL;

    // The first part may be a mathematical expression or a command
    int err = Parser_LogicalOperand(self, &lhs);
    const Arithmetic* prev = lhs;

    while (err == 0 && peek(kToken_Bar)) {
        const bool hasLeadingWhitespace = Lexer_GetToken(&self->lexer)->hasLeadingWhitespace;

        if (prev->type == kArithmetic_Redirect && (AS(prev, RedirectArithmetic)->streams & kStream_Out) != 0) {
            err = EREDIRPIPE;
            break;
        }
        if (Lexer_GetMode(&self->lexer) == kLexerMode_Literal) {
            err = ENOTQUOTED;
            break;
        }

        consume();
        err = Parser_Command(self, &rhs);
        if (err == 0 && rhs->type == kArithmetic_Redirect && (AS(rhs, RedirectArithmetic)->streams & kStream_In) != 0) {
            err = EREDIRPIPE;
        }
        if (err == 0) {
            lhs = Arithmetic_CreateBinary(self->allocator, hasLeadingWhitespace, kArithmetic_Pipeline, lhs, rhs);
            prev = rhs;
        }
    }

    *pOutExpr = (err == 0) ? lhs : NULL;
    return err;
}

//
// conjunction
//     : pipeline (CONJUNCTION pipeline)*
//     ;
static int Parser_Conjunction(Parser* _Nonnull self, Arithmetic* _Nullable * _Nonnull pOutExpr)
{
    int err = 0;
    Arithmetic* expr = NULL;
    Arithmetic* lhs = NULL;
    Arithmetic* rhs = NULL;

    err = Parser_Pipeline(self, &lhs);
    if (err != 0) {
        goto catch;
    }

    while (peek(kToken_Conjunction)) {
        const bool hasLeadingWhitespace = Lexer_GetToken(&self->lexer)->hasLeadingWhitespace;

        consume();
        err = Parser_Pipeline(self, &rhs);
        if (err != 0) {
            goto catch;
        }
        expr = Arithmetic_CreateBinary(self->allocator, hasLeadingWhitespace, kArithmetic_Conjunction, lhs, rhs);
        lhs = expr;
        expr = NULL;
    }

    *pOutExpr = lhs;
    return 0;

catch:
    *pOutExpr = NULL;
    return err;
}

//
// disjunction
//     : conjunction (DISJUNCTION conjunction)*
//     ;
static int Parser_Disjunction(Parser* _Nonnull self, Arithmetic* _Nullable * _Nonnull pOutExpr)
{
    int err = 0;
    Arithmetic* expr = NULL;
    Arithmetic* lhs = NULL;
    Arithmetic* rhs = NULL;

    err = Parser_Conjunction(self, &lhs);
    if (err != 0) {
        goto catch;
    }

    while (peek(kToken_Disjunction)) {
        const bool hasLeadingWhitespace = Lexer_GetToken(&self->lexer)->hasLeadingWhitespace;

        consume();
        err = Parser_Conjunction(self, &rhs);
        if (err != 0) {
            goto catch;
        }
        expr = Arithmetic_CreateBinary(self->allocator, hasLeadingWhitespace, kArithmetic_Disjunction, lhs, rhs);
        lhs = expr;
        expr = NULL;
    }

    *pOutExpr = lhs;
    return 0;

catch:
    *pOutExpr = NULL;
    return err;
}

//
// arithmeticExpression
//     : tryOptionalExpression
//     | disjunction
//     ;
static int Parser_ArithmeticExpression(Parser* _Nonnull self, Arithmetic* _Nullable * _Nonnull pOutExpr)
{
    // Everything that can be nested goes through here: parentheses, blocks and
    // expressions inside of strings
    if (is_stack_low(self->stackLimit)) {
        *pOutExpr = NULL;
        return ETOODEEP;
    }

    // 'try?' applies to everything that follows. E.g. to the whole pipeline
    if (peek(kToken_TryOptional)) {
        return Parser_TryOptionalExpression(self, pOutExpr);
    }

    return Parser_Disjunction(self, pOutExpr);
}

//
// varDeclExpression
//     : (INTERNAL | PUBLIC)? (LET | VAR) VAR_NAME ASSIGNMENT arithmeticExpression
//     ;
static int Parser_VarDeclExpression(Parser* _Nonnull self, Expression* _Nullable * _Nonnull pOutDecl)
{
    int err = 0;
    VarRef* vref = NULL;
    Arithmetic* expr = NULL;
    unsigned int modifiers = 0;

    if (match(kToken_Public) == 0) {
        modifiers |= kVarModifier_Public;
    }
    else if (match(kToken_Internal) == 0) {
        modifiers &= ~kVarModifier_Public;
    }

    if (match(kToken_Let) == 0) {
        modifiers &= ~kVarModifier_Mutable;
    }
    else if (match(kToken_Var) == 0) {
        modifiers |= kVarModifier_Mutable;
    }
    else {
        err = ESYNTAX;
        goto catch;
    }

    const Token* t = Lexer_GetToken(&self->lexer);
    if (t->id != kToken_VariableName) {
        err = ESYNTAX;
        goto catch;
    }
    vref = VarRef_Create(self->allocator, t->u.string);
    consume();
    if (vref->isInput) {
        err = ERESERVED;
        goto catch;
    }

    err = match(kToken_Assignment);
    if (err != 0) {
        goto catch;
    }
    err = Parser_ArithmeticExpression(self, &expr);
    if (err != 0) {
        goto catch;
    }

    *pOutDecl = Expression_CreateVarDecl(self->allocator, modifiers, vref, expr);
    return 0;

catch:
    *pOutDecl = NULL;
    return err;
}

//
// breakExpression
//     : (BREAK | RETURN) arithmeticExpression?
//     | THROW arithmeticExpression
//     ;
static int Parser_BreakExpression(Parser* _Nonnull self, ExpressionType type, Expression* _Nullable * _Nonnull pOutExpr)
{
    int err = 0;
    Arithmetic* arithExpr = NULL;

    // Skip 'break', 'return' or 'throw'
    consume();

    switch (Lexer_GetToken(&self->lexer)->id) {
        case kToken_Newline:
        case kToken_Semicolon:
        case kToken_Ampersand:
        case kToken_ClosingBrace:
        case kToken_Eof:
            // There is no arithmetic expression
            if (type == kExpression_Throw) {
                err = ESYNTAX;
                goto catch;
            }
            break;

        default:
            // Arithmetic expression
            err = Parser_ArithmeticExpression(self, &arithExpr);
            if (err != 0) {
                goto catch;
            }
            break;
    }

    *pOutExpr = Expression_CreateBreak(self->allocator, type, arithExpr);
    return 0;

catch:
    *pOutExpr = NULL;
    return err;
}

//
// terminator
//     : NL | SEMICOLON | AMPERSAND
//     ;
static int Parser_Terminator(Parser* _Nonnull self, bool isNested, bool* _Nonnull pOutIsAsync)
{
    int err = 0;
    const Token* t = Lexer_GetToken(&self->lexer);
    bool isAsync = false;

    switch (t->id) {
        case kToken_Newline:
        case kToken_Semicolon:
        case kToken_Ampersand:
            isAsync = (t->id == kToken_Ampersand) ? true : false;
            consume();

            // Optimization: we don't want to generate expressions for '<null>\n'
            while (peek(kToken_Newline)) {
                consume();
            }
            break;

        case kToken_ClosingBrace:
            if (isNested) {
                // Accept '}' as an expression terminator if this is a nested
                // expression (aka the expression is inside a block)
                break;
            }
            err = ESYNTAX;
            break;

        default:
            if (!isNested && t->id == kToken_Eof) {
                // Accept scripts where the last line is terminated by EOF
                // since this is what we get in interactive mode anyway
                break; 
            }
            err = ESYNTAX;
            break;
    }

    *pOutIsAsync = isAsync;
    return err;
}

// Names of functions and options may contain dashes. They must consist of characters that
// don't need an escape on the command line.
static int Parser_DashedName(Parser* _Nonnull self, const char* _Nullable * _Nonnull pOutName)
{
    char* name = NULL;
    size_t len = 0;

    *pOutName = NULL;
    while (true) {
        const Token* t = Lexer_GetToken(&self->lexer);

        if (t->id != kToken_Identifier || (name && t->hasLeadingWhitespace)) {
            return ESYNTAX;
        }

        char* newName = StackAllocator_ClearAlloc(self->allocator, len + t->length + 2);
        if (name) {
            memcpy(newName, name, len);
            newName[len++] = '-';
        }
        memcpy(&newName[len], t->u.string, t->length);
        name = newName;
        len += t->length;
        consume();

        if (!peek(kToken_Minus) || Lexer_GetToken(&self->lexer)->hasLeadingWhitespace) {
            break;
        }
        consume();
    }

    if (isdigit((unsigned char)name[0])) {
        return ESYNTAX;
    }
    for (size_t i = 0; i < len; i++) {
        if (!isalnum((unsigned char)name[i]) && name[i] != '_' && name[i] != '-') {
            return ESYNTAX;
        }
    }

    *pOutName = name;
    return 0;
}

static ValueType get_type_for_name(const char* _Nonnull name, size_t len)
{
    static const struct {
        const char* _Nonnull    name;
        ValueType               type;
    } gTypes[] = {
        { "Array",      kValue_Array },
        { "Bool",       kValue_Bool },
        { "Dictionary", kValue_Dictionary },
        { "Int",        kValue_Integer },
        { "String",     kValue_String },
    };

    for (size_t i = 0; i < sizeof(gTypes) / sizeof(gTypes[0]); i++) {
        if (strlen(gTypes[i].name) == len && !memcmp(gTypes[i].name, name, len)) {
            return gTypes[i].type;
        }
    }

    return kValue_Never;
}

//
// parameter
//     : dashedName? VAR_NAME COLON IDENTIFIER (ASSIGNMENT arithmeticExpression)?
//     | VAR_NAME COLON IDENTIFIER '...'
//     ;
//
static int Parser_FunctionParameter(Parser* _Nonnull self, FunctionParam* _Nonnull param)
{
    int err;
    VarRef* vref;

    memset(param, 0, sizeof(FunctionParam));
    if (!peek(kToken_VariableName)) {
        err = Parser_DashedName(self, &param->label);
        if (err != 0) {
            return err;
        }
    }

    err = Parser_VarReference(self, &vref);
    if (err != 0) {
        return err;
    }
    if (vref->scope[0] != '\0') {
        return ESYNTAX;
    }
    if (vref->isInput) {
        return ERESERVED;
    }
    param->name = vref->name;

    if (!peek(kToken_Colon)) {
        return ENOPARAMTYPE;
    }
    consume();

    if (!peek(kToken_Identifier)) {
        return ESYNTAX;
    }

    // The dots are part of the identifier
    const Token* t = Lexer_GetToken(&self->lexer);
    size_t len = t->length;

    if (len > 3 && !memcmp(&t->u.string[len - 3], "...", 3)) {
        param->isVarArg = true;
        len -= 3;
    }
    param->type = get_type_for_name(t->u.string, len);
    if (param->type == kValue_Never) {
        return EUNKNOWNTYPE;
    }
    consume();

    if (param->isVarArg) {
        // An option takes a single value
        return (param->label) ? ESYNTAX : 0;
    }

    if (peek(kToken_Assignment)) {
        consume();
        err = Parser_ArithmeticExpression(self, &param->defaultExpr);
        if (err != 0) {
            return err;
        }

        // The type of all other expressions is checked when the function is called
        const Arithmetic* ep = param->defaultExpr;
        if ((ep->type == kArithmetic_Literal && AS(ep, LiteralArithmetic)->value.type != param->type)
            || (ep->type == kArithmetic_CompoundString && param->type != kValue_String)) {
            return ETYPEMISMATCH;
        }
    }

    return 0;
}

//
// functionDeclaration
//     : FUN dashedName OPEN_PARA (parameter (COMMA parameter)* COMMA?)? CLOSE_PARA block
//     ;
//
static int Parser_FunctionDeclaration(Parser* _Nonnull self)
{
    FunctionParam params[MAX_FUNCTION_PARAMS];
    size_t count = 0;
    bool hasOptional = false;
    const char* name;
    Block* body;
    const int line = Lexer_GetToken(&self->lexer)->line;

    self->usesInput = false;

    consume();
    int err = Parser_DashedName(self, &name);
    if (err == 0) {
        err = matchAndSwitchMode(kToken_OpeningParenthesis, kLexerMode_Literal);
    }

    while (err == 0 && !peek(kToken_ClosingParenthesis)) {
        if (count == MAX_FUNCTION_PARAMS) {
            return ETOOMANYPARAMS;
        }
        if (count > 0 && params[count - 1].isVarArg) {
            return ENOTLASTPARAM;
        }

        FunctionParam* p = &params[count];
        err = Parser_FunctionParameter(self, p);
        if (err != 0) {
            break;
        }

        for (size_t i = 0; i < count; i++) {
            if (!strcmp(params[i].name, p->name)) {
                return EREDEFVAR;
            }
            if (p->label && params[i].label && !strcmp(params[i].label, p->label)) {
                return ESYNTAX;
            }
        }
        if (p->label == NULL) {
            // It wouldn't be obvious which parameter gets the argument
            if (p->defaultExpr) {
                hasOptional = true;
            }
            else if (hasOptional && !p->isVarArg) {
                return EPARAMORDER;
            }
        }
        count++;

        if (!peek(kToken_Comma)) {
            break;
        }
        consume();
    }

    if (err == 0) {
        err = matchAndSwitchMode(kToken_ClosingParenthesis, kLexerMode_Default);
    }
    if (err == 0) {
        err = Parser_Block(self, &body);
    }
    if (err == 0) {
        Script_AddFunction(self->script, Function_Create(self->allocator, name, params, count, body, line, self->usesInput));
    }

    return err;
}

#define MAX_EXPRESSION_TEXT 60

// Returns the source code between 'start' and 'end'. Only returns the beginning of the first
// line followed by '...' if there is more.
static const char* _Nonnull Parser_CopySource(Parser* _Nonnull self, int start, int end)
{
    const char* src = &self->lexer.source[start];
    size_t len = (size_t)(end - start);
    size_t n = 0;

    while (len > 0 && isspace((unsigned char)src[len - 1])) {
        len--;
    }
    while (n < len && n < MAX_EXPRESSION_TEXT && src[n] != '\n' && src[n] != '\r') {
        n++;
    }
    if (n < len) {
        // Don't cut an UTF-8 sequence in half
        while (n > 0 && ((unsigned char)src[n] & 0xc0) == 0x80) {
            n--;
        }
    }

    char* text = StackAllocator_Alloc(self->allocator, n + 4);
    memcpy(text, src, n);
    strcpy(&text[n], (n < len) ? "..." : "");

    return text;
}

//
// expression
//     : (varDeclExpression
//         | assignmentExpression
//         | arithmeticExpression
//         | breakExpression
//         | functionDeclaration
//         | CONTINUE)? terminator
//     ;
//
// assignmentExpression
//     : assignableExpression ASSIGNMENT arithmeticExpression
//     ;
//
// assignableExpression
//     : VAR_NAME
//     ;
static int Parser_Expression(Parser* _Nonnull self, bool isNested, Expression* _Nullable * _Nonnull pOutExpr)
{
    int err = 0;
    const Token* t = Lexer_GetToken(&self->lexer);
    const int line = t->line;
    const int start = t->sourceIndex;
    Expression* expr = NULL;

    switch (t->id) {
        case kToken_Newline:
        case kToken_Semicolon:
        case kToken_Ampersand:
        case kToken_Eof:
            // Null expression
            expr = Expression_CreateNull(self->allocator);
            break;

        case kToken_Public:
        case kToken_Internal:
        case kToken_Let:
        case kToken_Var:
            // Variable declaration
            err = Parser_VarDeclExpression(self, &expr);
            if (err != 0) {
                goto catch;
            }
            break;

        case kToken_Break:
            err = Parser_BreakExpression(self, kExpression_Break, &expr);
            if (err != 0) {
                goto catch;
            }
            break;

        case kToken_Return:
            err = Parser_BreakExpression(self, kExpression_Return, &expr);
            if (err != 0) {
                goto catch;
            }
            break;

        case kToken_Throw:
            err = Parser_BreakExpression(self, kExpression_Throw, &expr);
            if (err != 0) {
                goto catch;
            }
            break;

        case kToken_Fun:
            if (isNested) {
                err = ENOTTOPLEVEL;
                goto catch;
            }
            err = Parser_FunctionDeclaration(self);
            if (err != 0) {
                goto catch;
            }
            // Nothing is left to do at the place of the declaration
            expr = Expression_CreateNull(self->allocator);
            break;

        case kToken_Continue:
            consume();
            expr = Expression_CreateContinue(self->allocator);
            break;

        default: {
            // Arithmetic expression or assignment
            Arithmetic* arithExpr = NULL;
            err = Parser_ArithmeticExpression(self, &arithExpr);
            if (err != 0) {
                goto catch;
            }

            // Check for assignment expression
            if (peek(kToken_Assignment)) {
                Arithmetic* rvalue = NULL;

                consume();
                err = Parser_ArithmeticExpression(self, &rvalue);
                if (err != 0) {
                    goto catch;
                }
                expr = Expression_CreateAssignment(self->allocator, arithExpr, rvalue);
            }
            else {
                expr = Expression_CreateArithmeticExpression(self->allocator, arithExpr);
            }
        }
    }

    expr->line = line;

    // Required terminator
    const int end = Lexer_GetToken(&self->lexer)->sourceIndex;
    err = Parser_Terminator(self, isNested, &expr->isAsync);
    if (err != 0) {
        goto catch;
    }
    if (expr->isAsync && expr->type != kExpression_ArithmeticExpression) {
        // Its effect would get lost
        err = EASYNC;
        goto catch;
    }
    if (expr->isAsync || self->keepsSource) {
        expr->text = Parser_CopySource(self, start, end);
    }

    *pOutExpr = expr;
    return 0;

catch:
    *pOutExpr = NULL;
    return err;
}

//
// expressions:
//     : expression*
//     ;
static int Parser_ExpressionList(Parser* _Nonnull self, ExpressionList* _Nonnull exprList, int endToken, bool isNested)
{
    int err = 0;
    Expression* expr;

    while (!peek(endToken)) {
        err = Parser_Expression(self, isNested, &expr);
        if (err != 0) {
            break;
        }

        ExpressionList_AddExpression(exprList, expr);
    }

    return err;
}

//
// block
//     : OPEN_BRACE expressions CLOSE_BRACE
//     ;
static int Parser_Block(Parser* _Nonnull self, Block* _Nullable * _Nonnull pOutBlock)
{
    int err = 0;
    const LexerMode savedMode = Lexer_GetMode(&self->lexer);
    Block* block = Block_Create(self->allocator);

    err = matchAndSwitchMode(kToken_OpeningBrace, kLexerMode_Default);
    if (err != 0) {
        goto catch;
    }
    err = Parser_ExpressionList(self, &block->exprs, '}', true);
    if (err != 0) {
        goto catch;
    }
    err = matchAndSwitchMode(kToken_ClosingBrace, savedMode);
    if (err != 0) {
        goto catch;
    }

    *pOutBlock = block;
    return 0;

catch:
    *pOutBlock = NULL;
    return err;
}

//
// script
//     : expressions EOF
//     ;
static int Parser_Script(Parser* _Nonnull self, Script* _Nonnull script)
{
    int err = 0;

    err = Parser_ExpressionList(self, &script->exprs, kToken_Eof, false);
    if (err == 0) {
        err = match(kToken_Eof);
    }
    return err;
}

// Parses the text 'text' and updates the script object 'script' to reflect the
// result of parsing 'text'.
int Parser_Parse(Parser* _Nonnull self, const char* _Nonnull text, Script* _Nonnull script)
{
    int err = 0;

    Lexer_SetInput(&self->lexer, text);
    self->script = script;
    self->allocator = script->allocator;
    self->constantsPool = script->constantsPool;
    self->stackLimit = stack_limit();

    err = Parser_Script(self, script);
    
    self->constantsPool = NULL;
    self->allocator = NULL;
    self->script = NULL;
    Lexer_SetInput(&self->lexer, NULL);

    return err;
}

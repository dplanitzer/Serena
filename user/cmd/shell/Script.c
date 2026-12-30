// SPDX-License-Identifier: MIT
//
// Copyright (c) 2024 Dietmar Planitzer
//

#include "Script.h"
#include <stdbool.h>
#include <stdlib.h>
#include <ext/stdio.h>
#include <string.h>


////////////////////////////////////////////////////////////////////////////////
// MARK: -
// MARK: VarRef
////////////////////////////////////////////////////////////////////////////////

VarRef* _Nonnull VarRef_Create(StackAllocatorRef _Nonnull pAllocator, const char* str)
{
    const char* colon = (const char*)strrchr(str, ':');
    const char* scope = (colon) ? str : "";
    const char* name = (colon) ? colon + 1 : str;
    const size_t scopeLen = (colon) ? colon - str : 0;
    const size_t nameLen = strlen(name);
    VarRef* self = StackAllocator_ClearAlloc(pAllocator, sizeof(VarRef) + scopeLen + 1 + nameLen + 1);

    self->scope = ((char*)self) + sizeof(VarRef);
    self->name = self->scope + scopeLen + 1;

    memcpy(self->scope, scope, scopeLen);
    self->scope[scopeLen] = '\0';
    memcpy(self->name, name, nameLen);
    self->name[nameLen] = '\0';
    self->isInput = (scopeLen == 0 && !strcmp(self->name, "input")) ? true : false;

    return self;
}

#ifdef SCRIPT_PRINTING
void VarRef_Print(VarRef* _Nonnull self)
{
    putchar('$');
    if (*self->scope != '\0') {
        fputs(self->scope, stdout);
        putchar(':');
    }
    fputs(self->name, stdout);
}
#endif


////////////////////////////////////////////////////////////////////////////////
// MARK: -
// MARK: Segment
////////////////////////////////////////////////////////////////////////////////

Segment* _Nonnull Segment_CreateLiteral(StackAllocatorRef _Nonnull pAllocator, SegmentType type, const Value* _Nonnull value)
{
    LiteralSegment* self = StackAllocator_ClearAlloc(pAllocator, sizeof(LiteralSegment));

    self->super.type = type;
    self->value = *value;
    return (Segment*)self;
}

Segment* _Nonnull Segment_CreateArithmeticExpression(StackAllocatorRef _Nonnull pAllocator, Arithmetic* _Nonnull expr)
{
    ArithmeticSegment* self = StackAllocator_ClearAlloc(pAllocator, sizeof(ArithmeticSegment));

    self->super.type = kSegment_ArithmeticExpression;
    self->expr = expr;
    return (Segment*)self;
}

Segment* _Nonnull Segment_CreateVarRef(StackAllocatorRef _Nonnull pAllocator, VarRef* _Nonnull vref)
{
    VarRefSegment* self = StackAllocator_ClearAlloc(pAllocator, sizeof(VarRefSegment));

    self->super.type = kSegment_VarRef;
    self->vref = vref;
    return (Segment*)self;
}

#ifdef SCRIPT_PRINTING
void Segment_Print(Segment* _Nonnull self)
{
    switch (self->type) {
        case kSegment_VarRef:
            VarRef_Print(AS(self, VarRefSegment)->vref);
            break;

        case kSegment_ArithmeticExpression:
            fputs("\\(", stdout);
            Arithmetic_Print(AS(self, ArithmeticSegment)->expr);
            putchar(')');
            break;

        case kSegment_EscapeSequence:
            putchar('\\');
            // fall through

        case kSegment_String:
            Value_Write(&AS(self, LiteralSegment)->value, stdout);
            break;

        default:
            abort();
            break;
    }
}
#endif


////////////////////////////////////////////////////////////////////////////////
// MARK: -
// MARK: CompoundString
////////////////////////////////////////////////////////////////////////////////

CompoundString* _Nonnull CompoundString_Create(StackAllocatorRef _Nonnull pAllocator)
{
    return StackAllocator_ClearAlloc(pAllocator, sizeof(CompoundString));
}

void CompoundString_AddSegment(CompoundString* _Nonnull self, Segment* _Nonnull seg)
{
    if (self->lastSeg) {
        (self->lastSeg)->next = seg;
    }
    else {
        self->segs = seg;
    }

    self->lastSeg = seg;
}

#ifdef SCRIPT_PRINTING
void CompoundString_Print(CompoundString* _Nonnull self)
{
    Segment* seg = self->segs;

    while(seg) {
        Segment_Print(seg);
        seg = seg->next;
    }
}
#endif


////////////////////////////////////////////////////////////////////////////////
// MARK: -
// MARK: Atom
////////////////////////////////////////////////////////////////////////////////

static Atom* _Nonnull Atom_Create(StackAllocatorRef _Nonnull pAllocator, AtomType type, size_t nExtraBytes, bool hasLeadingWhitespace)
{
    Atom* self = StackAllocator_ClearAlloc(pAllocator, sizeof(Atom) + nExtraBytes);

    self->type = type;
    self->hasLeadingWhitespace = hasLeadingWhitespace;
    return self;
}

Atom* _Nonnull Atom_CreateWithCharacter(StackAllocatorRef _Nonnull pAllocator, AtomType type, char ch, bool hasLeadingWhitespace)
{
    return Atom_CreateWithString(pAllocator, type, &ch, 1, hasLeadingWhitespace);
}

Atom* _Nonnull Atom_CreateWithString(StackAllocatorRef _Nonnull pAllocator, AtomType type, const char* _Nonnull str, size_t len, bool hasLeadingWhitespace)
{
    Atom* self = Atom_Create(pAllocator, type, len + 1, hasLeadingWhitespace);

    self->u.stringLength = len;
    char* dst = Atom_GetMutableString(self);
    memcpy(dst, str, len);
    dst[len] = '\0';
    self->isPattern = (type == kAtom_Identifier && strpbrk(dst, "*?[")) ? true : false;
    return self;
}

Atom* _Nonnull Atom_CreateWithArithmeticExpression(StackAllocatorRef _Nonnull pAllocator, Arithmetic* _Nonnull expr, bool hasLeadingWhitespace)
{
    Atom* self = Atom_Create(pAllocator, kAtom_ArithmeticExpression, 0, hasLeadingWhitespace);

    self->u.expr = expr;
    return self;
}

Atom* _Nonnull Atom_CreateWithVarRef(StackAllocatorRef _Nonnull pAllocator, VarRef* _Nonnull vref, bool hasLeadingWhitespace)
{
    Atom* self = Atom_Create(pAllocator, kAtom_VariableReference, 0, hasLeadingWhitespace);

    self->u.vref = vref;
    return self;
}

Atom* _Nonnull Atom_CreateWithCompoundString(StackAllocatorRef _Nonnull pAllocator, AtomType type, struct CompoundString* _Nonnull str, bool hasLeadingWhitespace)
{
    Atom* self = Atom_Create(pAllocator, type, 0, hasLeadingWhitespace);

    self->u.qstring = str;
    return self;
}

#ifdef SCRIPT_PRINTING
void Atom_Print(Atom* _Nonnull self)
{
    if (self->hasLeadingWhitespace) {
        putchar(' ');
    }

    switch (self->type) {
        case kAtom_BacktickString:
            iprintf("`%s`", Atom_GetString(self));
            break;

        case kAtom_DoubleBacktickString:
            fputs("``", stdout);
            CompoundString_Print(self->u.qstring);
            fputs("``", stdout);
            break;

        case kAtom_SingleQuoteString:
            iprintf("'%s'", Atom_GetString(self));
            break;

        case kAtom_DoubleQuoteString:
            putchar('"');
            CompoundString_Print(self->u.qstring);
            putchar('"');
            break;

        case kAtom_EscapedCharacter:
            iprintf("\\%s", Atom_GetString(self));
            break;

        case kAtom_VariableReference:
            VarRef_Print(self->u.vref);
            break;

        case kAtom_ArithmeticExpression:
            putchar('(');
            Arithmetic_Print(self->u.expr);
            putchar(')');
            break;

        default:
            fputs(Atom_GetString(self), stdout);
            break;
    }
}
#endif


////////////////////////////////////////////////////////////////////////////////
// MARK: -
// MARK: ArithmeticExpression
////////////////////////////////////////////////////////////////////////////////

Arithmetic* _Nonnull Arithmetic_CreateLiteral(StackAllocatorRef _Nonnull pAllocator, bool hasLeadingWhitespace, const Value* value)
{
    LiteralArithmetic* self = StackAllocator_ClearAlloc(pAllocator, sizeof(LiteralArithmetic));

    self->super.type = kArithmetic_Literal;
    self->super.hasLeadingWhitespace = hasLeadingWhitespace;
    self->value = *value;
    return (Arithmetic*)self;
}

Arithmetic* _Nonnull Arithmetic_CreateCompoundString(StackAllocatorRef _Nonnull pAllocator, bool hasLeadingWhitespace, CompoundString* _Nonnull str)
{
    CompoundStringArithmetic* self = StackAllocator_ClearAlloc(pAllocator, sizeof(CompoundStringArithmetic));

    self->super.type = kArithmetic_CompoundString;
    self->super.hasLeadingWhitespace = hasLeadingWhitespace;
    self->string = str;
    return (Arithmetic*)self;
}

Arithmetic* _Nonnull Arithmetic_CreateBinary(StackAllocatorRef _Nonnull pAllocator, bool hasLeadingWhitespace, ArithmeticType type, Arithmetic* _Nonnull lhs, Arithmetic* _Nonnull rhs)
{
    BinaryArithmetic* self = StackAllocator_ClearAlloc(pAllocator, sizeof(BinaryArithmetic));

    self->super.type = type;
    self->super.hasLeadingWhitespace = hasLeadingWhitespace;
    self->lhs = lhs;
    self->rhs = rhs;
    return (Arithmetic*)self;
}

Arithmetic* _Nonnull Arithmetic_CreateUnary(StackAllocatorRef _Nonnull pAllocator, bool hasLeadingWhitespace, ArithmeticType type, Arithmetic* _Nullable expr)
{
    UnaryArithmetic* self = StackAllocator_ClearAlloc(pAllocator, sizeof(UnaryArithmetic));

    self->super.type = type;
    self->super.hasLeadingWhitespace = hasLeadingWhitespace;
    self->expr = expr;
    return (Arithmetic*)self;
}

Arithmetic* _Nonnull Arithmetic_CreateVarRef(StackAllocatorRef _Nonnull pAllocator, bool hasLeadingWhitespace, VarRef* _Nonnull vref)
{
    VarRefArithmetic* self = StackAllocator_ClearAlloc(pAllocator, sizeof(VarRefArithmetic));

    self->super.type = kArithmetic_VarRef;
    self->super.hasLeadingWhitespace = hasLeadingWhitespace;
    self->vref = vref;
    return (Arithmetic*)self;
}

Arithmetic* _Nonnull Arithmetic_CreateIfThen(StackAllocatorRef _Nonnull pAllocator, bool hasLeadingWhitespace, Arithmetic* _Nonnull cond, Block* _Nonnull thenBlock, Block* _Nullable elseBlock)
{
    IfArithmetic* self = StackAllocator_ClearAlloc(pAllocator, sizeof(IfArithmetic));

    self->super.type = kArithmetic_If;
    self->super.hasLeadingWhitespace = hasLeadingWhitespace;
    self->cond = cond;
    self->thenBlock = thenBlock;
    self->elseBlock = elseBlock;
    return (Arithmetic*)self;
}

Arithmetic* _Nonnull Arithmetic_CreateWhile(StackAllocatorRef _Nonnull pAllocator, bool hasLeadingWhitespace, Arithmetic* _Nonnull cond, Block* _Nonnull body)
{
    WhileArithmetic* self = StackAllocator_ClearAlloc(pAllocator, sizeof(WhileArithmetic));

    self->super.type = kArithmetic_While;
    self->super.hasLeadingWhitespace = hasLeadingWhitespace;
    self->cond = cond;
    self->body = body;
    return (Arithmetic*)self;
}

Arithmetic* _Nonnull Arithmetic_CreateTry(StackAllocatorRef _Nonnull pAllocator, bool hasLeadingWhitespace, Block* _Nonnull block, Block* _Nullable catchBlock)
{
    TryArithmetic* self = StackAllocator_ClearAlloc(pAllocator, sizeof(TryArithmetic));

    self->super.type = kArithmetic_Try;
    self->super.hasLeadingWhitespace = hasLeadingWhitespace;
    self->block = block;
    self->catchBlock = catchBlock;
    return (Arithmetic*)self;
}

Arithmetic* _Nonnull Arithmetic_CreateTryOptional(StackAllocatorRef _Nonnull pAllocator, bool hasLeadingWhitespace, Arithmetic* _Nullable expr, Block* _Nullable block)
{
    TryArithmetic* self = StackAllocator_ClearAlloc(pAllocator, sizeof(TryArithmetic));

    self->super.type = kArithmetic_TryOptional;
    self->super.hasLeadingWhitespace = hasLeadingWhitespace;
    self->expr = expr;
    self->block = block;
    return (Arithmetic*)self;
}

Arithmetic* _Nonnull Arithmetic_CreateRedirect(StackAllocatorRef _Nonnull pAllocator, bool hasLeadingWhitespace, Arithmetic* _Nonnull expr)
{
    RedirectArithmetic* self = StackAllocator_ClearAlloc(pAllocator, sizeof(RedirectArithmetic));

    self->super.type = kArithmetic_Redirect;
    self->super.hasLeadingWhitespace = hasLeadingWhitespace;
    self->expr = expr;
    return (Arithmetic*)self;
}

Redirection* _Nonnull RedirectArithmetic_AddRedirection(RedirectArithmetic* _Nonnull self, StackAllocatorRef _Nonnull pAllocator, uint8_t streams, bool isAppend)
{
    Redirection* rp = StackAllocator_ClearAlloc(pAllocator, sizeof(Redirection));

    rp->streams = streams;
    rp->isAppend = isAppend;

    if (self->lastRedir) {
        self->lastRedir->next = rp;
    }
    else {
        self->redirs = rp;
    }
    self->lastRedir = rp;
    self->streams |= streams;

    return rp;
}

void Redirection_AddAtom(Redirection* _Nonnull self, Atom* _Nonnull atom)
{
    if (self->lastAtom) {
        self->lastAtom->next = atom;
    }
    else {
        self->atoms = atom;
    }
    self->lastAtom = atom;
}

Arithmetic* _Nonnull Arithmetic_CreateDo(StackAllocatorRef _Nonnull pAllocator, bool hasLeadingWhitespace, Block* _Nonnull block)
{
    DoArithmetic* self = StackAllocator_ClearAlloc(pAllocator, sizeof(DoArithmetic));

    self->super.type = kArithmetic_Do;
    self->super.hasLeadingWhitespace = hasLeadingWhitespace;
    self->block = block;
    return (Arithmetic*)self;
}

Arithmetic* _Nonnull Arithmetic_CreateFor(StackAllocatorRef _Nonnull pAllocator, bool hasLeadingWhitespace, VarRef* _Nonnull vref, Arithmetic* _Nonnull array, Block* _Nonnull body)
{
    ForArithmetic* self = StackAllocator_ClearAlloc(pAllocator, sizeof(ForArithmetic));

    self->super.type = kArithmetic_For;
    self->super.hasLeadingWhitespace = hasLeadingWhitespace;
    self->vref = vref;
    self->array = array;
    self->body = body;
    return (Arithmetic*)self;
}

Arithmetic* _Nonnull Arithmetic_CreateArray(StackAllocatorRef _Nonnull pAllocator, bool hasLeadingWhitespace, ArithmeticType type)
{
    ArrayArithmetic* self = StackAllocator_ClearAlloc(pAllocator, sizeof(ArrayArithmetic));

    self->super.type = type;
    self->super.hasLeadingWhitespace = hasLeadingWhitespace;
    return (Arithmetic*)self;
}

void ArrayArithmetic_AddElement(ArrayArithmetic* _Nonnull self, StackAllocatorRef _Nonnull pAllocator, Arithmetic* _Nonnull expr)
{
    ArrayElement* ep = StackAllocator_ClearAlloc(pAllocator, sizeof(ArrayElement));

    ep->expr = expr;
    if (self->lastElement) {
        self->lastElement->next = ep;
    }
    else {
        self->elements = ep;
    }
    self->lastElement = ep;
}

Arithmetic* _Nonnull Arithmetic_CreateCommand(StackAllocatorRef _Nonnull pAllocator)
{
    CommandArithmetic* self = StackAllocator_ClearAlloc(pAllocator, sizeof(CommandArithmetic));

    self->super.type = kArithmetic_Command;
    self->super.hasLeadingWhitespace = true;
    return (Arithmetic*)self;
}

void CommandArithmetic_AddAtom(CommandArithmetic* _Nonnull self, Atom* _Nonnull atom)
{
    if (self->lastAtom) {
        (self->lastAtom)->next = atom;
    }
    else {
        self->atoms = atom;
    }

    self->lastAtom = atom;
}

#ifdef SCRIPT_PRINTING
void Arithmetic_Print(Arithmetic* _Nonnull self)
{
    static const char* gPrefix[] = {
        "+", "-", "!"
    };
    static const char* gInfix[] = {
        "|", "||", "&&", "==", "!=", "<=", ">=", "<", ">", "+", "-", "*", "/",
    };

    switch (self->type) {
        case kArithmetic_Command: {
            Atom* atom = AS(self, CommandArithmetic)->atoms;

            while(atom) {
                Atom_Print(atom);
                atom = atom->next;
            }
            break;
        }

        case kArithmetic_Pipeline:
        case kArithmetic_Disjunction:
        case kArithmetic_Conjunction:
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
            Arithmetic_Print(AS(self, BinaryArithmetic)->lhs);
            iprintf(" %s", gInfix[self->type - kArithmetic_Pipeline]);
            Arithmetic_Print(AS(self, BinaryArithmetic)->rhs);
            break;

        case kArithmetic_Positive:
        case kArithmetic_Negative:
        case kArithmetic_Not:
            fputs(gPrefix[self->type - kArithmetic_Positive], stdout);
            Arithmetic_Print(AS(self, UnaryArithmetic)->expr);
            break;

        case kArithmetic_Parenthesized:
            putchar('(');
            Arithmetic_Print(AS(self, UnaryArithmetic)->expr);
            putchar(')');
            break;

        case kArithmetic_Literal:
            Value_Write(&AS(self, LiteralArithmetic)->value, stdout);
            break;

        case kArithmetic_CompoundString:
            CompoundString_Print(AS(self, CompoundStringArithmetic)->string);
            break;

        case kArithmetic_VarRef:
            VarRef_Print(AS(self, VarRefArithmetic)->vref);
            break;

        case kArithmetic_If: {
            IfArithmetic* ie = AS(self, IfArithmetic);
            fputs("if ", stdout);
            Arithmetic_Print(ie->cond);
            putchar(' ');
            Block_Print(ie->thenBlock);
            if (ie->elseBlock) {
                fputs(" else ", stdout);
                Block_Print(ie->elseBlock);
            }
            break;
        }

        case kArithmetic_While: {
            WhileArithmetic* we = AS(self, WhileArithmetic);
            fputs("while ", stdout);
            Arithmetic_Print(we->cond);
            putchar(' ');
            Block_Print(we->body);
            break;
        }

        case kArithmetic_Do:
            fputs("do ", stdout);
            Block_Print(AS(self, DoArithmetic)->block);
            break;

        case kArithmetic_Redirect: {
            Redirection* rp = AS(self, RedirectArithmetic)->redirs;

            Arithmetic_Print(AS(self, RedirectArithmetic)->expr);
            while (rp) {
                Atom* atom = rp->atoms;

                fputs((rp->streams == kStream_In) ? " <" : (rp->streams == kStream_Out) ? " >" : (rp->streams == kStream_Err) ? " err>" : " all>", stdout);
                fputs((rp->isAppend) ? ">" : "", stdout);
                while (atom) {
                    Atom_Print(atom);
                    atom = atom->next;
                }
                rp = rp->next;
            }
            break;
        }

        case kArithmetic_For: {
            ForArithmetic* fe = AS(self, ForArithmetic);
            fputs("for ", stdout);
            VarRef_Print(fe->vref);
            fputs(" in ", stdout);
            Arithmetic_Print(fe->array);
            putchar(' ');
            Block_Print(fe->body);
            break;
        }

        case kArithmetic_Array: {
            ArrayElement* ep = AS(self, ArrayArithmetic)->elements;
            putchar('[');
            while (ep) {
                Arithmetic_Print(ep->expr);
                fputs((ep->next) ? ", " : "", stdout);
                ep = ep->next;
            }
            putchar(']');
            break;
        }

        case kArithmetic_Dictionary: {
            ArrayElement* ep = AS(self, ArrayArithmetic)->elements;
            putchar('{');
            while (ep) {
                Arithmetic_Print(ep->expr);
                fputs(": ", stdout);
                ep = ep->next;
                Arithmetic_Print(ep->expr);
                fputs((ep->next) ? ", " : "", stdout);
                ep = ep->next;
            }
            putchar('}');
            break;
        }

        case kArithmetic_Index:
            Arithmetic_Print(AS(self, BinaryArithmetic)->lhs);
            putchar('[');
            Arithmetic_Print(AS(self, BinaryArithmetic)->rhs);
            putchar(']');
            break;

        case kArithmetic_Try:
        case kArithmetic_TryOptional: {
            TryArithmetic* te = AS(self, TryArithmetic);
            fputs((self->type == kArithmetic_Try) ? "try " : "try? ", stdout);
            if (te->block) {
                Block_Print(te->block);
            }
            else {
                Arithmetic_Print(te->expr);
            }
            if (te->catchBlock) {
                fputs(" catch ", stdout);
                Block_Print(te->catchBlock);
            }
            break;
        }

        default:
            abort();
            break;
    }
}
#endif


////////////////////////////////////////////////////////////////////////////////
// MARK: -
// MARK: Expression
////////////////////////////////////////////////////////////////////////////////

Expression* _Nonnull Expression_CreateNull(StackAllocatorRef _Nonnull pAllocator)
{
    Expression* self = StackAllocator_ClearAlloc(pAllocator, sizeof(Expression));

    self->type = kExpression_Null;
    return (Expression*)self;
}

Expression* _Nonnull Expression_CreateArithmeticExpression(StackAllocatorRef _Nonnull pAllocator, Arithmetic* _Nonnull expr)
{
    ArithmeticExpression* self = StackAllocator_ClearAlloc(pAllocator, sizeof(ArithmeticExpression));

    self->super.type = kExpression_ArithmeticExpression;
    self->expr = expr;
    return (Expression*)self;
}

Expression* _Nonnull Expression_CreateAssignment(StackAllocatorRef _Nonnull pAllocator, Arithmetic* _Nonnull lvalue, Arithmetic* _Nonnull rvalue)
{
    AssignmentExpression* self = StackAllocator_ClearAlloc(pAllocator, sizeof(AssignmentExpression));

    self->super.type = kExpression_Assignment;
    self->lvalue = lvalue;
    self->rvalue = rvalue;
    return (Expression*)self;
}

Expression* _Nonnull Expression_CreateVarDecl(StackAllocatorRef _Nonnull pAllocator, unsigned int modifiers, VarRef* _Nonnull vref, struct Arithmetic* _Nonnull expr)
{
    VarDeclExpression* self = StackAllocator_ClearAlloc(pAllocator, sizeof(VarDeclExpression));

    self->super.type = kExpression_VarDecl;
    self->vref = vref;
    self->expr = expr;
    self->modifiers = modifiers;
    return (Expression*)self;
}

Expression* _Nonnull Expression_CreateBreak(StackAllocatorRef _Nonnull pAllocator, ExpressionType type, Arithmetic* _Nullable expr)
{
    BreakExpression* self = StackAllocator_ClearAlloc(pAllocator, sizeof(BreakExpression));

    self->super.type = type;
    self->expr = expr;
    return (Expression*)self;
}

Expression* _Nonnull Expression_CreateContinue(StackAllocatorRef _Nonnull pAllocator)
{
    ContinueExpression* self = StackAllocator_ClearAlloc(pAllocator, sizeof(ContinueExpression));

    self->super.type = kExpression_Continue;
    return (Expression*)self;
}

#ifdef SCRIPT_PRINTING
void Expression_Print(Expression* _Nonnull self)
{
    switch (self->type) {
        case kExpression_Null:
            break;

        case kExpression_ArithmeticExpression:
            Arithmetic_Print(AS(self, ArithmeticExpression)->expr);
            break;

        case kExpression_Assignment:
            Arithmetic_Print(AS(self, AssignmentExpression)->lvalue);
            fputs(" =", stdout);
            Arithmetic_Print(AS(self, AssignmentExpression)->rvalue);
            break;

        case kExpression_VarDecl: {
            VarDeclExpression* decl = AS(self, VarDeclExpression);

            fputs(((decl->modifiers & kVarModifier_Public) != 0) ? "public " : "internal ", stdout);
            fputs(((decl->modifiers & kVarModifier_Mutable) != 0) ? "var " : "let ", stdout);
            VarRef_Print(decl->vref);
            fputs(" =", stdout);
            Arithmetic_Print(decl->expr);
            break;
        }
        
        case kExpression_Break:
        case kExpression_Return:
        case kExpression_Throw: {
            BreakExpression* be = AS(self, BreakExpression);

            fputs((self->type == kExpression_Break) ? "break " : (self->type == kExpression_Return) ? "return " : "throw ", stdout);
            if (be->expr) {
                Arithmetic_Print(be->expr);
            } else {
                putchar('\n');
            }
            break;
        }

        case kExpression_Continue:
            puts("continue");
            break;

        default:
            abort();
            break;
    }

    putchar((self->isAsync) ? '&' : ';');
}
#endif


////////////////////////////////////////////////////////////////////////////////
// MARK: -
// MARK: ExpressionList
////////////////////////////////////////////////////////////////////////////////

void ExpressionList_Init(ExpressionList* _Nonnull self)
{
    self->exprs = NULL;
    self->lastExpr = NULL;
}

void ExpressionList_AddExpression(ExpressionList* _Nonnull self, Expression* _Nonnull expr)
{
    if (self->lastExpr) {
        (self->lastExpr)->next = expr;
    }
    else {
        self->exprs = expr;
    }
    self->lastExpr = expr;
}

#ifdef SCRIPT_PRINTING
void ExpressionList_Print(ExpressionList* _Nonnull self)
{
    Expression* expr = self->exprs;

    while(expr) {
        Expression_Print(expr);
        expr = expr->next;
        if (expr) {
            putchar('\n');
        }
    }
}
#endif


////////////////////////////////////////////////////////////////////////////////
// MARK: -
// MARK: Block
////////////////////////////////////////////////////////////////////////////////

Block* _Nonnull Block_Create(StackAllocatorRef _Nonnull pAllocator)
{
    Block* self = StackAllocator_ClearAlloc(pAllocator, sizeof(Block));

    ExpressionList_Init(&self->exprs);
    return self;
}

#ifdef SCRIPT_PRINTING
void Block_Print(Block* _Nonnull self)
{
    putchar('{');
    ExpressionList_Print(&self->exprs);
    fputs("}\n", stdout);
}
#endif


////////////////////////////////////////////////////////////////////////////////
// MARK: -
// MARK: Script
////////////////////////////////////////////////////////////////////////////////

#define MAX_CONSTANTS_TO_KEEP   64


Script* _Nonnull Script_Create(void)
{
    Script* self = calloc(1, sizeof(Script));

    atomic_init(&self->retainCount, 1);
    self->allocator = StackAllocator_Create(512, 4096);
    self->constantsPool = ConstantsPool_Create();
    ExpressionList_Init(&self->exprs);

    return self;
}

void Script_Reset(Script* _Nonnull self)
{
    StackAllocator_DeallocAll(self->allocator);
    self->functions = NULL;
    self->lastFunction = NULL;
    self->exprs.exprs = NULL;
    self->exprs.lastExpr = NULL;

    // Keep the constants around to allow for reuse. But don't let the pool grow
    // forever in an interactive shell
    if (ConstantsPool_GetCount(self->constantsPool) > MAX_CONSTANTS_TO_KEEP) {
        ConstantsPool_RemoveAll(self->constantsPool);
    }
}

void Script_AddFunction(Script* _Nonnull self, Function* _Nonnull function)
{
    function->script = self;
    if (self->lastFunction) {
        self->lastFunction->next = function;
    }
    else {
        self->functions = function;
    }
    self->lastFunction = function;
}

void Script_Retain(Script* _Nonnull self)
{
    (void)atomic_int_fetch_add(&self->retainCount, 1);
}

void Script_Release(Script* _Nullable self)
{
    if (self && atomic_int_fetch_sub(&self->retainCount, 1) == 1) {
        StackAllocator_Destroy(self->allocator);
        self->allocator = NULL;

        ConstantsPool_Destroy(self->constantsPool);
        self->constantsPool = NULL;

        self->exprs.exprs = NULL;
        self->exprs.lastExpr = NULL;
        free(self);
    }
}

#ifdef SCRIPT_PRINTING
void Script_Print(Script* _Nonnull self)
{
    ExpressionList_Print(&self->exprs);
    putchar('\n');
}
#endif

# Grammar

This chapter defines the formal and informal grammar rules of the language.

## Formal Grammar

```
script
    : expressions EOF
    ;

expressions:
    : expression*
    ;

expression
    : (varDeclExpression
        | assignmentExpression
        | arithmeticExpression
        | breakExpression
        | functionDeclaration
        | CONTINUE)? terminator
    ;

terminator
    : NL | SEMICOLON | AMPERSAND
    ;

varDeclExpression
    : (INTERNAL | PUBLIC)? (LET | VAR) VAR_NAME ASSIGNMENT arithmeticExpression
    ;

assignmentExpression
    : assignableExpression ASSIGNMENT arithmeticExpression
    ;

assignableExpression
    : VAR_NAME
    ;

breakExpression
    : (BREAK | RETURN) arithmeticExpression?
    | THROW arithmeticExpression
    ;

functionDeclaration
    : FUN dashedName OPEN_PARA (parameter (COMMA parameter)* COMMA?)? CLOSE_PARA block
    ;

parameter
    : dashedName? VAR_NAME COLON IDENTIFIER (ASSIGNMENT arithmeticExpression)?
    | VAR_NAME COLON IDENTIFIER '...'
    ;

dashedName
    : IDENTIFIER (MINUS IDENTIFIER)*
    ;

command
    : commandPrimaryFragment commandSecondaryFragment* redirection*
    ;

redirection
    : (LESS | ('err' | 'all')? GREATER GREATER?) commandSecondaryFragment+
    ;

commandPrimaryFragment
    : SLASH
    | IDENTIFIER
    | SINGLE_BACKTICK_STRING
    | doubleBacktickString
    ;

commandSecondaryFragment
    : IDENTIFIER
    | BREAK
    | CATCH
    | CONTINUE
    | DO
    | ELSE
    | FALSE
    | FOR
    | FUN
    | IF
    | INTERNAL
    | LET
    | NULL
    | TRY
    | TRY_OPTIONAL
    | VAR
    | WHILE
    | PUBLIC
    | RETURN
    | THROW
    | TRUE
    | ASSIGNMENT
    | PERCENT
    | PLUS
    | MINUS
    | ASTERISK
    | SLASH
    | EQEQ
    | NOEQ
    | LEEQ
    | GREQ
    | VAR_NAME
    | SINGLE_BACKTICK_STRING
    | doubleBacktickString
    | literal
    | (VAR_NAME | parenthesizedArithmeticExpression | arrayLiteral | dictionaryLiteral) indices
    ;

arithmeticExpression
    : tryOptionalExpression
    | disjunction
    ;

tryOptionalExpression
    : TRY_OPTIONAL (block | arithmeticExpression)
    ;

disjunction
    : conjunction (DISJUNCTION conjunction)*
    ;

conjunction
    : pipeline (CONJUNCTION pipeline)*
    ;

pipeline
    : logicalOperand (BAR command)*
    ;

logicalOperand
    : comparison
    | command
    ;

comparison
    : addition (comparisonOperator addition)*
    ;

comparisonOperator
    : EQEQ
    | NOEQ
    | LEEQ
    | GREQ
    | LESS
    | GREATER
    ;

addition
    : multiplication (additionOperator multiplication)*
    ;

additionOperator
    : PLUS
    | MINUS
    ;

multiplication
    : prefixUnaryExpression (multiplicationOperator prefixUnaryExpression)*
    ;

multiplicationOperator
    : ASTERISK
    | PERCENT
    | SLASH
    ;

prefixOperator:
    : PLUS
    | MINUS
    | BANG
    ;

prefixUnaryExpression
    : prefixOperator* primaryExpression
    ;

primaryExpression
    : literal
    | (VAR_NAME | parenthesizedArithmeticExpression | arrayLiteral | dictionaryLiteral) indices
    | conditionalExpression
    | loopExpression
    | tryExpression
    | doExpression
    ;

indices
    : (OPEN_BRACKET arithmeticExpression CLOSE_BRACKET)*
    ;

arrayLiteral
    : OPEN_BRACKET (arithmeticExpression (COMMA arithmeticExpression)* COMMA?)? CLOSE_BRACKET
    ;

dictionaryLiteral
    : OPEN_BRACE (dictionaryEntry (COMMA dictionaryEntry)* COMMA?)? CLOSE_BRACE
    ;

dictionaryEntry
    : arithmeticExpression COLON arithmeticExpression
    ;

doExpression
    : DO block redirection*
    ;

forExpression
    : FOR VAR_NAME 'in' arithmeticExpression block
    ;

parenthesizedArithmeticExpression
    : OPEN_PARA arithmeticExpression CLOSE_PARA
    ;

conditionExpression
    : ifExpression
    ;

ifExpression
    : IF arithmeticExpression block (NL* ELSE block)?
    ;

loopExpression
    : whileExpression
    | forExpression
    ;

whileExpression
    : WHILE arithmeticExpression block
    ;

tryExpression
    : TRY block (NL* CATCH block)?
    ;

block
    : OPEN_BRACE statements CLOSE_BRACE
    ;

literal
    : FALSE
    | NULL
    | TRUE
    | INTEGER
    | SINGLE_QUOTED_STRING
    | doubleQuotedString
    ;

doubleBacktickString
    : DOUBLE_BACKTICK
        ( STRING_SEGMENT(dbt_mode)
        | ESCAPE_SEQUENCE(dbt_mode)
        | escapedArithmeticExpression(dbt_mode)
        | VAR_NAME(dbt_mode)
      )* DOUBLE_BACKTICK(dbt_mode)
    ;

doubleQuotedString
    : DOUBLE_QUOTE
        ( STRING_SEGMENT(dq_mode)
        | ESCAPE_SEQUENCE(dq_mode)
        | escapedArithmeticExpression(dq_mode)
        | VAR_NAME(dq_mode)
      )* DOUBLE_QUOTE(dq_mode)
    ;

escapedArithmeticExpression
    : ESCAPED_EXPRESSION arithmeticExpression(default) CLOSE_PARA(default)
    ;
```

## Informal Grammar Rules

* Prefix operators must exhibit whitespace on the left side and no whitespace on the right side
* Postfix operators must exhibit whitespace on the right side and no whitespace on the left side
* Infix operators must either exhibit whitespace on both sides or on neither side
* The last expression in a script file is accepted even if there is no '\n', ';' or '&' terminator
* The last expression inside a block is accepted even if there is no '\n', ';' or '&' terminator
* Only an arithmeticExpression may be terminated by '&'. It has to consist of at least one token
* The 'break' and 'continue' keywords may only appear inside of a loop body
* A character sequence enclosed by single or double backticks indicates that the character sequence names an external command
* A command name is the longest sequence of a commandPrimaryFragment followed by 0 or more command SecondaryFragment instances which are not separated by whitespace
* There must be whitespace between a command name and an opening parenthesis. `foo(1)` is an error
* The operators '&&' and '||' end a command. All other operators in a command are plain text and become part of the command parameters
* A command parameter is a pattern if its IDENTIFIER or ASTERISK tokens contain an unescaped '*', '?' or a '[' with a matching ']'. It is replaced with the paths that match it
* A single command parameter is the longest sequence of commandSecondaryFragment instances which are not separated by whitespace
* a string that is enclosed in single or double backticks and that appears as part of a command name forces the resolution of the command name to an external command. Thus none of the internal commands are considered in this case
* a string that is enclosed in single or double backticks and that appears as part of a command parameter is treated as a plain string with no special semantics
* Escaping a character outside of a double quoted string effectively turns the escaped character into an identifier character
* Escaping the LF or CRLF character(s) outside a double quoted string replaces the LF/CRLF sequence with an empty string and does not terminate the identifier that is currently being lexed
* Adjacent tokens are merged into a single token under the following circumstances:
  * A sequence of non-whitespace separated IDENTIFIER tokens
  * A homogenous or heterogenous sequence of non-whitespace separated single and double quoted strings
  * A homogenous or heterogenous sequence of non-whitespace separated single or double backtick strings
* The result of evaluating a variable reference or a sub-expression is merged without intervening whitespace with the result of surrounding rules/tokens, if:
  * A homogenous or heterogenous sequence of non-whitespace separated variable references and sub-expressions
  * heterogenous sequence of variable references, sub-expressions and IDENTIFIER tokens

A `{` ends a command and starts a block if the command is part of the expression between `if`, `while` or `for` and the block. This does not apply to a command in parentheses, brackets or braces. Everywhere else, a `{` in the arguments of a command starts a dictionary.

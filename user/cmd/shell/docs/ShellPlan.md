# Shell Virtual Machine and Language: Design and Implementation Plan

**Status:** 2026-12-28. Phase 1 is done and tested. Phase 2: the design of topic A is written and waits for approval.

Phase 1 (internal organization) is designed in detail. Phase 2 (language) is a feasibility study with a recommended order. Each of its topics gets its own detailed design before work on it starts.

## Goals

1. Organize the shell as Parser -> Interpreter -> Virtual Machine -> Command Handler.
2. Pass arguments and results as typed values on the VM stack. Only the handler for external commands converts them to strings.
3. Replace libclap inside the shell with an argument parser that works on the VM stack.
4. Build the language features on top of this: capture, exceptions, arrays, functions, pipes, redirection, jobs and objects.

Compatibility with bash, zsh or ksh is not a goal.

## Feasibility

| Goal | Feasible | Depends on / main problem |
|---|---|---|
| VM, stack frames, typed arguments | Yes | The user stack of the shell is only 4KB (see Constraints) |
| Own argument parser | Yes | Has to tell the option `-n` from the string "-n" (see Words) |
| No `$` in front of variables | Yes, with one restriction | An argument like `bar` in `echo bar` is ambiguous (see Phase 2) |
| Exceptions | Yes | Errors already propagate and the VM knows how to unwind the stack |
| Value capture | Yes | Exceptions |
| Arrays, dictionaries | Yes | Same reference counting and copy-on-write as strings |
| Functions | Yes | The AST has to outlive the line that declares it |
| Redirection, pipes | Yes | A pipe with a builtin in it needs concurrent reading and writing |
| Background external commands, job control | Yes | The kernel and tty already have what we need |
| Background builtins | Yes | They run in the shell process on a vcpu of a dispatch queue. Requires reentrant commands |
| Objects between builtins | Yes | Arrays and dictionaries |
| Objects to and from external commands | Yes | Guessing the type of the output is risky (see Phase 2) |

## Constraints

* **The main vcpu has a 4KB user stack** (`PROC_DEFAULT_USER_STACK_SIZE`) and nothing detects an overflow. Parser and interpreter are recursive: every nesting level of an expression goes through about 10 C functions in each of them. This limits nesting today and rules out recursive functions.
* **There is no fork.** A child shell has to load the shell again. Without virtual memory this means a second copy of its code in memory.
* **Process concurrency is scoped.** The kernel terminates the children of a process when the process terminates. A command never outlives the shell that started it.
* **A pipe buffers 1KB.** A writer blocks if nobody reads.
* **No virtual memory.** A stack can not grow in place. Memory is tight on a 2MB machine.

---

# Phase 1: Internal Organization

## Components

| Component | Responsibility |
|---|---|
| Parser | Text -> AST |
| Interpreter | Walks the AST. Evaluates operators and control flow. Pushes arguments and asks the VM to call a command. Knows nothing about processes, argv or the environment |
| VM | Owns the value stack, the frames, the variable scopes, the command table and the current output stream. Calls handlers |
| Command handler | Native C function: a builtin or `excom` |

`excom` is the handler that the VM calls if the command table has no entry for a name. It is the only code that knows the search path, argv, the environment, `proc_spawn()` and `proc_waitchild()`.

## The Value Stack

* It has a fixed size (1024 values, 12KB). A push on a full stack is an error that ends the script.
* Values therefore never move and handlers may hold pointers to them. This also means that the argv of a command can point to the strings on the stack.

## Stack Frame

```
            |  temporaries of the callee  |
            |  argument n-1               |
            |  ...                        |
   args ->  |  argument 0                 |
            |  name of the command        |
            |  values of the caller       |
```

The bookkeeping data is not a value and does not belong on the value stack. It lives in a C structure that the VM links into a chain:

```c
typedef struct Frame {
    struct Frame* _Nullable     caller;
    const char* _Nonnull        name;       // name under which the command was invoked
    Value* _Nonnull             args;       // argument 0
    size_t                      argc;
    Value                       result;     // Void until the callee sets it
    int                         status;     // exit status. 0 until the callee sets it
    char** _Nullable            argv;       // only created on demand
} Frame;
```

### Calling Convention

| Step | Who | What |
|---|---|---|
| 1 | Interpreter | Evaluates the name and then the arguments from left to right. Each one leaves exactly one value on the stack |
| 2 | Interpreter | Calls `VM_Call(vm, argc, isForcedExternal, &status)` |
| 3 | VM | Sets up the frame. Looks up the handler, or takes `excom` |
| 4 | Handler | Parses its arguments. May push any number of temporaries. Sets the result and the exit status |
| 5 | VM | Pops temporaries, arguments and the name, pushes the result and returns the exit status |

Rules:

* **Arguments** belong to the frame. The callee may read and convert them in place. It may not pop them.
* **Temporaries** belong to the callee. It does not have to pop them.
* **Result:** `Frame_SetResult()` retains the value. A callee that doesn't set a result returns Void.
* **Errors:** the return value of a handler is a shell error code (e.g. `ENOCMD`, `EINTERRUPTED`) and means that the script can not go on. A command that ran and failed returns 0 and sets `status`.

The name is on the stack because it may be computed, e.g. ``` ``$cmd`` ```. Its slot is also what guarantees that there is space for the result.

### Differences to the Original Idea

The original idea has an epilogue in every handler which pops the frame and pushes the result and the exit status.

* **The VM pops the frame, not the handler.** A handler may then return from anywhere and can't unbalance the stack. Most builtins today have several paths that each have to push exactly one value.
* **The exit status is not pushed.** Every expression leaves exactly one value on the stack. A second one would be a special case for all operators. The interpreter gets the status from `VM_Call()` and decides whether to throw.

## Words

If all arguments are plain values, a command can't tell the option `-n` from a string that happens to be `"-n"`. Also, `007` must not turn into 7.

A **word** is an argument that starts with unquoted text. The interpreter marks its value with `kValueFlag_Word`. The flag disappears when the value is assigned to a variable or used in an expression.

| Written as | Value | Word |
|---|---|---|
| `hello` | String "hello" | yes |
| `7`, `-5` | Integer | yes |
| `007`, `2024-01-05`, `99999999999` | String | yes |
| `true`, `nil` | Bool, Void | yes |
| `-n`, `--size=5` | String | yes |
| `"-n"`, `'-n'` | String | no |
| `$x`, `(1 + 2)` | type of the expression | no |
| `abc$x`, `--size=$x` | String | yes |
| `$x"abc"` | String | no |

* A literal turns into an Integer, Bool or Void only if converting it back gives exactly the same text. So nothing is ever lost on the way to an external command.
* **Only a word can be an option.** `delete $file` is safe even if `$file` is "-r". This removes a classic problem of Unix shells.
* A parameter of type String accepts every word as its text, but a Void that is not a word is an error. `delete $x` fails if `$x` is `nil` instead of deleting a file named "nil".
* Everything in the argv of the shell process itself is a word.

`excom` accepts all types except a Void that is not a word. It can not pass the distinction between a word and other strings on to an external command, since argv has only strings.

## Ignored Results

A result that nobody has picked up is still on the stack after its expression has been executed:

* **Interactive shell:** the shell prints it and pops it. The next line starts with an empty stack.
* **Script:** the shell pops it and warns the user on stderr: "Warning: line 12: result is ignored.". This is like a C function that is called without a cast to void. Void is never reported. The shell warns only once per expression, since the expression may be inside of a loop.

Open: how does a script say that it wants to ignore a result?

## Argument Parser

Modeled after libclap, but it reads the arguments from the frame. The declaration is constant and the parsed values go into a structure of the handler:

```c
typedef struct args {
    bool        noline;
    bool        nospace;
    arg_list_t  strs;           // { Value* values; size_t count; }
} args_t;                       // ARG_DECL() expects this name

static ARG_DECL(params,
    ARG_USAGE("echo [-n | --noline] [-s | --nospace] <strings ...>"),

    ARG_BOOL('n', "noline", noline, "Do not output a newline"),
    ARG_BOOL('s', "nospace", nospace, "Do not output a space between arguments"),
    ARG_VARARG(strs)
);

int cmd_echo(VM* _Nonnull vm, Frame* _Nonnull f)
{
    args_t args = {0};

    if (!Frame_ParseArgs(vm, f, params, &args)) {
        return 0;       // error or --help. The status is already set
    }

    for (size_t i = 0; i < args.strs.count; i++) {
        Value_Write(&args.strs.values[i], vm->out);
        ...
    }
    return 0;
}
```

* **No static variables.** Static parameters have to be reset by hand, which is easy to forget (`echo` does not reset its list of strings today). They also break as soon as a handler can call another handler, e.g. a sort command that calls a comparison function.
* **Types:** Bool, Integer and Enum are stored as C values. Strings are stored as `const char*`, values of any type as `const Value*` and variable arguments as `arg_list_t`.
* **Conversions** happen in place in the argument slot or in a temporary of the frame. The frame owns the memory, so the handler never frees anything.
* **Conversion rules:** a word is converted to the type of the parameter if its text allows it. Other values have to have the right type already, except that an Integer or Bool is accepted for a String. nil is not accepted for a String, unless it is a word.
* **Labels:** only a word can be a label. `-5` is a number and never a label.
* **`--label=value`** arrives as a single word. The parser splits it.
* **Supported:** required, optional, positional and variable arguments, subcommands (`file size`), clustered options, `--`, and generated help.
* A declaration can be built at runtime. Functions written in the shell language use the same parser in phase 2.

### The Arguments of the Shell

`main()` creates the shell, pushes argv as words, sets up a frame and parses it like a builtin would. It then pops the arguments. The path of the script (or the command) is copied first, since it is still needed.

## Variables

Variables stay in the scopes of `RunStack`. The scope chain moves into the VM, but not onto the value stack. A variable in a stack slot requires that names are resolved to slots before execution. This doesn't work for the global scope of an interactive shell, which grows with every line, and public variables have to be found by name anyway.

Slots for the local variables of functions are a possible optimization later. It would not change the language.

## Reentrancy

A background expression in phase 2 gets a VM and an interpreter of its own and runs on another vcpu of the shell process. Phase 1 has to make this possible:

* A VM and an interpreter are ordinary objects. There may be more than one.
* Commands have no mutable static variables. The argument structure takes care of the parameters. `list` and `proc` have static work buffers in addition to that.
* Commands get everything they need from the VM: output stream, variables, foreground state. They don't use `stdout` directly.
* Two VMs do not share values. Values are copied when a VM is created, so that reference counts don't have to be atomic.

## Rules for Every Step

* Every step leaves a shell that builds without warnings and passes `shell_tests.sh`. It ends with at least one commit.
* Every step adds tests for what it changes.
* The size of the shell is checked after every step (94003 bytes before step 1).

## Overview

| Step | Content | Risk |
|---|---|---|
| 1 | Stack size and nesting limit | Medium |
| 2 | VM, frames, `excom` | **High** |
| 3 | Words and typed arguments | Medium |
| 4 | Argument parser, first builtins, arguments of the shell | Medium |
| 5 | Move the other builtins, remove libclap | Low |
| 6 | Output stream of the VM | Low |

### Step 1: Stack Size and Nesting Limit

* The shell runs on a vcpu with a 32KB stack. The main vcpu relinquishes itself, which frees its own stack.
* Parser and interpreter check how much stack is left and stop with the error "Nested too deeply". The limit comes from the bounds of the stack (`vcpu_info()`) and not from a level count. So it is correct for a stack of any size and for every mix of functions.
* 4KB are set aside for code that doesn't check the limit, like the commands and libc.

### Step 2: VM, Frames, excom

* Add `VM` and `Frame`. Move the op-stack, run stack, command table and environment cache into the VM. Make the op-stack a fixed size.
* Change the signature of the handlers. A temporary bridge builds an argv from the frame, so that the builtins continue to use libclap for now.
* Move the code for external commands to `excom`.
* The stack limit moves from the interpreter to the VM.
* An error message now names the external command that could not be run: "Error: foo: Unknown command.". No other visible change.
* `ArgumentVector` is not needed anymore. argv points to the strings on the stack.

### Step 3: Words and Typed Arguments

* Add the word flag. The interpreter pushes typed arguments instead of strings.
* Only `excom` and the bridge convert arguments to strings (`Frame_GetArgv()`).
* Add the warning about ignored results. The nodes of expressions now have a line number.

### Step 4: Argument Parser

* Add the parser (`Args.h`) and its tests. Integer, Enum and Value parameters and `--label=value` are not used by any of the commands below. Integer parameters are tested in step 5 (`proc`, `exit`). No builtin needs the other ones yet.
* Move `echo`, `exists`, `load`, `save` and `file` over. They cover all kinds of parameters.
* Move the arguments of the shell itself over.

### Step 5: Remove libclap

* Move the other builtins over. Remove the bridge and libclap. Only `excom` needs an argv now and creates it on its own.
* Remove the remaining mutable static variables from the builtins.

### Step 6: Output Stream of the VM

* Builtins write to `vm->out` instead of `stdout`. Errors still go to `stderr`.
* libflowterm is not redirected with `ft_settermout()`, because this would affect all VMs of the process. Instead `list` only uses colors if `vm->out` is `termout`. So captured output never contains escape sequences.
* `cls`, the line reader and the questions of `exit`, `logout` and `shutdown` always use the terminal.
* `excom` flushes `vm->out` before it starts a command. An external command writes to the file descriptor and not to `vm->out`. Capturing its output needs a pipe (phase 2).
* This prepares capture and redirection: `fopen_memory()` captures the output of a builtin.

---

# Phase 2: Language

## Recommended Order

| Topic | Why here |
|---|---|
| A. Variables without `$`, call syntax | Everything that follows adds syntax |
| B. Exceptions | Capture, functions and pipes need a way to report failure |
| C. Capture of external commands | First user of exceptions |
| D. Arrays and dictionaries | Needed for objects and variable arguments |
| E. Functions | Uses arrays for variable arguments |
| libflowterm contexts | Makes the terminal library reentrant. Needed before F and G |
| F. Pipes and redirection | Uses capture. Both are about connecting descriptors |
| G. Background and job control | A job is a whole expression, including pipes |
| H. Objects and JSON | Builtins return data instead of text |

## A. Variables Without `$` and Call Syntax

There is a real conflict here. In `copy a b` the words are strings. In `echo bar` inside of `fun foo(bar: Int)` the word is meant to be a variable. Looking up the variable first and falling back to a string is not an option: declaring a variable named `a` would then change what `copy a b` does. So the syntax alone has to decide, without looking at which variables or commands exist.

### Two Forms

| Form | Arguments are | Example |
|---|---|---|
| Command | words | `copy a b`, `echo $bar`, `echo (bar + 1)` |
| Call | expressions | `copy("a", dst)`, `echo(bar)`, `ext(foo: 1, b: 3, x)` |

`name(` without whitespace is a call. `name (` is a command with an argument in parentheses. Both forms push the same frame. The handler can't tell the difference.

`$name` always means the variable. It is required in words and strings and optional everywhere else.

### Start of a Line

| Text | Meaning |
|---|---|
| `name = ...` | assignment |
| `name(...)` | call |
| `name ...` | command |

A line that starts with a name is never a calculation, because `echo * 2` and `x * 2` look the same. This matters for the last line of a block, which is the value of the block: it has to be `$x * 2` or `(x * 2)`. `return x * 2` (topic E) and `break x * 2` don't have this problem.

### Inside of an Expression

This is the right side of `=`, the condition of an `if` or `while`, everything in parentheses, `\(...)` in a string, an argument of a call and the value of `break`. What follows the name decides:

| What follows the name | Meaning | Example |
|---|---|---|
| `(` without whitespace | call | `let n = max(a, b)` |
| end of the expression: newline, `;`, `&`, `)`, `,`, `{`, `}`, `\|` | variable | `let y = x`, `if done {` |
| `==`, `!=`, `<=`, `>=`, `&&`, `\|\|` | variable | `if x == y {` |
| `+`, `-`, `*`, `/`, `%`, `<`, `>` with whitespace on both sides or on neither side | variable | `let y = x + 1`, `while i<10 {` |
| anything else | command | `let e = exists $file`, `let x = foo -n 5` |

* Whitespace around operators already works like this according to the grammar ("Infix operators must either exhibit whitespace on both sides or on neither side").
* **A command without arguments needs parentheses:** `let dir = pwd()`. `let dir = pwd` reads a variable. The error message for an undefined variable points this out if there is a command with this name.
* `x -1` is a command `x` with the argument `-1`.
* A command whose name is not a plain name has to be put in backticks here, e.g. `` `foo-bar` `` and `` `foo.sh` ``. `foo-bar` is a subtraction. `foo.bar` is an error for now and is reserved for the fields of objects. Names that start with `/` or `.` are always commands.
* `global:x` and `script:x` still need the `$`. `x: 1` is a label.
* A command after a `|` is always a command.

### Labels in Calls

A label becomes an option, so that the argument parser and external commands understand it:

| Call | Frame |
|---|---|
| `foo(bar: 1)` | word `--bar`, Integer 1 |
| `foo(b: 1)` | word `-b`, Integer 1 |
| `foo(bar: true)` | word `--bar` |
| `foo(bar: false)` | word `--no-bar` |

An argument without a label is never an option, no matter what it contains: `list("--all")` lists a directory named `--all`. This does not work for external commands, since they only see strings.

Newlines are allowed after the `(` and after a `,`.

### Compatibility

Scripts with `$` continue to work. The exceptions are a command without arguments inside of an expression (`let $d = pwd`, `(pwd)`) and a line of the form `name = ...`.

### Implementation

1. **Names in expressions.** An identifier may contain `,`, `:` and `.` today, because it is made for words. The lexer gets a function that scans a plain name (letters, digits, `_`) from the start of the current token and tells what follows it. The parser uses it to choose between variable, call and command. Declarations and assignments accept a name without `$`.
2. **Calls.** New AST node with a name and a list of expressions with optional labels. The interpreter pushes the arguments and uses `VM_Call()`.
3. **Error messages, docs, demos and tests.** The grammar changes in `Grammar.md`, `Semantic.md` (which says that `foo + 1` is always a command) and `Variables.md`.

## B. Exceptions

* A nonzero exit status throws. The error has the command name, the status and a message.
* `try { } catch { }` is an expression, like `if` and `while`.
* The interpreter records the stack depth, scope and frame at the `try` and returns to them. This is what `while` already does for `break` and `continue`.
* This changes behavior: a failing command ends a script today only on paper (see `Semantic.md`).
* `try? <expression>` drops the error and moves on. Open: its result if there was an error (proposed: `nil`).
* An uncaught error should show the line number. Tokens have it, the AST doesn't yet.

## C. Capture

* The interpreter knows from the syntax whether a value is needed: `let x = cmd()`, `(cmd arg)` and pipes capture, a command on a line of its own does not.
* `excom` connects stdout to a pipe and reads until the end. stdin and stderr stay on the terminal.
* A single trailing newline is removed.

## D. Arrays and Dictionaries

* They have value semantics with reference counting and copy-on-write. There can't be cycles, so no garbage collector is needed.
* Open: literal syntax, how `excom` passes an array on (proposed: one argument per element) and whether dictionaries keep their order (proposed: yes).

## E. Functions

* A function keeps the script that contains it alive. The AST and the constants pool are reset for every line today.
* A function sees its own variables and the global ones, not those of its caller.
* `fun foo(bar bar: Int, hicks: String)` can be mapped directly to a declaration for the argument parser: `foo --bar 1 "hello"` or `foo(bar: 1, "hello")`.

## libflowterm Contexts

Everything that libflowterm knows about the terminal is in global variables: the streams, the type and capabilities of the terminal, the event queue, the state of the input parser, the buffer for escape sequences and the current input and mouse modes. All of this moves into a context:

```c
typedef struct ft_ctx* ft_ctx_t;

extern ft_ctx_t _Nullable ft_ctx_create(FILE* _Nullable infile, FILE* _Nonnull outfile);
extern void ft_ctx_destroy(ft_ctx_t _Nullable ctx);
extern void ft_ctx_reset(ft_ctx_t _Nonnull ctx);
...
```

* Every `ft_xxx()` function gets an `ft_ctx_xxx()` version that does the work. `ft_init()` creates the default context. The existing functions become macros that pass the default context, so that they cost no additional call. Existing programs don't change.
* `termin` and `termout` stay global variables. They are the streams of the default context.
* `infile` may be NULL for a context that is only used for output. It doesn't need an event queue, which is the biggest part of a context (about 1.5KB).
* **A context makes the library reentrant. It does not make a terminal shareable:** a context may only be used by one vcpu at a time, two contexts on the same terminal still mix up their escape sequences and colors, and only one context should read from a terminal. `O_NONBLOCK` belongs to the descriptor and not to the context.
* libreadline gets an optional context in `rl_create_info_t`.
* The VM gets a context for `vm->out`. `list` then no longer has to compare `vm->out` with `termout`: a context whose output isn't a terminal ignores colors on its own.

## F. Pipes and Redirection

* A pipe is executed as a whole and not command by command. Neighboring external commands are connected directly, so that the data does not go through the shell and `ext | ext` works with endless output.
* An external command between two builtins needs to be fed and drained at the same time. Otherwise both sides block once 1KB is buffered. The event monitor handles this in a single vcpu.
* `>` and `<` are allowed as argument text today, e.g. `echo 5 > 3`. They become redirections in commands and stay comparisons in expressions.
* Open: `let x = (sort < names)` is a comparison according to the rules of topic A, since `sort` has no arguments.

## G. Background and Job Control

### Scoped Concurrency

The model is similar to Kotlin's coroutines and not to the one of Unix shells: a concurrent command never outlives the scope that started it.

* `cmd&` starts `cmd` and moves on to the next expression right away. It is shorthand for a theoretical builtin `launch cmd`.
* The enclosing scope waits at its end until everything that was started in it is done, and picks up the results. `{ a&; b& }` runs both commands at the same time and is done when both are done.
* A script and an interactive shell work exactly the same way. Both are a scope. The scope of an interactive shell closes when the shell exits. It then takes care of the commands that are still running.
* There are no orphaned processes. A process that should live longer will be spawned as a daemon in the future and then becomes a child of the `systemd` that manages the session.

`&` only promises that a command runs concurrently *somehow*. Whether this is a process, a vcpu or neither is up to the shell. No part of the language may depend on it, and the documentation must not promise a sub-shell.

### Blocks

In `{ a; b }&` the `&` applies to the block as a whole. The block is one unit that runs in the background. Inside of it, everything works like in any other block:

* The expressions run one after the other. `;` is just a separator, like in Kotlin or Swift. It says nothing about errors, unlike in bash.
* If `a` throws then `b` doesn't run. The background processing of the block ends when the exception leaves the block.
* `try? a` drops the error of `a` and moves on to the next expression.
* The result of the block is available once the whole block is done, and not earlier.

### Implementation

* The interpreter looks at the AST of the expression in front of the `&` first.
* **A single external command or a pipe of external commands:** `excom` spawns them and doesn't wait.
* **Everything else:** the whole expression becomes a work item for a concurrent dispatch queue. E.g. a pipe that mixes builtins and external commands, or a block. A block needs an interpreter even if it has no builtins, since something has to run its commands one after the other. The work item has its own VM and interpreter. External commands are still processes.
* A pipe is atomic. `(<cmd1> | <cmd2>)&` is valid, `<cmd1>& | <cmd2>` is a syntax error. A pipe without `&` runs synchronously.
* All external commands of a job belong to one process group. The event monitor tells the shell when they change state. Kernel and tty support process groups, stop and continue.

### Open Questions

* The workers of libdispatch have a 4KB stack. `dispatch_attr_t` needs a stack size.
* The current directory belongs to the process. A `cd` in the background would change it for the whole shell. Proposed: every VM has its own directory and passes it to `proc_spawn()`.
* Which variables does a background expression see? Proposed: a copy of the visible ones. Changes to them are lost.
* What happens to running commands when their scope doesn't end normally? Proposed: a scope that reaches its end waits. A scope that is left by an exception, by Ctrl-C or by `exit` terminates them first. Leaving an interactive shell counts as `exit`.
* Who receives an exception that leaves a background expression? Proposed: the enclosing scope, like in Kotlin. It terminates the other commands of the scope and throws the exception itself. The scope of an interactive shell only prints the error.
* Is every block a scope? Proposed: yes. This means that `while ... { a& }` waits at the end of every iteration and `if ... { a& }` at the end of the `if`.
* How does a scope return the results of several commands? This may need a variant of `&` that returns a handle, like `async` in Kotlin.
* The AST has to stay alive until the job is done (same problem as with functions).
* A builtin can't be stopped with Ctrl-Z and has to look for an interrupt itself.

## H. Objects and JSON

* `list` returns an array of dictionaries. `sort` works on it. The shell prints whatever is left in the end, e.g. as a table.
* Open: a script doesn't print a result that nobody picks up, but warns about it (see Ignored Results). So how does `list` on a line of its own print in a script? Proposed: `list | print`, or `list` prints by itself if its result isn't used.
* **Guessing the type of the output of an external command is risky.** The type of `let x = (type file)` would depend on what is in the file, and "007" would become 7. Proposed: the output is a String. An explicit conversion, e.g. `ext | json`, turns it into an object.
* Similarly, a program that filters text would receive JSON from `list | ext`. Proposed: strings are passed as they are, an array of strings as lines and everything else as JSON.

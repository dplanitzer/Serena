# Shell Virtual Machine and Language: Design and Implementation Plan

**Status:** 2026-12-29. Phase 1 and the topics A to E are done and tested. libflowterm contexts: done and tested. Topic F: redirection is done and tested. Pipes, streams and lazy builtins are done and tested. Topic G: designed and agreed. Step 1 is done and tested. Step 2 is done and tested. Step 3 is done and tested. Steps 4 and 5 are done and tested. This completes topic G. Topic H: designed and agreed, implementation deferred. Topic I: designed and agreed. Step 1 is done and tested. Step 2 is done and tested. Step 3 is implemented.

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
| No `$` in front of variables | Dropped | Names of variables and commands would be ambiguous (see topic A) |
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
| `true`, `null` | Bool, Void | yes |
| `-n`, `--size=5` | String | yes |
| `"-n"`, `'-n'` | String | no |
| `$x`, `(1 + 2)` | type of the expression | no |
| `abc$x`, `--size=$x` | String | yes |
| `$x"abc"` | String | no |

* A literal turns into an Integer, Bool or Void only if converting it back gives exactly the same text. So nothing is ever lost on the way to an external command.
* **Only a word can be an option.** `delete $file` is safe even if `$file` is "-r". This removes a classic problem of Unix shells.
* A parameter of type String accepts every word as its text, but a Void that is not a word is an error. `delete $x` fails if `$x` is `null` instead of deleting a file named "null".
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
* **Conversion rules:** a word is converted to the type of the parameter if its text allows it. Other values have to have the right type already, except that an Integer or Bool is accepted for a String. null is not accepted for a String, unless it is a word.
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
* Two VMs do not share values. Values are copied when a VM is created, so that reference counts don't have to be atomic. (Changed by topic G: the reference counts are atomic now and VMs do share values.)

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
* libflowterm is not redirected with `ft_settermout()`, because this would affect all VMs of the process. Instead the VM has a terminal context for `vm->out`, which ignores colors if the output isn't a terminal. So captured output never contains escape sequences.
* `cls`, the line reader and the questions of `exit`, `logout` and `shutdown` always use the terminal.
* `excom` flushes `vm->out` before it starts a command. An external command writes to the file descriptor and not to `vm->out`. Capturing its output needs a pipe (phase 2).
* This prepares capture and redirection: `fopen_memory()` captures the output of a builtin.

---

# Phase 2: Language

## Recommended Order

| Topic | Why here |
|---|---|
| A. Names and operators | Everything that follows adds syntax |
| B. Exceptions | Capture, functions and pipes need a way to report failure |
| C. Capture of external commands | First user of exceptions |
| D. Arrays and dictionaries | Needed for objects and variable arguments |
| E. Functions | Uses arrays for variable arguments |
| libflowterm contexts | Makes the terminal library reentrant. Needed before F and G |
| F. Pipes and redirection | Uses capture. Both are about connecting descriptors |
| G. Background and job control | A job is a whole expression, including pipes |
| H. Objects and JSON | Builtins return data instead of text |
| I. Globbing | Independent of the other topics |

## A. Names and Operators

### Variables Keep the `$`

The `$` makes sure that the names of variables, commands and functions can never be confused. Without it, the meaning of `x * 2` or `let y = x -1` would depend on whitespace, on the position in the line or on which variables exist.

There is also no Swift style call syntax. Its purpose was to have a place where a name means a variable. `foo --bar 1 $x` does the same and `(max $a $b) + 1` works inside of an expression.

### Rules

* **`&&` and `||` end a command.** The right side may be a command too: `if exists $a && exists $b {`. Both sides have to be a Bool. All other operators are still text in a command, so that `echo 1 + 2` works (a `*` is a pattern, see topic I). It has to be `(file size $f) + 1`.
* **`name(` is an error.** `echo(1)` used to run a command named `echo1`.
* **Scope prefixes:** only `global` and `script` are scopes. In `"$host:80"` the `:80` is text.

### Decided for Later Topics

* **Redirection (F):** a `>` or `<` that belongs to a command inside of a condition is an error, unless the command is in parentheses. So `if file size $f > 10 {` doesn't write to a file named `10`. The comparison is `if (file size $f) > 10 {`.
* **Objects (H):** `$f.txt` in a word or string is a field if `$f` is a dictionary. Otherwise it is still the value of `$f` followed by `.txt`.
* **Functions (E):** parameters are declared with a `$`: `fun foo(bar $bar: Int, $hicks: String)`. The name without the `$` is the option.
* `fun`, `return`, `try` and `catch` become keywords. A command with such a name needs backticks. They are still fine as arguments.
* Open: should the scope prefixes be removed? With them, a function deep down in a call tree can change a global variable, which may be surprising. On the other hand a script can use them to update the environment of the shell on purpose.
* **Pipes (F):** a pipe binds tighter than `&&` and `||`. `a | b && c` is `(a | b) && c`.

## B. Exceptions

### Rules

* A command that returns an exit status != 0 throws. So does every error in an expression.
* `try { } catch { }` is an expression. The catch block gets the variables `$command` (`null` if it wasn't a command), `$status` and `$message`. They may turn into an object later.
* `try { }` without a `catch` does not handle the exception. It goes up to the next `catch`.
* `try? <expression>` and `try? { }` ignore the exception. The result is `null`. The rest of the block is skipped.
* `try?` applies to everything that follows, e.g. to a whole pipeline. It can't be an operand: it has to be `1 + (try? foo)`.
* A script and every line at the prompt run in an implicit `try` whose `catch` prints the error.
* Ctrl-C can't be caught.
* `break` and `continue` work across a `try`.

### Implementation

* An exception is an error code that is returned up the call chain. The details are in `vm->exception`. `Interpreter_Try()` restores the op-stack; scopes and frames restore themselves.
* Commands don't print their errors. They call `Frame_SetError()` or `Frame_SetErrno()`. An external command prints its own message, so we only know its exit status. If no one catches the exception, a script only adds the short line `Error: line 3: copy failed.` and the prompt adds nothing. The full error is printed in both cases if the command wasn't found, has crashed or was terminated.
* An error that no one has caught is printed to stderr in one place: `Error: line 5: load: foo: No such file`. The prompt leaves out the line. The exit status of the script is the one of the failed command.

### Later

* **Backtrace:** shows the name of the script, the line numbers and the functions that the exception has passed through, plus the command that has caused it. A variable that is global to the shell but not an environment variable turns it on and off. Every level would add an entry to the exception on its way up. Do this after functions (E).
* A syntax error should show its line too.

## C. Capture

### Rules

* The syntax decides whether the output is captured: `let $x = cmd`, `$x = cmd`, `(cmd)` and `"\(cmd)"` capture, a command on a line of its own does not. In a block, only the last command is captured, and only if someone needs the value of the block.
* The output is always a string, even if it looks like a number. A single newline at the end is removed.
* The output is thrown away if the command fails.
* A builtin command that has a result (`pwd`, `exists`) returns it. Otherwise its output is the result, so `let $x = echo hello` works. It is `null` if there is no output.
* stdin and stderr stay on the terminal.
* A command that is an operand of `&&` or `||` or the condition of an `if` or `while` isn't captured, unless it is in parentheses. Its output could never be a Bool.

### Implementation

* `Interpreter_XXX(..., isCaptured)` passes the information down to `VM_Call()`.
* `excom` passes the write end of a pipe to the command as its stdout and reads until the end. Then it waits for the command.
* `VM_Call()` points `vm->out` to a memory stream while a builtin command runs. The VM keeps the stream for the next time if it is small.

## D. Arrays and Dictionaries

### Syntax

```
let $a = [1, "two", (pwd)]
let $d = {"name": "foo", "size": 5}
$a[0] = 5
for $f in $files { ... }
do { ... }
```

* The literals look like JSON. The value of an element may be any expression. Keys are in quotes or an expression. Line breaks are allowed everywhere inside of a literal and so is a comma at the end. Numbers like `1.5` are an error until there is a floating-point type.
* **`{` starts a block** where a keyword expects one: the body of a loop, of `if`, `else`, `try`, `catch` and `do`, and later of a function. It starts a dictionary everywhere else. There are no free-standing blocks. `do { }` is a block that is an expression. `try? { }` is always a block. A dictionary needs parentheses there.
* In the header of `if`, `while` and `for`, `{` ends a command and starts the block. Everywhere else `foo {"a": 1}` passes a dictionary. Use parentheses in a header: `if (foo {"a": 1}) == "x" {`.
* A command argument that starts with `[` is an array. `file[1].txt` and "[1]" are text.
* `[` directly behind a variable, a closing parenthesis or a literal is an index: `echo $a[0]`. It is text inside of a string. Use `"\($a[0])"` there.
* Unquoted text in a literal is an error, like in JSON. A command needs parentheses: `[(pwd), "bar"]`.
* `null` is the only word for "no value". The former `nil` is gone.

### Semantics

* Arrays and dictionaries are values. `$b = $a` makes a copy, which only costs something once one of them is changed (reference counting and copy-on-write). There can't be cycles, so no garbage collector is needed.
* An index that is out of range is an error. A key that doesn't exist returns `null`.
* A dictionary keeps the order of its keys. A key is always a string. The last value wins if a literal contains a key more than once.
* Assigning to a key that doesn't exist adds it. This only works for the last key: `$d["x"]["y"] = 1` is an error if there is no `x`.
* `==` and `!=` compare the contents. The order of the keys doesn't matter. `+` joins two arrays.
* The text of an array or dictionary is JSON.
* The variable of a `for` loop is immutable and new in every iteration. The loop works on the array as it was at the beginning.
* An array may have up to 16 levels because the code that releases, compares and prints it is recursive.

### Arguments

* A builtin command receives the value as it is. A command that takes a list of strings (e.g. `delete`) replaces an array with its elements.
* An external command receives every element of an array as an argument of its own, and a dictionary as a single argument with its JSON text. An array inside of an array is JSON text too. `json $a` returns the JSON text of a whole array.

### Steps

1. Arrays, `for`, `do`, `null`, and the commands `count` and `json`.
2. Dictionaries.

### Later

* Open: how to remove a key from a dictionary and an element from an array, and how to tell a missing key from one whose value is `null`.
* Loops over dictionaries: `for $key, $value in $dict { }`, `for $key in keys $dict { }` and `for $value in values $dict { }` with the builtins `keys` and `values`. Not `$dict.keys`, because this would collide with the access to a field.
* **Splatting:** arrays and dictionaries behave differently as arguments of an external command. A cleaner model might be to always pass both as a single argument and to have an operator that expands an array, e.g. `*$array`. Decide this after all other goals are done and there is some experience with the current rules.

## E. Functions

```
fun resize(to $size: Int, verbose $isVerbose: Bool, $files: String...) { ... }

resize --to 5 --verbose a.txt b.txt
```

### Declaration and Call

* A function is called like a command. The argument parser handles the arguments, including `--help`.
* A name in front of the `$` makes the parameter an option: `to $size` is `--to`. A name with a single character is a short option (`-n`). Names may contain dashes. All other parameters are positional.
* **Every parameter needs a type:** `Int`, `Bool`, `String`, `Array` or `Dictionary`. The rules for the conversion of words are the same as for builtin commands. An option of type Bool is a switch, which is false by default.
* A parameter with a default value (`$n: Int = 10`) is optional. All other ones are required. The value is an expression that is evaluated when the function is called. It may use the parameters in front of it. A required positional parameter can not follow an optional one.
* `$files: String...` takes the remaining arguments and has to be the last parameter. The variable is an array. An argument that is an array is replaced with its elements, except if the type is `Array`. Like with builtin commands, options have to come before the first remaining argument.
* Parameters are immutable. A function may have up to 16.
* Functions can only be declared at the top level of a script or the prompt. So there are no closures. A script declares all of its functions before it starts. The order doesn't matter.
* The prompt replaces an existing function. Declaring a function twice in a script is an error and so is the name of a builtin command. A function hides an external command, which is still reachable with backticks.

### Result and Errors

* The body works like any other block: its result is the value of the last expression and only the output of this expression is captured. `return <expression>` leaves the function early.
* `throw "message"` raises an exception. `$command` is the name of the function or `null` outside of a function. `$status` is 1.
* `break` and `continue` don't leave a function.

### Variables

* A function has its own scope. It sees its own variables, those of the script and the global ones, but not those of its caller. The caller doesn't see those of the function.
* It may read all variables that it sees. It has to name the scope to change a variable outside of the function: `$script:x = 1` or `$global:x = 1`. A plain `$x = 1` is an error.
* `script` is the top level of a script. Its variables go away when the script is done. There is no script scope at the prompt. `global` is the scope of the shell with the environment variables. The scope `local` is gone.

### Implementation

* The parser turns the parameters into a table for the argument parser, once per declaration.
* The name table holds a reference to the script of a function, because the AST and the constants belong to the script. The prompt creates a new script object after a line that has declared a function.
* `VM_Call()` creates the frame and calls the interpreter for the body. The interpreter registers itself with the VM.
* The size of the stack limits recursion. Too many levels are an error. The stack can become bigger once there is virtual memory.

### Steps

1. Declarations, calls, `return` and the rules for variables.
2. Default values, remaining arguments and `throw`.

### Later

* **Parameters without a type.** The language needs a way to find out the type of a value first, so that a function can work with it safely.
* **`import`:** makes the functions of a script available in another script or at the prompt.

## libflowterm Contexts

Everything that libflowterm knows about the terminal is in global variables: the streams, the type and capabilities of the terminal, the event queue, the state of the input parser, the buffer for escape sequences and the current input and mouse modes. All of this moves into a context:

```c
typedef struct ft_ctx* ft_ctx_t;

extern ft_ctx_t _Nullable ft_ctx_create(FILE* _Nullable infile, FILE* _Nonnull outfile);
extern void ft_ctx_destroy(ft_ctx_t _Nullable ctx);
extern void ft_ctx_reset(ft_ctx_t _Nonnull ctx);
...
```

* Every `ft_xxx()` function gets an `ft_ctx_xxx()` version that does the work. The default context is a static variable, so that `ft_init()` can not run out of memory. The existing functions become macros that pass the default context, so that they cost no additional call. Existing programs don't change.
* `termin` and `termout` stay global variables. They are the streams of the default context. A context keeps the streams it was created with. `ft_settermin()` and `ft_settermout()` only exist for the default context.
* `ft_ctx_out()` returns the output stream. Text is written with the stdio functions, there is no `ft_ctx_puts()` or `ft_ctx_printf()`.
* Creating and destroying a context sends nothing to the terminal. A background command that finishes must not reset the colors and the cursor of the program in the foreground.
* Reports, mouse events and keypad mode are only available if the input is a terminal. Otherwise the reply of the terminal would show up as typed text in another program. This also applies to the default context.
* `infile` may be NULL for a context that is only used for output. It doesn't need an event queue, which is the biggest part of a context (about 1.5KB).
* **A context makes the library reentrant. It does not make a terminal shareable:** a context may only be used by one vcpu at a time, two contexts on the same terminal still mix up their escape sequences and colors, and only one context should read from a terminal. `O_NONBLOCK` belongs to the descriptor and not to the context.
* libreadline gets an optional context in `rl_create_info_t`.
* The VM gets the context `vm->term` for `vm->out`. Capturing output switches both. `list` then no longer has to compare `vm->out` with `termout`: a context whose output isn't a terminal ignores colors on its own. `cls` does nothing if its output is captured.
* The prompt, `input` and `shutdown` stay on the default context, because they always talk to the terminal.

Steps:

1. libflowterm: contexts and a test that uses a number of them at the same time (`flowterm_test contexts`).
2. libreadline and the shell.

## F. Pipes and Redirection

* A pipe is executed as a whole and not command by command. Neighboring external commands are connected directly, so that the data does not go through the shell and `ext | ext` works with endless output.
* An external command between two builtins needs to be fed and drained at the same time. Otherwise both sides block once 1KB is buffered. The event monitor handles this in a single vcpu.
* A pipe binds tighter than `&&` and `||`.

### Redirection

| Syntax | Meaning |
|--------|---------|
| `cmd > file` | Output replaces the file |
| `cmd >> file` | Output is added to the end of the file |
| `cmd err> file`, `cmd err>> file` | Error output |
| `cmd all> file`, `cmd all>> file` | Output and error output |
| `cmd < file` | Input |

* Redirections follow the last argument of a command or function call. A `do` block can be redirected too: `do { list; id } > file`. A `>` behind a `do` block is always a redirection. It has to be `(do { ... }) > 3` for a comparison.
* `err>` and `all>` have to be words of their own without a space in front of the `>`. There are no descriptor numbers and nothing like `2>&1`, where the order matters.
* `>` and `<` stay comparisons in expressions. They need quotes if they are supposed to be text. `>=` and `<=` are still text in a command.
* A `<`, `>`, `<=` or `>=` behind a command in a condition is an error. The command needs parentheses there (see topic A).
* Every stream can be redirected once per command.
* The path is a single word, like an argument. It is an error if it is `null`, an array or a dictionary.
* The value of a command is `null` if its output is redirected. If the command, function or block has a value then the value is written to the file, followed by a newline, unless it is text that ends with one. So `load a > b` works. `err>` and `<` have no influence on the value.
* Errors of builtin commands are exceptions. `err>` doesn't catch them. `<` and `err>` only apply to external commands. `input` always reads from the terminal.
* A `Redirector` opens the files and changes `vm->out`, `vm->term` and the descriptors that `excom` passes to external commands. Everything that runs until it is done uses these. It restores the previous state even if there is an exception.
* In a pipe, only the last command may redirect its output and only the first one its input.

### Pipes and Streams

* A command does not need its whole input to start working. Something like `load huge.csv | lines | first 5` must not read the whole file. So the parts of a pipe are connected by **streams**.
* **Pull instead of push.** A stream has a function `next()` that returns the next piece and a function `close()`. The right side of a pipe asks its input for more data when it needs it. This needs no threads and no second VM. A lazy builtin returns a stream that reads from its input stream.
* A function or builtin gets its input from `$input`. It is `null` outside of a pipe and every function has its own. `$input` at the start of a pipe passes the stream on. This works once. Everything else reads all of it and turns it into a normal value.
* A stream produces the output of a command (one newline at the end is removed when it turns into a value), exact text (`load`) or the elements of an array (`lines`, `first`).
* A builtin command that reads input is marked in the name table: `count`, `first`, `lines` and `save`. It is an error to give it both an argument with the data and the input of a pipe.
* `for` asks for a stream too and reads one element per iteration. Text is an error: use `lines`.
* It is an error to open a file for writing while `load` is still reading it. `load a | save to a` would destroy the file.
* The commands of a pipe are only in the foreground while the shell waits for them. In between, the shell is in the foreground and sees a Ctrl-C itself.
* A stream never ends up in a variable. The interpreter asks for one with `kCapture_Stream`, which is only used for the left side of a pipe. The value of a loop and of a `try` is never a stream: the exception of a stream would show up outside of the `try`.
* It is an error if a function in a pipe doesn't use `$input` or if a builtin doesn't read its input.
* An external command is a `CommandStream`:
  * `ext | ext`: the second command gets the read end of the pipe. The shell keeps a reference to it until the second command is done.
  * `value | ext`: the shell writes the value to a pipe.
  * `value | ext | value`: the shell writes and reads at the same time, with an event monitor.
* All external commands of a pipe are in the same process group. The shell waits for all of them.
* **Errors:** the leftmost failure wins. A command that is still writing when its reader is done has not failed, no matter what its exit status is. The shell recognizes this by looking at the pipe: the command has closed it if it was done by itself.
* Text for an external command: strings as they are with a newline at the end, one line per element of an array, JSON for a dictionary and nothing for `null`.
* Open: a command that ignores write errors keeps running after its reader is gone, and the shell waits for it. See "Later".

### Steps

1. Redirection.
2. Streams, `$input` and pipes with external commands and functions.
3. Lazy builtins: `load`, `count`, `save`, `lines` and `first`. `for` reads from a stream.

### Later

* **Commands that do not read their input:** we do not want a copy of the Unix `SIGPIPE`. In `foo | bar`, where `bar` never reads from stdin, the data gets lost and `foo` gets the blame because it receives the `SIGPIPE`. The shell creates the pipes and connects the commands. So it should find out whether `bar` has ever read from its pipe and report an error for `bar` if it has not. This matches the rule for functions and builtins. Probably needs help from the kernel: something like an attribute of the pipe that says how many bytes were read. Also needs an answer for a command that keeps writing without a reader.
* **Shell library:** builtins that are written in the shell language and live in a script that the shell loads at startup. The shell then only needs a small number of low-level commands in C that make this possible. The user doesn't see a difference between the two kinds. Needs lazy functions (something like `yield`), and a fast way to load the library.

## G. Background and Job Control

### Scoped Concurrency

The model is similar to Kotlin's coroutines and not to the one of Unix shells: a concurrent command never outlives the scope that started it.

* `cmd&` starts `cmd` and moves on to the next expression right away. It is shorthand for a theoretical builtin `launch cmd`.
* The enclosing scope waits at its end until everything that was started in it is done, and picks up the results. `do { a&; b& }` runs both commands at the same time and is done when both are done.
* A script and an interactive shell work exactly the same way. Both are a scope. The scope of an interactive shell closes when the shell exits. It then takes care of the commands that are still running.
* There are no orphaned processes. A process that should live longer will be spawned as a daemon in the future and then becomes a child of the `systemd` that manages the session.

`&` only promises that a command runs concurrently *somehow*. Whether this is a process, a vcpu or neither is up to the shell. No part of the language may depend on it, and the documentation must not promise a sub-shell.

### Blocks

In `do { a; b }&` the `&` applies to the block as a whole. The block is one unit that runs in the background. Inside of it, everything works like in any other block:

* The expressions run one after the other. `;` is just a separator, like in Kotlin or Swift. It says nothing about errors, unlike in bash.
* If `a` throws then `b` doesn't run. The background processing of the block ends when the exception leaves the block.
* `try? a` drops the error of `a` and moves on to the next expression.
* The result of the block is available once the whole block is done, and not earlier.

### Design (agreed 2026-12-29)

#### Rules of the Language

* **Scopes** are: a `do` block, the body of a function, a background expression, a script and the prompt. The scope of the prompt ends when the shell exits. The blocks of `if`, `while`, `for` and `try` are not scopes: a command that is started there belongs to the scope around them. So `for $f in $files { convert $f& }` runs the commands at the same time. `launch` in Kotlin works the same way: it belongs to the `coroutineScope` and not to the loop.
* A `try` doesn't catch the failure of a command that was started with `&` inside of it, because the scope finds out about it later. Use `try { do { a&; b& } } catch { ... }`.
* `&` applies to the whole expression in front of it: `try? a&` is `(try? a)&` and `a && b&` is `(a && b)&`. `&` separates expressions like `;`, so `a& b` is valid. It isn't valid inside of parentheses.
* **Variables:** a background expression sees the variables as they were when it was started. It may declare its own variables. Changing an outer variable is an error. The change would silently get lost otherwise.
* **Failures:** if a background expression throws, its scope stops the other commands that were started in it and throws the exception itself. The scope looks for a failure between two expressions and at its end. It doesn't interrupt the expression that is currently running. `try? a&` is the way to ignore a failure. The prompt only prints the error.
* **Leaving a scope early** (exception, `break`, `continue`, `return`, `exit`, Ctrl-C) stops the commands that are still running in it. Only a scope that reaches its end waits.
* **Stopping** a command: external commands receive `PROC_EVT_QUIT` and are terminated by force if they are still there after 2 seconds. A builtin or a block stops at the next point at which it looks for an interrupt.
* **Results:** the value of `a&` is Void. The value of the expression itself is dropped, with the same warning as for other ignored results. Handles (`async`/`await`) come later.
* **Input:** a background command reads from `/dev/null`. It would steal the key presses of the prompt otherwise. `input` is an error. A command with `<` or in a pipe is not affected.
* **Output** goes to the terminal right away, even while the user is typing. Use a redirection if this is a problem.
* **Directory:** a background expression keeps the directory in which it was started. `cd`, `pushcd` and `popcd` are errors in the background.

Details that were decided during the implementation:

* An expression with a redirection is a scope too: `for $f in $files { convert $f& } > log.txt`. The file has to stay open until the commands are done.
* The scope doesn't look for failures while it executes a `try`. The `try` would sometimes catch the exception and sometimes not, depending on the timing.
* `exit`, `logout` and `shutdown` are errors in the background.
* `$input` is an error in the background if the function that has started the command is part of a pipe. The input is a stream that belongs to the VM of the function.
* A background command reads from `/dev/null` even if it is started inside of a block with a `<`. Several commands would steal the input from each other otherwise.
* Only a command, a pipe, a block or another expression with a value can be followed by `&`. Declarations, assignments, `break`, `continue`, `return` and `throw` can't.

Open: if there isn't enough memory for one more vcpu then a job may have to wait in the dispatch queue after all.

#### Jobs at the Prompt

* A job is one background expression that was started at the prompt. The shell prints its number when it starts and a line when it is done or has failed. The second line appears before the next prompt.
* One new command with subcommands, like `file` and `proc`:
  * `job list`: number, state and text of all jobs
  * `job wait [number]`: waits for one job or for all of them. Ctrl-C stops the waiting and not the jobs
  * `job stop <number>`
  * `job foreground <number>`: external commands only. The vcpu of the job keeps waiting for the commands. It tells the foreground VM if they are suspended. The foreground VM owns the terminal and only switches the foreground group and the hot keys. The end of the job counts as the end of a normal foreground command: there's no `done` line and a failure is an exception. Full screen programs like `snake` and `status` redraw the screen when they receive `PROC_EVT_RESUME`
  * `job suspend <number>`, `job resume <number>`: external commands only
* `job` only works at the prompt. It is an error in a script and in the background: `job wait` would return right away there, since the background commands belong to other scopes.
* The number of a new job is the highest number that is in use plus 1.
* A loop at the prompt may start more than 16 jobs. The line for a job that has ended is printed when the loop starts the next one. The shell would have to keep the ended jobs in memory otherwise.
* `exit` stops all jobs.
* Ctrl-Z comes last. It turns a foreground command into a suspended job. This only works if the whole line is an external command or a pipe of external commands: the shell can't leave the middle of a block or a script. Ctrl-Z does nothing in all other cases.
  * The command keeps its processes and streams. They move to the VM of a new job, which only waits for them. The shell doesn't need a VM and a vcpu for every foreground command this way.
  * The hot key is only turned on while the shell waits for such a command. The interactive shell itself ignores `PROC_EVT_SUSPEND`.
  * `job suspend`, `job resume` and Ctrl-Z apply to the whole process group. So they reach the commands that a script has started.
  * `job wait` ignores suspended jobs. `job wait <number>` is an error if the job is suspended.
  * A command that reads from the terminal after `job resume` is suspended by the terminal (`PROC_EVT_BKG_READ`). The shell notices this and shows the job as suspended. The shell stays the foreground group while the user enters a line and only turns the hot keys off. The terminal wouldn't know otherwise that a command is in the background.

#### Limits of Builtins in the Background

Builtins and blocks can run in the background. They run on a vcpu inside of the shell process. There are two restrictions.

Some builtins are errors in the background:

* `input` would compete with the prompt for the key presses.
* `cd`, `pushcd` and `popcd`: a job keeps the directory in which it was started. The change would be lost when the job ends.
* `exit`, `logout` and `shutdown` end the shell or the session. This is not up to a background command.
* `job`: see above.

Builtins and blocks can't be suspended, resumed or moved to the foreground (Ctrl-Z, `job suspend`, `job resume`, `job foreground`):

* The shell can't leave the middle of a block or a script when the user presses Ctrl-Z.
* `PROC_EVT_SUSPEND` and the background check of the terminal suspend a whole process. The prompt would be suspended together with the builtin.
* The terminal looks at the process group to find out who is in the background. A builtin has the same group as the prompt, so it never triggers `PROC_EVT_BKG_READ`. This is why the shell itself has to reject `input`.
* Suspending just the vcpu of the builtin isn't safe. It may hold a lock at that moment, e.g. the one of `malloc()` or of a stdio stream. The prompt would hang as soon as it needs the same lock.

Possible later: cooperative suspension. The interpreter would look for a suspend request at the points where it already looks for an interrupt. This would cover blocks and functions too, but a builtin would only be suspended at its next check. Those points must not hold any locks. Ctrl-Z for a builtin in the foreground is harder, because it runs on the VM of the prompt: the shell would have to turn the running VM into a job and continue the prompt with a new one.

#### Why a Vcpu and Not a Sub-Shell

A big reason why background builtins run on a vcpu of the shell process and not in a sub-shell is memory:

* The shell executable is big (about 144KB at the end of 2026) because it is statically linked. It pulls in good chunks of libc, libdispatch and libflowterm.
* It is statically linked because there are no shared libraries yet.
* There is no virtual memory yet either. So the kernel can't share the text segment between several instances of the shell. Every instance has its own copy in RAM, and every copy is relocated independently.

Revisit this once virtual memory and shared libraries are in place, and consider running background builtins in sub-shell processes. It would then no longer matter whether the user puts builtins, external commands or a mix of them in the background: suspend, resume, `job foreground` and the background check of the terminal work on processes and would apply to all of them. This would replace the cooperative suspension from above.

To be solved then: there is no `fork()`, so a sub-shell doesn't inherit the state of the shell. The shell would have to hand over the expression and the variables, functions and directory that it needs. Ctrl-Z for a builtin that already runs in the foreground remains a separate problem, since it runs inside of the shell process.

#### Implementation

* **Everything is a work item first.** Every background expression gets its own VM and interpreter and runs on a vcpu of a concurrent dispatch queue, even a single external command. This is one code path instead of two. Spawning a single external command without a vcpu saves memory and is an optimization that may follow later.
* **Job:** retain count, state, reference to the script (keeps the AST alive), the expression, the VM, the exception and an interrupt object. A scope has a list of its jobs. The creator hands everything over before the job is submitted and reads the result after it is done.
* **Limit of 16 jobs per shell.** `&` waits until one of the jobs of its own scope is done if the limit is reached. This is what a loop over 100 files needs. It is an error if the scope has no job to wait for. A job never waits in the dispatch queue: a block that waits for its own background commands occupies a worker, so nested blocks would deadlock if there were no free worker.
* **Shared values instead of copies.** This changes the rule in "Reentrancy". The literals in the AST are reference counted values, so two vcpus that run the same script share them in any case. The retain counts of strings, arrays, dictionaries and scripts become atomic. Copying the variables then only means retaining them, and copy-on-write takes care of the rest. Streams always belong to a single VM.
* **Function table:** the new VM gets its own table with the functions that exist at that point.
* **Interrupts** move from global variables to an object per VM: a flag and an event monitor that wakes up `wait`. See `Interrupt.h`. The object of the foreground VM receives Ctrl-C, the one of a job is triggered by `job stop` or by the scope. Only the foreground VM may touch the foreground group of the terminal.
* **Directory:** the VM of a job has an open directory and its path. File functions take the directory as their `wd` argument and `proc_spawn()` gets a `setcwd` action. `fopen()` has no such argument, so `save` and redirections have to open the file with `fs_open()`/`fs_create_file()` and `fdopen()`. The foreground VM keeps using the directory of the process.
* **Process groups:** the external commands of a job never are in the group of the shell if the shell is interactive. In a script they stay in the group of the script, so that Ctrl-C reaches all of them. The shell then has to stop them one by one and not by group.
* **libdispatch:** `dispatch_attr_t` needs a stack size. The default of the kernel is too small for the interpreter.

#### Steps

1. **Preparation**, no visible change: atomic retain counts, interrupt object per VM, directory per VM, stack size in libdispatch.
2. **`&` and scopes:** jobs, waiting, failures, stopping. Works in scripts and at the prompt.
3. **`job`** and the messages at the prompt.
4. **Suspend, resume and Ctrl-Z.**
5. **`job foreground`**

### Decisions

* The scopes are the ones listed above. The older proposal was that every block is a scope, but `for ... { a& }` would then run one command after the other.
* `&` does not return a handle for now.
* There is a single command `job` with subcommands instead of `fg`, `bg` and `kill`.

## H. Objects and JSON

**Status:** design agreed 2026-12-29. The implementation is deferred to a later date.

An object is a dictionary. There is no new kind of value for it.

```
list
list | sort by modified
list | where { $it.size < 10KB }
list | where { $it.type == "file" } | map { $it.name } | save to names.txt
list | to json | save to files.json
let $cfg = (load cfg.json | from json)
```

The first three lines all print a directory listing that looks like the one of `list` today.

### Builtins Return Values, the Printer Prints Them

* A builtin that produces data (`list`, `history`, `vars`, `job list`) returns a value or a stream. It never prints. It has no second code path for the screen.
* **The printer** is the only place that turns a value into something for the user. It pulls from the stream if the value is one.
* `echo` and external commands write text while they run. This does not change.

| Written as | What happens |
|---|---|
| `list` | `list` → printer → screen. At the prompt and in a script |
| `file size foo` in a script | The printer drops the value and the script warns. The prompt prints it |
| `list > file` | `list` → printer → file. Same text as on the screen, but without colors |
| `list \| <builtin or function>` | Values travel as they are. The printer is at the end of the pipe |
| `let $x = list`, `(list)` | The value. The printer isn't involved |
| `list \| <external command>` | An error that suggests `to json`. Later maybe an implicit `to <format>` with a global setting for the format |

* The last rule applies to dictionaries and to arrays or streams that contain one. Text, numbers and arrays of these go to an external command as before: `list | map { $it.name } | ext` works.

### Abandoned Values

A value that nobody uses may have been meant to be seen or not. The command that creates it knows:

* `list` wants its result to be printed, unless somebody else picks it up. It says so with a flag in the value: `kValueFlag_Print`.
* `exists`, `count` or a function that returns a number don't care what happens with their result. They don't set the flag.

The printer gets every abandoned value:

| | With the flag | Without the flag |
|---|---|---|
| Script, function body, `shell -c` | Printed | Dropped, with a warning if it isn't `null` |
| Line at the prompt, including its blocks | Printed | Printed, so that `1 + 2` does what everybody expects |

* So `list` in a script and `shell -c "list"` print the listing, and `shell -c` needs no special rule.
* **The flag travels with the data.** A command that passes the data of its input on in some form also passes the flag on: `where`, `sort`, `first`, `select`, `map` and `to`. So `list | sort by size` and `list | to json` print in a script. `count` creates something new and doesn't.
* A function passes the flag on with its result: `fun ll() { list --all }` behaves like `list`. This way a builtin can be replaced with a function of the shell library.
* **The flag is gone once the value is stored or used:** in a variable, as an element, as an argument or as an operand. This is the same as with `kValueFlag_Word`. So `$x` on a line of its own in a script doesn't print, even if the value came from `list`. It has to be `print $x`. The hint is not affected by this.
* `print` returns its value with the flag set. It does nothing else.
* These commands set the flag: `list`, `history`, `vars`, `job list`, `uptime`, `id` and `pwd`.
* The printer writes to the output of the VM. So `do { list a; list b } > file` writes both listings.
* The printer also pulls on a stream that it drops. A pipe has to run to its end because its parts may have side effects: `list | map { delete $it.path }`. It is also the only way to find out that the stream has failed. A stream or array that only contains `null` counts as `null`: nothing is printed and there is no warning.
* A background command follows the same rules as one without the `&`.
* Implementation: a command that is evaluated with `kCapture_None` hands its value to the printer, inside of the `try` it belongs to. The conditions of `if`, `while`, `&&` and `||` use the same mode today and need one of their own, because `if exists $f` must not print anything at the prompt.

### Hints

* A `Value` gets a **hint** that says what the value means. The type stays what it is. There is room for it in `Value.reserved`, so a value doesn't grow.

| Hint | Type | Text |
|---|---|---|
| Date | Integer: seconds since 1970, UTC | `2026-12-29 14:03:05` in local time |
| Duration | Integer: seconds | `3d 4h 10s` |
| Size | Integer: bytes | `12345` |
| Permissions | Integer | `rw-r--r--` |
| Directory entry, job, ... | Dictionary | JSON |
| Directory content, jobs, ... | Array or stream | JSON |

* **A hint is no type.** It never causes an error and comparisons ignore it. Commands compare, sort and calculate with integers and never have to parse a date. A time zone only matters when a date turns into text.
* A hint survives being assigned, passed to a command, stored in an array and passed through a pipe.
* Arithmetic keeps the hint if the result still has the same meaning:
  * date - date = duration; date ± duration or plain integer = date
  * size ± size or plain integer = size; the same for durations
  * size or duration `*` or `/` plain integer keeps the hint
  * everything else is a plain integer
* The column "Text" is what `echo`, strings, arguments of external commands and `to json` use. It never loses information, except that a date loses its time zone. `to json` writes dates in UTC for this reason: `2026-12-29T14:03:05Z`. The printer may use a shorter form, like `Dec 29 14:03` or later `12KB`.
* `from json` doesn't restore hints. A date is a string afterwards. A way to turn it back into a date is needed later.
* Integers get 64 bits. 32 bits are too small for sizes and for dates after 2038. `file size` already returns a wrong number for a file of 2GB or more. A `Value` has 8 bytes of data anyway because of `NoCopyString`.

### Literals

* `10KB`, `5MB`, `1GB` are integers with the hint Size. 1KB is 1024 bytes.
* `10s`, `5m`, `2h`, `7d` are integers with the hint Duration. These are the units of `wait`, plus days: `list | where { $it.modified > (now) - 7d }` with a new builtin `now`. `ms` stays a unit of `wait` only.
* Only in expressions. `10KB` is still text as an argument.

### How the Printer Knows the Layout

* The hint of a value inside of a row says how to print this value. It can't say which fields to print, in which order and in which color.
* **So the stream or array itself has a hint:** `list` marks its stream as "directory content" and every dictionary in it as "directory entry". The hint of the stream is known before the first element arrives.
* **The printer is a set of functions, one per hint of a stream.** The function for a directory content knows all fields and the whole layout. A builtin only creates and marks its dictionaries and doesn't care about the rest.
* A command that passes elements on also passes the hint of its input on: `where`, `sort` and `first`. So the listing always looks the same. `map`, `select` and `lines` produce something else and don't. `$a + $b` keeps the hint if both arrays have the same one.
* An array without a hint, like `[$a, $b]`, is treated as a directory content if all of its elements are directory entries. A single directory entry is printed as a listing with one line.
* A hint is no guarantee. The function leaves a column empty if a field is missing or has the wrong type.
* Everything without a known hint goes to the default function:
  * dictionaries that all have the same fields: a column for every field and a line with the names of the fields. The values still have their hints, so that dates look like dates
  * dictionaries that don't have the same fields or that contain an array or dictionary: JSON, one element per line. The same goes for a single dictionary
  * anything else: one element per line, right away
* Dictionaries have to be collected first because the width of the columns depends on all rows. `list` does two passes today for the same reason. Nothing is collected if the value is dropped.
* Later: the user can configure which columns a directory listing has and in which order. This only affects the printer because the dictionaries always contain all fields.
* Later: the user can replace the function for a hint with a function that is written in the shell language. It gets the stream as its `$input`.

### `list`

* Fields: `name`, `type`, `size`, `modified`, `permissions`, `owner`, `group`, `links`, `path`. `type` is one of `file`, `directory`, `device`, `link` and `pipe`.
* The layout combines `type` and `permissions` into `drwxr-xr-x` and picks the color of the name based on them. `path` isn't shown. It is there for other commands and works no matter which directory was listed.
* `list a b` prints a headline per directory today. This makes no sense after a `sort`. Instead the listing shows the path in place of the name if the entries come from different directories.
* The directory is read as a whole before the first entry is passed on. So `list | map { delete $it.path }` is safe. The entries share the strings of their keys.

### Fields

* `$f.size` is the same as `$f["size"]`, with one difference: it is an error if there is no such field, while `$f["size"]` is `null`. So a typo doesn't go unnoticed. This also answers how to tell a missing key from one whose value is `null`.
* It works behind everything that may be followed by an index: `(list)[0].name`. `$f.size = 5` changes an existing field. `$f["size"] = 5` is needed to add a new one.
* **Short form in words and strings:** `echo $f.size` and `echo $a[0]` work without parentheses. This is meant for a quick look at a value, e.g. to debug a script. It is a variable followed by a single field or a single index and nothing else. Everything beyond that needs a real expression: `echo ($f.size + 1)`, `echo ($a[0].name)`.
  * The value decides, since `$file.txt` has to stay possible: if the variable is a dictionary then `.size` is a field, otherwise it is text. This is safe because a dictionary followed by text is never useful. Nothing changes for existing scripts.
  * If the result is an array or a dictionary and is followed by another `.name` or `[`, then this is an error that suggests parentheses. So `echo $a[0].name` doesn't print something strange. `$f.name.bak` is fine: it is the name followed by `.bak`.
  * The same works in a string: `"Size: $f.size"` and `"First: $a[0]"`. `[` is text there today. It becomes an index if the variable is an array. Only a number or a variable is possible as an index in a string.
  * `$f.size` as a whole argument passes the value with its type and hint, like `$x` does.

### New Commands

| Command | Meaning |
|---------|---------|
| `where { }` | Keeps the elements for which the block is `true`. The value has to be a Bool |
| `map { }` | Replaces every element with the value of the block |
| `sort [--reverse] [by <field ...>]` | The name is not final (`sort` or `sorted`). Sorts elements, or dictionaries by one or more fields. Elements that are equal keep their order. Values of different types are an error |
| `select <field ...>` | Keeps only these fields |
| `to <format> [value]` | Value to text. The only format is `json` for now. Replaces the command `json` |
| `from <format> [text]` | Text to value. The only format is `json` for now |
| `now` | The current date |
| `print [value]` | Marks a value as meant to be printed: `print $x`, `$x \| print` |
| `ignore` | Drops its input without a warning: `foo \| ignore` |

* `to` and `from` have a table of formats, so that `csv`, `yaml`, etc. can be added later.
* `where` and `map` are part of the syntax because of the block. They are only special directly behind a `|`, so that they don't become keywords. The current element is `$it`. The inner one wins if they are nested.
* `where`, `map` and `select` are lazy: `lines | where { } | first 5` stops early. `sort`, `to json` and `from json` need the whole input.
* The block runs when somebody asks for the next element. This may be in the middle of a function on the right side of the pipe. It has to see the variables of the place where it was written and not the ones of this function. `return`, `break` and `continue` can't leave the block.

### JSON

* The output of an external command is always a string. Only `from json` turns it into a value. We never guess the type. The type of a value would depend on what is in a file otherwise.
* One value per line: `ext | lines | map { from json $it }`.
* `from json` fails with the line of the error. A number with a fraction or an exponent is an error until there is a floating-point type. The limit of 16 levels applies.

### Decisions

* There is no `table` command. JSON is the format for other programs and the printer is for people.
* Builtins don't format data for the screen.

### Open

* How to pass a listing to an external command as formatted text. Converting it with `to` would need a text format, e.g. `list | to text | ext`.
* How to test a single permission, e.g. "is executable". Comparing with `0o644` works, but there are no bit operators.
* A function can't set a hint yet. The shell library needs this.

### Steps

1. Integers with 64 bits, hints, literals and `now`.
2. Fields.
3. The printer. The flag for abandoned values. `list` returns data. `print` and `ignore`.
4. `sort`, `select`, `to` and `from`.
5. `where` and `map`.
6. `job list`, `history` and `vars` return data too. New command `file info`.

## I. Globbing

Designed and agreed 2026-12-29. Independent of topic H.

### Patterns

| Pattern | Matches |
|---|---|
| `*` | any text within one name, including no text |
| `?` | one character. This is a whole UTF-8 character and not a byte |
| `[a-z_]` | one character of the set |
| `[!0-9]`, `[^0-9]` | one character that is not in the set |
| `[[:digit:]]` | one character of a named class. ASCII only |
| `**` | zero or more directories. Only as a whole path component: `src/**/*.c` |

* **Only unquoted text is a pattern.** `"my files"/*.txt` works. `"*"` and `\*` are plain text.
* **The content of a variable is never a pattern.** `$dir/*.txt` is safe even if there is a `*` in `$dir`. `glob $pattern` is the way to use a pattern from a variable.
* **Hidden files:** a name that starts with a `.` only matches if the component of the pattern starts with a `.` too. `.` and `..` never match. `**` skips hidden directories.
* `**` doesn't follow symbolic links. A `**` that isn't a whole component is the same as `*`.
* A `[` without a closing `]` is plain text.
* A `/` at the end of a pattern only matches directories.
* **A pattern can't start with a `[`** because this is an array literal. Use `./[ab]*`. A `[` directly behind a variable is still an index.
* Upper and lower case are different, like in the file system.

### Expansion

* A word with a pattern is replaced with one argument per match. The matches are sorted. This works the same way for builtins, functions and external commands. `cd Doc*` works if there is exactly one match.
* **It is an error if nothing matches.** The message suggests quotes. Passing the pattern on as text (bash) hides mistakes. Passing nothing is dangerous: `list *.txt` would list everything.
* **A file name is never an option.** A match that starts with a `-` is passed as `./-r`. The word flag would only protect builtins and not external commands. The matches don't have the word flag.
* The name of a command is never a pattern.
* The path of a redirection can't be a pattern. `> *.txt` is an error.
* A word can become about 1000 arguments. This is the size of the value stack. An array from `glob` has no such limit.
* A directory that we are not allowed to read is skipped. If there are no matches at all then this error is reported instead of "no match". Other errors end the search.
* Ctrl-C and `job stop` interrupt the search.

### The Builtin `glob`

`glob <pattern ...>` returns the matches as an array. The array is empty if nothing matches.

```
for $f in glob src/**/*.c { ... }
let $n = count (glob *.log)
glob $pattern
```

It receives its patterns unexpanded. A flag in the name table, similar to `readsInput`, tells the interpreter to do this. Quoted parts of a word are escaped with a `\`, so that `glob "a*b"*.txt` works like it does for other commands. A string that is not a word is a pattern as a whole: `glob "*.txt"`.

### Implementation

* **Lexer and parser:** `*`, `?` and `[` already arrive as unquoted text. The lexer drops the backslash of an escaped character today. So an escaped pattern character becomes an atom of its own that counts as quoted.
* **Interpreter:** builds the pattern from the atoms of a word. Text from quoted atoms, variables and expressions is escaped. Words without a pattern character take the same path as today. The expansion uses the directory of the VM, so it works in the background too.
* **`Glob.c`:** the matcher works on a single name and knows nothing about files. It can be reused if the language gets an operator to match strings. The walker handles one component after the other. A component without a pattern is appended to the path without reading the directory. Duplicates, which are possible with more than one `**`, are removed after sorting.
* **`rdir` isn't used for `**`.** The walker has to read directories for `*/*.c` anyway, so `**` is only one more case. Also, `rdir` has no `wd` parameter, stops at the first directory that it can't read and can't skip a subtree.
* Expected size: 350 to 400 lines, about 30 of them for `**`.

### Changes for Existing Scripts

* `echo 2 * 3` expands the `*`. It used to be text.
* `echo what?` and `echo file[1].txt` are errors if nothing matches. They need quotes.

### Steps

1. `Glob.c` and the builtin `glob` with quoted patterns.
2. Expansion of words, including the lexer change and `glob` with unquoted patterns.
3. `copy` and `rename` accept several sources if the last path is a directory. `copy *.txt backup` doesn't work without this. `rename` moves a single source into an existing directory too. Otherwise the result would depend on the number of matches. `list` prints a single listing without headers.

Known limit: `copy *.txt` with exactly two matches overwrites the second file with the first one. The command can't tell this from `copy a.txt b.txt`.

# Pipes

A pipe passes the output of a command to the next command:

```
list | type --hex
```

The first part of a pipe may be any expression. All other parts have to be external commands or [functions](Functions.md).

A pipe binds tighter than `&&` and `||`: `a | b && c` is the same as `(a | b) && c`.

## External Commands

All external commands in a pipe run at the same time. They read their input from stdin. A value is converted to text:

| Value | Input of the command |
|-------|----------------------|
| String, number, bool | The text, followed by a newline |
| Array | Every element on a line of its own |
| Dictionary | JSON text |
| `null` | Empty |

The output of a command is passed on without any changes.

## Functions

A function receives its input in the variable `$input`:

```
fun quote() {
    "<\($input)>"
}

echo hello | quote
```

The output of a command is a string. A single newline at the end is removed. Other values keep their type.

The shell doesn't wait for the end of the input before it runs the function. The input is only read when it is needed:

* `$input` at the start of a pipe passes the data on piece by piece. This is only possible once if the input is the output of a command.
* Everything else reads the whole input. The function may then use `$input` as often as it wants to.

```
fun hexdump() {
    $input | type --hex
}
```

`$input` is `null` if the function isn't used in a pipe. You can not declare a variable with this name. A function doesn't see the `$input` of the function that calls it.

It is an error if a function in a pipe doesn't use `$input`. The same is true for builtin commands, because none of them reads any input yet.

## Value

The value of a pipe is the value of its last command:

```
let $text = (type a.txt | quote)
```

## Errors

The pipe raises an exception if one of its commands fails. If more than one command fails then you get the exception of the leftmost one.

A command that is still writing when the next command is done is told that nobody reads its output anymore. It doesn't matter if it fails because of this.

## Redirection

Only the last command in a pipe may redirect its output and only the first one its input:

```
foo < in.txt | bar > out.txt
```

The error output isn't part of the pipe. Every command may redirect it with `err>`.

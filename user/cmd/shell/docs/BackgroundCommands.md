# Background Commands

Put a `&` behind a command to run it in the background. The shell doesn't wait for it and moves on to the next expression right away:

```
copy big.adf /backup&
list
```

`&` also separates expressions like `;` does. It applies to the whole expression in front of it. This may be a command, a [pipe](Pipes.md), a block or a series of commands that are linked with `&&` or `||`:

```
do {
    echo "Copying..."
    copy big.adf /backup
}&
```

You can not use `&` inside of parentheses or behind a declaration, an assignment, `break`, `continue`, `return` or `throw`.

## Scopes

A background command belongs to the scope that has started it. The scope waits at its end until all of its background commands are done. The following block runs both commands at the same time. `echo` is executed once both are done:

```
do {
    copy a.adf /backup&
    copy b.adf /backup&
}
echo "Done"
```

These are scopes:

* a `do` block
* the body of a [function](Functions.md)
* an expression with a [redirection](Redirection.md)
* a background command itself
* a script
* the prompt. This scope ends when you exit the shell

The blocks of `if`, `while`, `for` and `try` are not scopes. A command that is started there belongs to the scope around them. So this loop copies all files at the same time:

```
for $file in $files {
    copy $file /backup&
}
```

The shell runs up to 16 background commands at the same time. It waits until one of them is done before it starts another one. It is an error if all of them belong to other scopes.

## Errors

If a background command fails then the scope stops its other background commands and raises the exception itself. It looks for a failure after every expression and at its end. It does not interrupt the expression that it is currently executing.

A `try` around the background command doesn't catch the exception because the scope finds out about it later. Put a `do` inside of the `try`:

```
try {
    do {
        copy a.adf /backup&
        copy b.adf /backup&
    }
}
catch {
    echo "Failed: $message"
}
```

Use `try?` to ignore the failure of a background command: `try? delete a.tmp&`.

A command that you have started at the prompt doesn't affect the other ones if it fails. The shell prints the error before it shows the next prompt.

## Stopping

The background commands of a scope are stopped if the scope is left early. For example because of an exception, `break`, `return`, `exit` or because you have pressed Ctrl-C. An external command is asked to quit first. It is terminated if it is still running after 2 seconds.

## Variables

A background command sees the variables as they were when it was started. It can declare its own variables but it can not change the ones outside of it:

```
var $count = 1
do { echo $count }&     # prints 1
$count = 2
```

The value of a background command is dropped. The value of `command&` is `null`.

## Input, Output and Directory

A background command writes its output to the same place as the command that has started it. This may be the terminal while you are typing. Use a [redirection](Redirection.md) if you don't want this: `list > files.txt&`.

A background command can not read what you type. An external command finds its input empty, unless it is part of a pipe or you redirect its input with `<`. The command `input` is an error.

It keeps the current directory in which it was started. `cd`, `pushcd` and `popcd` are errors in the background. The same is true for `exit`, `logout` and `shutdown`.

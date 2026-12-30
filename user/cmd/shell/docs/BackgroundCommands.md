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

A command that you have started at the prompt doesn't affect the other ones if it fails. See the next section.

## Jobs

A background command that you have started at the prompt is a job. The shell prints the number of the job when it starts. It prints another line once the job has ended:

```
> copy big.adf /backup&
Job 1 started
> list
...
Job 1 done: copy big.adf /backup
>
```

The second line shows up before the next prompt. So you may have to press Return to see it. It is followed by the error if the job has failed.

Use the [job](Commands.md) command to manage the jobs:

* `job list` prints the number, the state and the text of all jobs
* `job wait 1` waits until job 1 has ended. `job wait` waits for all jobs. Press Ctrl-C to stop the waiting. This doesn't stop the jobs
* `job suspend 1` suspends job 1 and `job resume 1` lets it continue. This only works with an external command or a pipe of external commands
* `job foreground 1` brings job 1 to the foreground
* `job stop 1` stops job 1. This also works if the job is suspended

Press Ctrl-z to suspend the command for which the shell is currently waiting. It turns into a suspended job and you get the prompt back. Use `job resume` to let it continue in the background or `job foreground` to return to it:

```
> copy big.adf /backup
Job 1 suspended: copy big.adf /backup
> job resume 1
```

Ctrl-z only works if the whole line is an external command or a pipe of external commands. It has no effect on a builtin command, a block or a line with more than one expression.

A command in the background never receives what you type. It is suspended again if it tries to read from the terminal, and you are told about it before the next prompt. Use `job foreground` to return to such a command. Everything that a command prints in the background shows up right away.

`job foreground` gives the terminal to the job, lets it continue if it is suspended and waits for it. Everything works as if you had just started the command: Ctrl-c stops it and Ctrl-z suspends it again. The job has to be an external command or a pipe of external commands. A command that you have started with `&` still can not read what you type, since it reads its input from `/dev/null`.

The `job` command only works at the prompt. A script doesn't need it because every scope waits for its own background commands. All jobs are stopped when you exit the shell.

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

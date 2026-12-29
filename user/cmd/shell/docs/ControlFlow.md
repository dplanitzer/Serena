# Control Flow

The Serena shell supports a number of control flow constructs which you can use for example, to control how a shell script should react to user input.

Control flow in the Serena shell language are expressions just like everything else. Nevertheless a control flow construct may either be used expression-like or statement-like. The first form means that the result of the flow control construct is assigned to a variable while the second form means that the potential result of the flow control expression is ignored and not assigned to a variable.

## Conditionals

First, a conditional evaluates an expression and it then continues execution with the then or the else block depending on whether the conditional expression evaluated to true or false:

```
# This is a statement-like conditional
if $i < 10 {
    echo "Less than 10"
}
else {
    echo "Greater or equal 10"
}

# This is an expression-like conditional which calculates min(x, y)
let $r = if $x < $y { $x } else { $y }
```

Both the then and the else blocks must be enclosed in braces. The last expression in each block determines the result value of the block and it is this result value that is returned by the if-then conditional as its result value.

## While Loops

A while loop evaluates an expression at each loop turn to decide whether it should continue with the loop or whether it should end the loop. The while loop repeatedly executes the loop body as long as the loop conditional expression continues to evaluate to true.

Like conditionals, a while loop may be used in statement or expression form. In expression form the result of the while loop is either defined by the last expression in the loop body or the expression that is passed to the `break` keyword, if the loop is terminated by the break keyword.

```
# A statement-like while loop
while $i < 10 {
    echo $i
}

# An expression-like while loop. The result of the while loop is the value of $i
let $r = while $i < 10 {
    echo $i
    $i
}
```

The body of a while loop may contain the special keywords `continue` and `break`. Use `continue` to prematurely finish a loop iteration and to send execution back to the beginning of the loop:

```
while $i < 10 {
    if ($i % 2) == 0 {
        continue
    }

    echo $i
}
```

In this example the while loop executes the `echo` only if the variable `$i` holds an odd integer since execution is sent back to the beginning of the loop every time the variable holds an even integer.

The `break` keyword may be used to prematurely terminate a while loop altogether. The break keyword optionally takes an expression which it evaluates to calculate the value that should be returned by the while loop:

```
$var $i = 0

let $r = while true {
    let $x = input "Enter some text: "

    if $x == "end" {
        break $i
    }

    echo $x
    $i = $i + 1
}
```

This example repeatedly requests the user to enter some text and it counts how often the user enters text until he enters 'end'. The loop is terminated once the user enters 'end' and the break keyword returns the value of `$i` as the value of the while loop.

The `input` command returns `null` if the user cancels the input by pressing Ctrl-d. Compare the result with `null` to detect this:

```
let $name = input "Name: "

if $name == null {
    echo "Cancelled"
}
```

## For Loops

A for loop executes its loop body once for every element of an array:

```
for $name in ["foo", "bar"] {
    echo $name
}
```

The variable only exists inside of the loop and it can't be changed. The loop goes through the elements that the array had when the loop started. So it is fine to change the array in the loop body.

The elements may also come from a [pipe](Pipes.md): `for $line in (load a.txt | lines) { ... }`. The loop reads one line after the other and doesn't need to keep the whole file in memory.

`break`, `continue` and the result value work the same way as in a while loop.

## Do Blocks

Use `do` to execute a block of expressions where a single expression is expected. The result is the value of the last expression in the block:

```
let $size = do {
    let $w = 3
    $w * 2
}
```

A `do` block waits at its end for the [background commands](BackgroundCommands.md) that were started in it.

## Errors

A command that returns an exit status other than 0 has failed. This raises an exception which ends the script unless you handle it. The same is true for errors in an expression, e.g. a division by zero. The shell prints an exception that no one has handled together with the line number. External commands print their error message themselves. So the shell only adds a short line like `Error: line 3: copy failed.` in a script and nothing at the prompt.

Use `try` and `catch` to handle an exception:

```
try {
    copy $from $to
    delete $from
}
catch {
    echo "$command has failed with status $status: $message"
}
```

The rest of the `try` block is skipped if one of its expressions fails and the script continues with the `catch` block. It has access to these variables:

* `$command`: the name of the command that has failed. This is `null` if the exception wasn't raised by a command
* `$status`: the exit status of the command. 1 if the exception wasn't raised by a command
* `$message`: a description of the error. Note that external commands print their error message themselves. The message is just "failed with exit status N" in this case

A `try` without a `catch` does not handle the exception. It is passed on to the next `try` further up that has a `catch`.

Like all other control flow constructs, `try` may be used as an expression. Its value is the value of the `try` block or the value of the `catch` block if there was an exception:

```
let $size = try { file size $path } catch { 0 }
```

Use `try?` to ignore an exception. The value of the expression is `null` if there was one:

```
try? delete $tmpFile

let $text = try? load $path
if $text == null {
    echo "No such file"
}
```

`try?` applies to everything that follows it. It also accepts a block. The rest of the block is skipped if one of its expressions fails:

```
try? {
    cd $tmpDir
    delete $file
}
```

Use `throw` to raise an exception yourself. The text becomes the `$message`. `$command` is the name of the [function](Functions.md) that has executed the `throw`, or `null` if it wasn't inside of a function:

```
if !(exists $path) {
    throw "$path is missing"
}
```

Pressing Ctrl-C always ends the script. It can not be caught or ignored.

# Functions

A function gives a name to a block of code. You call it the same way as a command:

```
fun greet(times $count: Int, $name: String) {
    var $i = 0

    while $i < $count {
        echo "Hello" $name
        $i = $i + 1
    }
}

greet --times 2 World
```

A function can only be declared at the top level of a script or at the prompt, and not inside of a block. It may be called before its declaration. You can not use the name of a builtin command. A function with the name of an external command hides this command. Put the name in backticks to run the external command in this case.

## Parameters

A parameter is a variable name followed by a type. The variable is immutable. The following types are supported: `Int`, `Bool`, `String`, `Array` and `Dictionary`.

Put a name in front of the variable to turn the parameter into an option. A name that consists of a single character is a short option:

| Declaration | Call |
|-------------|------|
| `$name: String` | `World` |
| `times $count: Int` | `--times 2` or `--times=2` |
| `n $count: Int` | `-n 2` or `-n=2` |
| `verbose $isVerbose: Bool` | `--verbose` or `--no-verbose` |

An option of type Bool is false if it is missing. All other arguments are required, unless the parameter has a default value:

```
fun greet(times $count: Int = 1, $name: String = "World") {
    ...
}
```

A default value may be any expression. A command has to be in parentheses. The expression is evaluated every time the function is called without this argument. It may use the parameters in front of it. A positional parameter with a default value can't be followed by one without a default value.

The last parameter may take all remaining arguments. Add three dots to its type to do this. The variable is then an array:

```
fun remove(verbose $isVerbose: Bool, $files: String...) {
    for $file in $files {
        delete $file
    }
}

remove --verbose a.txt b.txt
remove ["a.txt", "b.txt"]
```

The elements of an array count as separate arguments, except if the type is `Array...`. Options have to be in front of the first remaining argument.


The shell checks the arguments and reports an error if one is missing or has the wrong type. Every function has an option `--help` which lists the parameters.

## Result

The result of a function is the value of the last expression in its body. Use `return` to leave the function early:

```
fun max($a: Int, $b: Int) {
    if $a > $b {
        return $a
    }
    $b
}

let $x = (max 3 5)
```

If the last expression is a command then its output is the result. The output of all other commands goes to the terminal, even if you assign the result of the function to a variable.

## Errors

Use `throw` to report an error. It stops the function and raises an exception that the caller may [catch](ControlFlow.md):

```
fun half($n: Int) {
    if ($n % 2) != 0 {
        throw "$n is odd"
    }
    $n / 2
}

let $x = try { half 5 } catch { 0 }
```

An exception that is raised by a command inside of the function also stops the function, unless the function catches it.

## Variables

A function has its own variables. It doesn't see the variables of the block that called it, and its own variables go away when it is done.

A function may read the variables that are declared at the top level of the script and the global variables. It has to name the scope if it wants to change one of them:

```
var $count = 0

fun countUp() {
    $script:count = $count + 1
}
```

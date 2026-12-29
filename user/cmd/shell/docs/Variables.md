# Variables

The Serena shell supports immutable and mutable variables. An immutable variable is a variable that can not be changed after it has been declared. A mutable variable on the other hand allows changing the value (and type) of the variable as often as you like.

A variable has to be declared with the `let` or `var` keyword before it can be used or reassigned. Use the `let` keyword to create an immutable variable and the `var` keyword to create a mutable variable. The following example shows how to declare variables:

```
let $a = 10         # Declares an immutable variable
var $b = "Hello"    # Declares a mutable variable
```

Note that a variable must be initialized with the value of an expression when you declare it.

Variable names must be prefixed with a dollar sign. This is true no matter whether you just want to get the value of a variable, declare it or change it.

The value of a mutable variable may be changed at any time simply by assigning the value of an expression to it. The new value may even be of a different type:

```
var $b = "Hello"

...

$b = 10
```

Although we assign an integer value to variable 'b', which up to this point held a string, the assignment is carried out and the type of the variable is changed to integer.

A variable has an access mode:

```
internal var $x = 10

public var $HOME = "/Users/johndoe
```

The access mode determines whether an external command or process can access the variable or not. An internal variable is only accessible to the shell and shell scripts started from the shell instance in which the variable was declared. A public variable is accessible to external commands and processes that are spawned from the shell in which the public variable was declared. Public variables is what is commonly known as environment variables in other shells.

## Types

Every variable has a type. Initially the type of the variable is determined by the type of the value that is assigned to the variable at declaration time. Later on the type is changed to reflect the most recently assigned value.

The following types are supported:

| Type  | Description |
|-------|-------------|
| Bool | Boolean values |
| Int     | 32bit integer values |
| String  | Character strings |
| Array   | An ordered list of values of any type |
| Dictionary | A list of values of any type. Every value has a name, the key |
| Void    | The type of the value `null`, which means "no value" |

## Literals

A variable may be initialized with a literal value. The literal value for an integer is just a sequence of decimal digits. The literal for a string is a single quoted or double quoted piece of text and the literals for a boolean value are the keywords `true` and `false`. The keyword `null` stands for "no value":

```
# An integer literal
$b = 1234

# A single quoted string literal. Every character is considered part of the string value.
$b = 'This will cost a lot $$$'

# A double quoted string literal. This kind of literal supports escape sequences, embedded variable names and expressions
$b = "Hello $NAME, is 1+2+3 really \(1+2+3)?"

# A boolean literal
$b = true
$b = false

# No value
$b = null
```

## Arrays

An array is written as a list of expressions in brackets. The elements may have different types and an element may be another array. Text must be quoted and a command must be enclosed in parentheses:

```
var $a = [1, "two", [3, 4]]
let $b = [
    (pwd),
    1 + 2,
]
```

Append an index in brackets to access an element. The first element has the index 0. There must be no space in front of the opening bracket. An index that is out of range is an error:

```
echo $a[0]
echo "The last number is \($a[2][1])"
$a[0] = 5
```

Note that you have to use the `\(...)` syntax to access an element inside of a string, because brackets are ordinary characters there.

Assigning an array to another variable creates a copy. Changing the copy doesn't change the original:

```
var $c = $a
$c[0] = 100         # $a[0] is still 5
```

Use the operator `+` to join two arrays, the `count` command to find out how many elements an array has and a [for loop](ControlFlow.md) to do something with every element.

## Dictionaries

A dictionary stores values under a name, which is called the key. It is written like an object in JSON. A key is a string or an expression that produces a string. The values follow the same rules as the elements of an array:

```
let $key = "size"
var $d = {
    "name": "foo",
    $key: 1 + 4,
    "tags": ["a", "b"],
}
```

Write the key in brackets to access a value. The value of a key that doesn't exist is `null`. Assigning a value to such a key adds it to the dictionary:

```
echo $d["name"]
echo $d["tags"][0]
$d["owner"] = "bar"
```

A dictionary remembers the order in which the keys were added. Assigning a dictionary to another variable creates a copy, like with an array. The `count` command returns the number of keys.

Note that `try? {` always starts a block. Put a dictionary in parentheses there.

## Lifetime and scopes

The lifetime of a variable is limited to the scope in which it is declared. A variable begins life at the point of its declaration and it ceases to exist at the end of the scope in which it is declared.

The name of a variable must be unique in the scope in which it is declared. So once a variable with name 'x' has been declared in a scope 's', no other variable can be declared in scope 's' with the same name of 'x'.

However, it is permissible to declare a variable in a child scope with a name 'x' even if a variable with the same name already exists in one of the parent scopes. The newly declared variable 'shadows' the like-named variable from the parent scope for the duration of the child scope.

Variable names support a special notation which allows you to refer to a variable in a specific scope:

```
echo $global:x      # Prints the value of the global variable 'x'

echo $script:x      # Prints the value of the script variable 'x'
```

There are no other scope names. A colon after any other variable name is plain text. E.g. `"$host:80"` is the value of the variable 'host' followed by ':80'.

A global variable is a variable that was declared on the shell level. Typically environment variables are declared on this level. A script variable is a variable that was declared at the top level of a shell script. It goes away when the script is done. There are no script variables at the prompt. A [function](Functions.md) has to name the scope if it wants to change such a variable.

## Environment Variables

Environment variables are also known as public variables in the Serena shell. Once declared they are accessible to all processes that are direct or indirect children of the shell instance in which the variable was declared.

Here is an example of how you can declare an environment variable with name 'A':

```
public var $X = "Hello"
```

Note that environment variables use all uppercase letters by convention.

Environment variables are scoped just like internal variables are. This means that an environment variable ceases to exist in the shell process at the point where the scope in which it is declared ends. Note however that since each child process receives a copy of all environment variables when it starts up, that the copy of the variable continues to exist inside a child process as long as the child process does not exit.

## Listing Variables

You can list all the variables accessible in the current scope with the help of the `vars` command. It shows the name and values of internal and public variables defined in the current scope and all parent scopes.

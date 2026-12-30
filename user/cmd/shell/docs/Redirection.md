# Redirection

A command writes its output to the terminal by default. Use `>` to write it to a file instead:

```
list > files.txt
```

An existing file is replaced. Use `>>` to add the output to the end of the file. The following redirections are supported:

| Redirection | Description |
|-------------|-------------|
| `> file`    | Writes the output to a file |
| `>> file`   | Adds the output to the end of a file |
| `err> file`, `err>> file` | Same for the error output of external commands |
| `all> file`, `all>> file` | Same for the output and the error output |
| `< file`    | An external command reads its input from a file |

You can use more than one redirection as long as every stream is only redirected once:

```
foo --verbose < in.txt > out.txt err> errors.txt
```

Redirections have to follow the last argument. `err>` and `all>` must be separate words without a space in front of the `>`.

## Text

The characters `<` and `>` need quotes if you want to use them in an argument:

```
echo "1 > 2"
```

The path of the file can not be a [pattern](Language.md).

## Values

A command that returns a value instead of printing something writes this value to the file:

```
load a.txt > b.txt
```

The value of a command is `null` if its output is redirected.

## Blocks and Functions

You can redirect the output of a whole `do` block or [function](Functions.md). This applies to everything that is executed in it:

```
do {
    echo "Files:"
    list
} > info.txt
```

## Comparisons

`<` and `>` are comparisons in an expression. Put a command or a `do` block in parentheses if you want to compare its value:

```
if (count $files) > 10 {
    echo "A lot of files"
}
```

The shell reports an error if you forget the parentheses in a condition.

## Errors

An error of a builtin command is an exception. Use [try](ControlFlow.md) to handle it. `err>` only redirects the error output of external commands.

An exception is raised if the file can not be opened or written.

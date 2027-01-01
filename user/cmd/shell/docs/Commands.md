# Commands

## `break`

Ends a loop and optionally causes the loop to return the result of the provided expression. A loop is an expression and thus a loop returns a result. The break command may be used to end a loop prematurely and to cause it to return the value of the expression that is passed to the break command.

The break command evaluates to `null` if no expression is provided.

Note that a break command may only appear inside of a loop body.

### Signature

`break [expr]`

### Parameters

* `expr`: the expression that should be evaluated to calculate the result value of a loop

## `cd`

Set the current working directory to the directory indicated by the provided path.

### Signature

`cd <path>`

### Parameters

* `path`: path to a directory

## `cls`

Clears the screen.

### Signature

`cls`

## `continue`

Causes a return to the beginning of the loop.

Note that the continue command may only appear inside of a loop body.

### Signature

`continue`

## `copy`

Copies one or more files from their current location in the filesystem to a new location in the filesystem hierarchy. Note that copying directories is currently not supported. The copy operation will preserve the permissions of the source file. However the user and group are assigned based on the user and group of the logged in user. The destination path may be a full path which specifies the destination directory and the filename. Or it may just specify the directory. The name and extension of the source file are preserved in this case.

The destination has to be an existing directory if there is more than one source file. Nothing is copied if two source files have the same name. If a file can not be copied then the command prints an error and continues with the next file.

Note that `copy *.txt` replaces the second file with the first one if exactly two files match the pattern. So do not forget the destination.

### Signature

`copy <src_path ...> <dst_path>`

### Parameters

* `src_path ...`: relative or absolute paths to the files to copy
* `dst_path`: relative or absolute path to the file to the destination directory where the file should be copied to. May optionally include the filename of the new file

## `count`

Returns the number of elements of an array or the number of keys of a dictionary. Counts the input of the [pipe](Pipes.md) if there is no value.

### Signature

`count [value]`

### Parameters

* `value`: an array or a dictionary

## `cpu`

Prints the model name of the installed CPU and, if applicable, the FPU.

### Signature

`cpu`

## `delete`

Deletes one or more directories or files indicated by the provided path(s). A directory must be empty to be eligible for deleting.

### Signature

`delete <path ...>`

### Switches

* `--verbose, -v`: causes delete to print the path of objects as they are being deleted

### Parameters

* `path ...`: one or more paths to files or directories

## `disk format`

Initializes an unformatted disk with the specified filesystem. The filesystem is set up with an empty root directory. Note that the only filesystem supported at this time is SerenaFS.

### Signature

`disk format <disk_path>`

### Switches

* `--type, -t`: specifies the name of the filesystem to create
* `--label, -l`: specifies the label that should be assigned to the disk
* `--owner, -o`: specifies the user and group id for the root directory
* `--permissions, -m`: specifies the permissions of the root directory
* `--quick, -q`: tells the tool that it should skip cleaning all disk blocks by setting their contents to 0

### Parameters

* `disk_path`: a path to a disk driver (typically found in `/dev`)

### Example

`disk format -t sefs /dev/fd1`

The disk in floppy disk drive 1 is formatted and initialized with a fresh Serena Filesystem copy. Note that it will take a while to complete the formatting process. Once completed the disk may be mounted and then accessed through the mountpoint directory.

## `disk fsid`

Prints the globally unique filesystem id of the filesystem on which the current working directory resides if no path is provided, or the filesystem id of the filesystem on which the file/directory resides to which the provided path points.

### Signature

`disk fsid [path]`

### Parameters

* `path`: a path to a file or directory

## `disk geometry`

Prints information about the geometry of the disk on which a filesystem is stored. The command prints information for the disk that holds the current working directory by default. Specify a path to a disk drive instead to print the geometry of this disk drive and specify a path to filesystem instead to print geometry information about the disk holding this filesystem. The command works for a disk drive even if its disk is mounted or in use by another program.

### Signature

`disk geometry [path]`

### Parameters

* `path`: a path to a file, directory or disk device

## `disk info`

Prints information about a filesystem. Eg the size, number of used and freed blocks, name of the underlying disk device, etc. The command prints information for the filesystem that holds the current working directory by default. Specify a path to a file or directory to print information about the filesystem on which it resides instead.

### Signature

`disk info [path]`

### Parameters

* `path`: a path to a file or directory

## `disk mount`

Mounts the filesystem stored on a disk and makes it accessible at the directory designated by the `--at` switch. Applications are able to access the filesystem once the mount operation has successfully completed.

### Signature

`disk mount <disk_path>`

### Switches

* `--at, -t`: specifies the directory at which the filesystem should be mounted. This switch is required

### Parameters

* `disk_path`: a path to a disk driver (typically found in `/dev`)

### Example

`disk mount --at /Volumes/FD1 /dev/fd1`

Mounts the disk in floppy disk drive 1 at the directory `/Volumes/FD1`. Once mounting has completed, the contents of the disk may be accessed through this directory path.

## `disk unmount`

Unmounts a filesystem. This command ensures that all cached data is first written to the disk and the the filesystem is unmounted.

### Signature

`disk unmount <at_path>`

### Switches

* `--force, -f`: reserved for forcing an unmount while the filesystem is still in use. This is not supported yet and the switch is currently ignored

### Parameters

* `at_path`: the path to the directory at which the filesystem is mounted

### Example

`disk unmount /Volumes/FD1`

Unmounts the filesystem mounted at the directory `/Volumes/FD1`. All data that is stored in the disk cache and hasn't been written to the disk yet is automatically written to the disk before the filesystem is unmounted. Once unmounted the contents of the filesystem is no longer accessible until it is mounted again.

## `display`

Prints the current display mode, lists all display modes or switches to another one. The screen is cleared if you switch to another mode and its size in characters changes too. The mode stays the same until you change it again or the computer is restarted.

A display mode is written as `<width>x<height>x<format>`. The width and height are in pixels. The format is one of these:

| Format         | Colors                                                         |
|----------------|----------------------------------------------------------------|
| `1` to `8`     | Number of bitplanes. 3 bitplanes are 8 colors and 8 are 256    |
| `ham6`, `ham8` | Hold-And-Modify with 6 or 8 bitplanes                          |
| `ehb6`         | Extra-Half-Bright: 32 colors, and the same with half the brightness |

Which display modes are available depends on the graphics chips of the computer. Use a format with at least 3 bitplanes to work with text. Text needs 8 colors, and it is not readable with `ham8`. Enter `display default` if you can't read the screen anymore.

You can only change the display mode on the console of the computer.

### Signature

`display [list | default | <width>x<height>[x<format>]]`

### Parameters

* `list`: lists all display modes. There is one line per screen size, with the formats that are available for it
* `default`: switches back to the display mode that the system has started with
* `<width>x<height>x<format>`: switches to this display mode. The format doesn't change if you leave it out

### Example

```
> display 640x512x3
```

## `do`

Executes a block. The result is the value of the last expression in the block.

### Signature

`do <block>`

### Parameters

* `block`: the block to execute

## `echo`

Prints the given list of strings separated by single space characters to standard out. The list of strings is followed by a single newline character. Note that all strings following a '--' parameter are printed verbatim and not interpreted as an option even if they start with '-' or '--' characters. A string in quotes and a number like -5 are never interpreted as an option.

### Signature

`echo [-n | --noline] [-s | --nospace] <strings ...>`

### Switches

* `--noline, -n`: tells echo that it should not print an extra newline at the end of the line
* `--nospace, -s`: tells echo that it should not print an extra space between adjacent strings

### Parameters

* `strings ...`: one or more strings to print

## `exists`

Checks whether the file or directory at path 'path' exists and returns true if that is the case and false otherwise.

### Signature

`exists <path>`

### Parameters

* `path`: path to a directory or file

## `exit`

Exits the current shell with the exit code 'exit_code'. The exit code is passed to the program that invoked the shell. An exit code of 0 is assumed if no exit code is provided.

Commands that are still running in the [background](BackgroundCommands.md) are stopped. You can not use `exit` in the background.

If the current shell is the login shell then this command ends your session and logs you out. The shell asks you to confirm this first: enter `y` to log out or `n` to stay logged in. Any other shell exits right away. Use the `logout` command to log out from any shell.

### Signature

`exit [exit_code]`

### Parameters

* `exit_code`: an integer that will be passed to the parent shell. A script exits with the exit code 1 if this is not an integer

## `file fsid`

Returns the filesystem id of the filesystem on which the filesystem object at path 'path' is stored.

### Signature

`file fsid <path>`

### Parameters

* `path`: a path to a file or directory

## `file gid`

Returns the group id of the filesystem object at path 'path'.

### Signature

`file gid <path>`

### Parameters

* `path`: a path to a file or directory

## `file permissions`

Returns the permissions of the filesystem object at path 'path'.

### Signature

`file permissions <path>`

### Parameters

* `path`: a path to a file or directory

## `file size`

Returns the byte size of the filesystem object at path 'path'.

### Signature

`file size <path>`

### Parameters

* `path`: a path to a file or directory

## `file type`

Returns the type of the filesystem object at path 'path': 0 is a regular file, 1 a directory, 2 a device, 3 a symbolic link, 4 a pipe and 5 a terminal.

### Signature

`file type <path>`

### Parameters

* `path`: a path to a file or directory

## `file uid`

Returns the user id of the filesystem object at path 'path'.

### Signature

`file uid <path>`

### Parameters

* `path`: a path to a file or directory

## `first`

Returns the first elements of an array. Takes them from the input of the [pipe](Pipes.md) if there is no array. It doesn't read more of the input than it needs.

### Signature

`first <count> [array]`

### Parameters

* `count`: the number of elements. The result has fewer elements if the array is shorter
* `array`: an array

## `for`

Executes its loop body once for every element of an array. The result is the value of the last expression in the loop body or the value that is passed to `break`.

### Signature

`for <variable> in <array> <body>`

### Parameters

* `variable`: the name of the variable that holds the element
* `array`: an array
* `body`: the loop body

## `glob`

Returns an array with the paths of the files and directories that match the patterns. The matches of a pattern are sorted. The array is empty if nothing matches.

| Pattern | Matches |
|---|---|
| `*` | any text within a name |
| `?` | a single character |
| `[a-z_]` | a single character of the set |
| `[!a-z]` | a single character that is not in the set. `[^a-z]` is the same |
| `[[:digit:]]` | a single character of a class: `alnum`, `alpha`, `blank`, `digit`, `lower`, `punct`, `space`, `upper` or `xdigit`. A class only knows ASCII characters |
| `**` | any number of directories, including none. Has to stand alone between slashes |
| `\` | the next character has no special meaning |

A name that starts with a `.` only matches if the pattern has the `.` too. `**` skips such directories. A pattern that ends with a `/` only matches directories. A path that starts with a `-` gets a `./` in front, so that no command mistakes it for an option.

### Signature

`glob <pattern ...>`

### Parameters

* `pattern`: a pattern. Put it in quotes if it contains a space or starts with a `[`

The command receives its patterns as they are. If you write a pattern as a mix of unquoted text and quoted strings or variables, then only the unquoted text is special: `glob $dir/*.c`. A single quoted string or variable is a pattern as a whole: `glob "*.c"`, `glob $pattern`.

### Example

```
for $file in glob "src/**/*.c" {
    echo $file
}
```

## `history`

Prints the contents of the shell history to standard out. Each history entry is printed as a separate line. The entries are printed in the order of newest to oldest.

### Signature

`history`

## `id`

Prints the real user and group id of the logged in user.

### Signature

`id`

## `if`

Causes the shell to evaluate the provided conditional expression to decide whether execution should continue with the provided then or else block. The else block is optional and execution continues with the first expression following the end of the then block if the conditional expression evaluates to false and there is no else block.

Note that an if command is an expression. This means that the result of the if expression is the result of the then block if the conditional expression evaluates to true, and the result of the else block otherwise.

### Signature

`if <cond_expr> <then_block> [else <else_block>]`

### Parameters

* `cond_expr`: the conditional expression
* `then_block`: the block to execute when the conditional expression evaluates to true
* `else_block`: the block to execute when the conditional expression evaluates to false

## `input`

Prints the prompt 'prompt' if provided and then allows the user to enter a line of text. Then returns the text that the user has entered.

The user may press Ctrl-d to cancel the input. The command returns `null` in this case and the script continues with the next command. Ctrl-c cancels the input and stops the script.

### Signature

`input [prompt]`

### Parameters

* `prompt`: a string

## `job foreground`

Brings a job to the foreground: gives it the terminal, lets it continue if it is suspended and waits until it has ended. Ctrl-c stops the job and Ctrl-z suspends it again. The job has to be an external command or a pipe of external commands. This command fails if the job fails.

### Signature

`job foreground <number>`

### Parameters

* `number`: the number of the job

## `job list`

Prints the number, the state and the text of all jobs. A job is a [background command](BackgroundCommands.md) that was started at the prompt. The state is one of `running`, `suspended`, `done`, `failed` and `stopped`. The `job` commands only work at the prompt.

### Signature

`job list`

## `job resume`

Lets a suspended job continue in the background.

### Signature

`job resume <number>`

### Parameters

* `number`: the number of the job

## `job stop`

Stops a job and waits until it has ended. An external command is asked to quit first. It is terminated if it is still running after 2 seconds.

### Signature

`job stop <number>`

### Parameters

* `number`: the number of the job

## `job suspend`

Suspends a job. The job has to be an external command or a pipe of external commands. Use `job resume` to let it continue.

### Signature

`job suspend <number>`

### Parameters

* `number`: the number of the job

## `job wait`

Waits until a job has ended. Waits for all jobs that are not suspended if there is no number. Ctrl-c stops the waiting and not the jobs. A job that fails doesn't cause this command to fail. The shell prints the error of the job before the next prompt.

### Signature

`job wait [number]`

### Parameters

* `number`: the number of the job

## `json`

Returns the JSON text of a value. Use this to pass an array to an external command as a single argument.

### Signature

`json <value>`

### Parameters

* `value`: a value of any type

## `let`

Defines a new immutable named variable in the current scope. An error is generated if a variable with that name already exists in the current scope. However, it is permissible to shadow a variable with the same name that was defined in one of the parent scopes.

The new variable is assigned the result of evaluating the provided initialization expression. Note that once created, the value of the variable can not be changed anymore.

The variable ceases to exist at the end of the current scope.

### Signature

`let <var_name> = <expr>`

### Parameters

* `var_name`: a variable name
* `expr`: an expression that is evaluated to calculate the value that should be assigned to the variable

## `load`

Loads and returns the contents of a text file.

### Signature

`load <path>`

### Parameters

* `path`: path to a text file

## `lines`

Splits text into an array of lines. The lines do not include the newline. Splits the input of the [pipe](Pipes.md) if there is no text.

### Signature

`lines [text]`

### Parameters

* `text`: the text

## `list`

Lists the contents of one or more directories as indicated by the provided paths. A path to a file lists just this file. Everything appears in a single listing without any headers. Lists the contents of the current working directory if no path is provided. By default the list command does not list entries that start with a '.'. Pass the '--all' parameter to enable the output of all directory entries.

The first character of a line shows the type: `-` is a regular file, `d` a directory, `h` a device, `l` a symbolic link, `p` a pipe and `t` a terminal.

### Signature

`list [-a | --all] [path ...]`

### Switches

* `--all, -a`: tells the list command to show all files and directories, even hidden ones

### Parameters

* `path ...`: one or more paths to directories or files

## `logout`

Ends your session and logs you out. All programs that are still running in the session are terminated. This command works in the login shell and in every shell that was started from it. Commands that follow it are not executed.

The shell asks you to confirm this first: enter `y` to log out or `n` to stay logged in. A logout command in a shell script is executed without a confirmation.

### Signature

`logout`

## `makedir`

Creates one or more empty directories at the file system locations designated by the provided paths. The last path component in a path specifies the name of the directory to create. Any non-existing intermediate directories are automatically created if you pass the '--parents' option.

### Signature

`makedir [-p | --parents] <path ...>`

### Switches

* `--parents, -p`: tells the makedir command that it should automatically create missing intermediate directories

### Parameters

* `path ...`: one or more paths to directories that should be created

## `popcd`

Pops the least recently saved current directory from the current directory stack and makes it the new current directory. Prints an error if the stack is empty.

### Signature

`popcd`

## `proc cwd`

Returns the current working directory of the process with id 'pid'.

### Signature

`proc cwd [pid]`

### Parameters

* `pid`: a process id. This is the process id of the shell by default

## `proc gid`

Returns the group id of the process with id 'pid'.

### Signature

`proc gid [pid]`

### Parameters

* `pid`: a process id. This is the process id of the shell by default

## `proc name`

Returns the name of the process with id 'pid'.

### Signature

`proc name [pid]`

### Parameters

* `pid`: a process id. This is the process id of the shell by default

## `proc resume`

Lets a suspended process continue. Use `job resume` for a job of the shell.

### Signature

`proc resume <pid>`

### Parameters

* `pid`: a process id

## `proc send`

Sends an event to a process. The process decides how it reacts to the event. The default action applies if it isn't interested in the event. You can only send an event to a process that runs as the same user as you.

### Signature

`proc send <event> <pid>`

### Parameters

* `event`: the name of a process event
* `pid`: a process id. 0 is the shell

| Event        | Default Action | Meaning                                                              |
|--------------|----------------|----------------------------------------------------------------------|
| `interrupt`  | Terminate      | Same as if the user had pressed Ctrl-c                               |
| `quit`       | Terminate      | The process should quit                                              |
| `suspend`    | Suspend        | Same as if the user had pressed Ctrl-z                               |
| `resume`     | Resume         | Resumes the process. The process can not prevent this                |
| `tty-size`   | None           | The size of the terminal screen has changed                          |
| `cpu-limit`  | Terminate      | The process has exceeded its CPU time limit                          |
| `bkg-read`   | Suspend        | The process has tried to read from the terminal in the background    |
| `bkg-write`  | Suspend        | The process has tried to write to the terminal in the background     |

### Example

```
> proc send interrupt 42
```

## `proc stop`

Stops a process and waits until it has ended. The process is asked to quit first. It is terminated if it is still running after 2 seconds. Ctrl-c ends the waiting. You can not stop the shell itself. Use `exit` instead.

### Signature

`proc stop <pid>`

### Parameters

* `pid`: a process id

## `proc suspend`

Suspends a process. The process can not prevent this, unlike with `proc send suspend`. Use `proc resume` to let it continue. Use `job suspend` for a job of the shell. You can not suspend the shell itself.

### Signature

`proc suspend <pid>`

### Parameters

* `pid`: a process id

## `proc uid`

Returns the user id of the process with id 'pid'.

### Signature

`proc uid [pid]`

### Parameters

* `pid`: a process id. This is the process id of the shell by default

## `proc umask`

Returns the umask of the process with id 'pid'.

### Signature

`proc umask [pid]`

### Parameters

* `pid`: a process id. This is the process id of the shell by default

## `pushcd`

Saves the current directory on a stack and then makes `path` the new current directory if a path is specified.

### Signature

`pushcd [path]`

### Parameters

* `path`: path of the directory to make current

## `pwd`

Returns the absolute path of the current working directory.

### Signature

`pwd`

## `rename`

Renames the file or directory located at a source path to the destination path. A file that already exists at the destination path is atomically deleted and replaced with the source file. The source is moved into the destination and keeps its name if the destination path is an existing directory.

You can move more than one file or directory at once. The destination has to be an existing directory in this case. Nothing is moved if two sources have the same name. If a file can not be moved then the command prints an error and continues with the next one.

### Signature

`rename <src_path ...> <dst_path>`

### Parameters

* `src_path ...`: paths to source files or directories
* `dst_path`: path to a destination directory or file

## `shell`

Starts a new shell instance as a child process of the current shell. The new shell inherits all environment variables, the root directory and the current working directory of its parent shell. Exit the new shell by issuing an "exit" command on the command line. The shell runs in interactive mode by default.

If a string is provided as the last argument to the shell then this string is interpreted as the path to a shell script. The shell loads the script and executes it. The '--command' switch causes the shell to interpret the string as a shell command instead of a path to a script file. Multiple commands may be provided in a single string by separating them with a semicolon (';') character.

### Signature

`shell [-c | --command] [-l | --login] [string]`

### Switches

* `--command, -c`: tells the shell that it should interpret the provided string as a command and execute it
* `--login, -l`: tells the shell that it is the login shell. The system uses this switch to start the first shell of a session

### Parameters

* `string`: either the name of a script file or a string that should be interpreted as a command to execute

## `return`

Leaves a [function](Functions.md). The value of the expression is the result of the function. The result is `null` if there is no expression.

### Signature

`return [expression]`

## `save`

Writes the provided data to a new file at location 'path'. Any existing data is by default overridden. The provided data is appended to the end of an existing file if the '--append' switch is provided. Saves the input of the [pipe](Pipes.md) if there is no data. Every element of an array is written on a line of its own in this case.

### Signature

`save [-a | --append] [-r | --raw] [data] to <path>`

### Switches

* `--append, -a`: tells the save command that it should append new data to an already existing file
* `--raw, -r`: tells the save command that the input data is raw bytes rather than text

### Parameters

* `data`: the input data which may be text or raw bytes
* `path`: path to a file

## `shutdown`

Ends your session and shuts the system down. All programs that are still running in the session are terminated, cached data is written to disk and no one is able to log in anymore. The system shows a message once it is safe to turn off power. It tells you if some of the data could not be written to disk.

The shell asks you to confirm this first: enter `y` to shut down or `n` to cancel. A shutdown command in a shell script is executed without a confirmation.

### Signature

`shutdown`

## `status`

Prints information about all active processes in the system.

### Signature

`status`

## `throw`

Raises an exception. The script ends if no `try` handles it.

### Signature

`throw <message>`

### Parameters

* `message`: a string that describes the error

## `type`

Prints the contents of the file 'path' to the console. Prints its input if there is no path and the command is used in a [pipe](Pipes.md). Pass the switch '--hex' to print the file contents as a series of hexadecimal numbers.

### Signature

`type [--hex] [path]`

### Switches

* `--hex`: tells the type command that it should display the file contents in the form of a hex-dump

### Parameters

* `path`: path to a text or binary file

## `uptime`

Returns the number of milliseconds that have elapsed since boot.

## `var`

Defines a new mutable named variable in the current scope. An error is generated if a variable with that name already exists in the current scope. However, it is permissible to shadow a variable with the same name that was defined in one of the parent scopes.

The new variable is assigned the result of evaluating the provided initialization expression. Note that the type of the variable may be changed later to a different type by assigning a value with a different type to the variable.

The variable ceases to exist at the end of the current scope.

### Signature

`var <var_name> = <expr>`

### Parameters

* `var_name`: a variable name
* `expr`: an expression that is evaluated to calculate the value that should be assigned to the variable

## `vars`

Lists all variables defined in the current scope. Local (internal) variables are listed first and public (environment) variables are listed second.

### Signature

`vars`

## `wait`

Pauses execution for the specified amount of milliseconds, seconds, minutes or hours.

### Signature

`wait <duration>[ms, s, m, h]`

### Parameters

* `duration`: a positive integer giving a duration in milliseconds, seconds, minutes or hours

## `while`

Defines a while loop that executes its loop body as long as the conditional expression continues to evaluate to true. Once the conditional expression evaluates to false, the loop ends and execution continues with the first expression that follows the loop body.

A while loop is an expression. The result of the while expression is the result of the last expression inside the loop body if the loop is not prematurely ended by executing a break expression. If a loop is ended prematurely with the help of a break expression, then the value of the break expression is the result of the while loop.

### Signature

`while <cond_expr> <body>`

### Parameters

* `cond_expr`: a conditional expression
* `body`: the loop body

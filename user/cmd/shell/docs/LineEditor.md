# Line Editor

You enter shell commands in the shell's line editor. The line editor allows you to enter, edit and recall previously entered commands. Please note that the line editor is currently limited to override/replace mode.

To enter a command, type it in the currently active line and hit the return/enter key. This triggers the execution of the command and it adds the command to the command history. A previously entered command may be recalled by pressing the cursor-up key. You may scroll through all commands in the command history by pressing the cursor-up and cursor-down keys repeatedly.

The line editor supports a number of editing functions which are described in the following table:

|Keys to Press | Description                                                    |
|--------------|----------------------------------------------------------------|
| Ctrl-a       | Move cursor to the start of the line                           |
| Ctrl-e       | Move cursor to the end of the line                             |
| Ctrl-b       | Move cursor one character to the left                          |
| Ctrl-f       | Move cursor one character to the right                         |
| Ctrl-l       | Clear screen and restart input                                 |
| Ctrl-c       | Discard the input and start over with an empty line            |
| Ctrl-d       | Delete the character under the cursor. Start over with a fresh prompt if the line is empty |
| Ctrl-i       | Toggles insert (default) and override mode                     |
| Ctrl-p       | Replace the input with the next older entry from the history   |
| Ctrl-n       | Replace the input with the next younger entry from the history |
| Cursor Left  | Move cursor one character to the left                          |
| Cursor Right | Move cursor one character to the right                         |
| Cursor Up    | Replace the input with the next older entry from the history   |
| Cursor Down  | Replace the input with the next younger entry from the history |
| Home         | Move cursor to the start of the line                           |
| End          | Move cursor to the end of the line                             |
| Backspace    | Delete the character to the left of the cursor                 |
| Delete       | Delete the character under the cursor                          |
| Insert       | Toggles insert (default) and override mode                     |

Not all key combinations are supported on all platforms. Eg the Home and End keys are not available on standard Amiga keyboards.

## Unfinished Lines

The prompt always appears at the start of a line. If a command doesn't end its output with a newline, then the shell marks the end of the output with an inverse `%` character and shows the prompt in the next line. The `%` is not part of the output of the command. Note that this requires a terminal that is able to wrap lines. VT05 and VT52 terminals are not able to do this.

## Stopping a Command

Press Ctrl-c while a command is running to terminate it. This also stops the rest of the line that you have entered, including any loop or script that has started the command. Built-in commands which don't take long, like `list`, complete first.

Ctrl-\\ does the same as Ctrl-c, except that it sends a different process event to the command (`PROC_EVT_QUIT` instead of `PROC_EVT_INTERRUPT`). It may work if a command does not react to Ctrl-c.

## Other Hot Keys

These keys work while a command is running:

|Keys to Press | Description                                                    |
|--------------|----------------------------------------------------------------|
| Ctrl-d       | Tell the command that its input has ended                      |
| Ctrl-z       | Suspend the command and turn it into a [job](BackgroundCommands.md) |
| Ctrl-s       | Pause the output                                               |
| Ctrl-q       | Resume the output                                              |

The output stays paused if the command terminates in the meantime. Press Ctrl-q to see the rest of the output and the prompt.

Note that the terminal implements these keys. A command may change them or turn them off while it is running. Ctrl-z only works if the whole line is an external command or a pipe of external commands.

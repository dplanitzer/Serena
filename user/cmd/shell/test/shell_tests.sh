# SPDX-License-Identifier: MIT
#
# Copyright (c) 2026 Dietmar Planitzer
#

# Tests for the shell language. Run it with 'shell shell_tests.sh'

let $file = "/tmp/shell_tests.tmp"
var $failed = 0


# A command that is nested in the arguments of another command
save "a" to $file
save (load $file)"b" to $file
if (load $file) != "ab" {
    echo "FAILED: command nested in an argument"
    $failed = $failed + 1
}

save "<\(load $file)>" to $file
if (load $file) != "<ab>" {
    echo "FAILED: command nested in a string argument"
    $failed = $failed + 1
}


# A '$' that isn't the start of a variable name
let $x = 5
if "costs $ 5" != 'costs $ 5' {
    echo "FAILED: dollar sign inside a string"
    $failed = $failed + 1
}
if "5$" != '5$' {
    echo "FAILED: dollar sign at the end of a string"
    $failed = $failed + 1
}
if "$x: $x" != "5: 5" {
    echo "FAILED: variable name followed by a colon"
    $failed = $failed + 1
}
if "$script:x" != "5" {
    echo "FAILED: variable name with a scope"
    $failed = $failed + 1
}
let $local = 1
if "$local:x" != "1:x" || (try? $global:x) != null {
    echo "FAILED: scopes"
    $failed = $failed + 1
}
if "$x:80" != "5:80" {
    echo "FAILED: colon that doesn't belong to the variable name"
    $failed = $failed + 1
}


# '&&' and '||' end a command and the right side may be a command too
let $noFile = "/tmp/does_not_exist"
save "a" to $file
if exists $file && exists $noFile {
    echo "FAILED: conjunction of commands"
    $failed = $failed + 1
}
var $isOk = exists $noFile || exists $file
if !$isOk {
    echo "FAILED: disjunction of commands"
    $failed = $failed + 1
}
$isOk = false
if (file size $file) == 1 && exists $file && $x == 5 {
    $isOk = true
}
if !$isOk {
    echo "FAILED: conjunction of a comparison and a command"
    $failed = $failed + 1
}
if exists $noFile && null {
    echo "FAILED: right side of a conjunction is not needed"
    $failed = $failed + 1
}
save "a&&b" to $file
if (load $file) != "a&&b" {
    echo "FAILED: quoted conjunction"
    $failed = $failed + 1
}


# 'continue' and 'break'
var $i = 0
let $sum = 100 + while $i < 4 {
    $i = $i + 1
    if $i == 2 {
        continue
    }
    $i
}
if $sum != 104 {
    echo "FAILED: continue after a completed iteration: $sum"
    $failed = $failed + 1
}

$i = 0
let $last = while $i < 3 {
    $i = $i + 1
    if $i == 3 {
        continue
    }
    $i
}
if $last != null {
    echo "FAILED: continue in the last iteration: $last"
    $failed = $failed + 1
}

$i = 0
let $partial = 100 + while true {
    $i = $i + 1
    let $t = 1 + if $i == 2 { continue } else { if $i == 4 { break 7 } else { 2 } }
    $t
}
if $partial != 107 {
    echo "FAILED: break and continue inside an operand: $partial"
    $failed = $failed + 1
}


# Numbers are passed to a command the way they were written
save 007 to $file
if (load $file) != "007" {
    echo "FAILED: number with leading zeros"
    $failed = $failed + 1
}

save 2026-01-05 to $file
if (load $file) != "2026-01-05" {
    echo "FAILED: date as an argument"
    $failed = $failed + 1
}

save 32232323213213 to $file
if (load $file) != "32232323213213" {
    echo "FAILED: number that does not fit in an integer"
    $failed = $failed + 1
}

if 007 != 7 {
    echo "FAILED: integer with leading zeros"
    $failed = $failed + 1
}


# 'else' in a line of its own
let $branch = if $x == 1 { "then" }

# A comment and empty lines are fine too
else {
    "else"
}
if $branch != "else" {
    echo "FAILED: else in a line of its own"
    $failed = $failed + 1
}

let $noElse = if $x == 1 { "then" }

if $noElse != null {
    echo "FAILED: if without an else"
    $failed = $failed + 1
}


# Keywords as arguments
save break to $file
if (load $file) != "break" {
    echo "FAILED: break as an argument"
    $failed = $failed + 1
}

save continue to $file
if (load $file) != "continue" {
    echo "FAILED: continue as an argument"
    $failed = $failed + 1
}


# An escaped newline joins two lines
let $joined = "Hello \
World"
if $joined != "Hello World" {
    echo "FAILED: escaped newline inside a string"
    $failed = $failed + 1
}


# Nested expressions and blocks. These need more than the 4KB stack of a main vcpu
if ((((((((((((((((((((1)))))))))))))))))))) != 1 {
    echo "FAILED: nested parentheses"
    $failed = $failed + 1
}

let $nested = if true { if true { if true { if true { if true { if true { if true { if true { "deep" } } } } } } } }
if $nested != "deep" {
    echo "FAILED: nested blocks"
    $failed = $failed + 1
}


# Arguments and results
let $dir = "/tmp"
save a"b"'c'$x(1 + 2)"-\($x)"$dir to $file
if (load $file) != "abc53-5/tmp" {
    echo "FAILED: argument that is made up of several parts"
    $failed = $failed + 1
}

save "" to $file
if (load $file) != "" {
    echo "FAILED: empty argument"
    $failed = $failed + 1
}

save "12345" to $file
if (file size $file) + 1 != 6 {
    echo "FAILED: integer result"
    $failed = $failed + 1
}
if (exists $file) != true || (exists "/tmp/does_not_exist") != false {
    echo "FAILED: boolean result"
    $failed = $failed + 1
}

# Every command should clean up the value stack
$i = 0
while $i < 600 {
    let $a = exists $file
    let $b = exists (load $file)
    $i = $i + 1
}

save `type` to $file
if (load $file) != "type" {
    echo "FAILED: backticks in an argument"
    $failed = $failed + 1
}


# Unquoted text keeps its spelling, no matter whether it turns into a number, bool or null
save 0 to $file
if (load $file) != "0" {
    echo "FAILED: zero as an argument"
    $failed = $failed + 1
}
save -- -5 to $file
if (load $file) != "-5" {
    echo "FAILED: negative number as an argument"
    $failed = $failed + 1
}
save -- -0 to $file
if (load $file) != "-0" {
    echo "FAILED: negative zero as an argument"
    $failed = $failed + 1
}
save 2147483647 to $file
if (load $file) != "2147483647" {
    echo "FAILED: biggest integer as an argument"
    $failed = $failed + 1
}
save 2147483648 to $file
if (load $file) != "2147483648" {
    echo "FAILED: number bigger than the biggest integer as an argument"
    $failed = $failed + 1
}
save -- -2147483648 to $file
if (load $file) != "-2147483648" {
    echo "FAILED: smallest integer as an argument"
    $failed = $failed + 1
}
save -- -2147483649 to $file
if (load $file) != "-2147483649" {
    echo "FAILED: number smaller than the smallest integer as an argument"
    $failed = $failed + 1
}
save true to $file
if (load $file) != "true" {
    echo "FAILED: true as an argument"
    $failed = $failed + 1
}
save null to $file
if (load $file) != "null" {
    echo "FAILED: null as an argument"
    $failed = $failed + 1
}
save (2 > 1) to $file
if (load $file) != "true" {
    echo "FAILED: boolean expression as an argument"
    $failed = $failed + 1
}


# Options and arguments
save -5 to $file
if (load $file) != "-5" {
    echo "FAILED: negative number is not an option"
    $failed = $failed + 1
}
save "-x" to $file
if (load $file) != "-x" {
    echo "FAILED: quoted string is not an option"
    $failed = $failed + 1
}
save b --append to $file
save -ar 7 to $file
if (load $file) != "-xb7" {
    echo "FAILED: options"
    $failed = $failed + 1
}
save -a --no-append abc to $file
if (load $file) != "abc" {
    echo "FAILED: negated option"
    $failed = $failed + 1
}
if (file size $file) != 3 {
    echo "FAILED: subcommand"
    $failed = $failed + 1
}
shell --command "save 'from a command' to $file"
if (load $file) != "from a command" {
    echo "FAILED: arguments of the shell"
    $failed = $failed + 1
}
if (proc umask) != (proc umask 0) {
    echo "FAILED: optional integer argument"
    $failed = $failed + 1
}
if (try { proc send foo 0 } catch { $message }) != "unknown process event 'foo'" || (try { proc send interrupt } catch { $message }) != "expected a process id" || (try { proc send win-change 0; "ok" } catch { $message }) != "ok" {
    echo "FAILED: proc send"
    $failed = $failed + 1
}
if (try { proc stop 0 } catch { $message }) != "can not stop the shell" || (try { proc suspend 0 } catch { $message }) != "can not suspend the shell" || (try { proc stop } catch { $message }) != "expected a process id" {
    echo "FAILED: proc stop and proc suspend"
    $failed = $failed + 1
}
if (try { proc stop 1000000; "ok" } catch { "no" }) != "no" || (try { proc suspend 1000000; "ok" } catch { "no" }) != "no" || (try { proc resume 1000000; "ok" } catch { "no" }) != "no" {
    echo "FAILED: proc with a process that does not exist"
    $failed = $failed + 1
}
let $oldDir = pwd
pushcd /System
if (pwd) != "/System" {
    echo "FAILED: pushcd"
    $failed = $failed + 1
}
popcd
if (pwd) != $oldDir {
    echo "FAILED: popcd"
    $failed = $failed + 1
}
echo "The next lines should be: exists: expected a path, exists: superfluous argument 'b', save: unknown option '-x', load: expected a string instead of null, file: unknown command 'foo'"
try? shell -c "exists"
try? shell -c "exists a b"
try? shell -c "save -x a to b"
try? shell -c "load (null)"
try? shell -c "file foo a"
echo "The next lines should be: proc: expected an integer, wait: unknown time unit 'x', wait: invalid duration '-5', popcd: empty stack, list: expected a string instead of null, id: superfluous argument 'foo', exit: expected an integer"
try? shell -c "proc uid abc"
try? shell -c "wait 5x"
try? shell -c "wait -5"
try? shell -c "popcd"
try? shell -c "list (null)"
try? shell -c "id foo"
try? shell -c "exit abc; echo 'FAILED: exit does not exit'"
echo -s "The next line should be: " "-n a -n 007 -5 true null"
echo "-n" a -n 007 -5 true null



# A script warns about results that are ignored, but only once per expression
echo "The next two lines should be: Warning: line 1, Warning: line 5"
save "1 + 2\nvar \$i = 0\nwhile \$i < 3 {\n    \$i = \$i + 1\n    \$i; null\n}\n" to $file
shell $file


# Exceptions
var $log = ""
try {
    $log = "$log 1"
    load $noFile
    $log = "$log 2"
}
catch {
    $log = "$log $command $status"
    if $message == "" {
        $log = "$log no message"
    }
}
if $log != " 1 load 1" {
    echo "FAILED: try-catch:$log"
    $failed = $failed + 1
}
if (try { 1 } catch { 2 }) != 1 || (try { load $noFile } catch { 2 }) != 2 {
    echo "FAILED: result of try-catch"
    $failed = $failed + 1
}
if (try { 1 / 0 } catch { $command }) != null || (try { 1 / 0 } catch { $message }) != "Division by zero" {
    echo "FAILED: exception that is not from a command"
    $failed = $failed + 1
}
if (try { try { load $noFile } } catch { "outer" }) != "outer" {
    echo "FAILED: try without a catch"
    $failed = $failed + 1
}
if (try { try { load $noFile } catch { cd $noFile } } catch { $command }) != "cd" {
    echo "FAILED: exception inside of a catch"
    $failed = $failed + 1
}
if (try { shell -c "exit 7" } catch { "$command $status" }) != "shell 7" {
    echo "FAILED: exit status of an external command"
    $failed = $failed + 1
}
if (try { let $status = 3; load $noFile } catch { let $status = 4; $status }) != 4 {
    echo "FAILED: catch variables can be shadowed"
    $failed = $failed + 1
}
if (try? load $noFile) != null || (try? 5) != 5 || (try? { load $noFile; 5 }) != null {
    echo "FAILED: try?"
    $failed = $failed + 1
}
$log = ""
try? {
    $log = "$log 1"
    cd $noFile
    $log = "$log 2"
}
if $log != " 1" {
    echo "FAILED: try? with a block:$log"
    $failed = $failed + 1
}
$log = ""
$i = 0
while $i < 4 {
    $i = $i + 1
    $log = "$log$i"
    let $n = 1 + try {
        if $i == 1 {
            continue
        }
        if $i == 3 {
            break
        }
        1 + (load $noFile)
    }
    catch {
        1
    }
    $log = "$log=$n,"
}
if $log != "12=2,3" {
    echo "FAILED: break and continue inside of a try: $log"
    $failed = $failed + 1
}
if "\(try? load $noFile)" != "null" {
    echo "FAILED: try? inside of a string"
    $failed = $failed + 1
}
echo -s "The next line should be: " "try catch"
echo try catch
echo "The next line should be: Error: line 2: load: /tmp/does_not_exist: ..."
save "try? load $noFile\nload $noFile\necho 'FAILED: exception does not end the script'\n" to $file
if (try { shell $file } catch { $status }) != 1 {
    echo "FAILED: exit status of a failed script"
    $failed = $failed + 1
}


echo "The next two lines should be: an error message from delete, Error: line 2: delete failed"
try? shell -c "null\ndelete $noFile"


# Captured output
if (cls) != null {
    echo "FAILED: captured cls"
    $failed = $failed + 1
}
if (shell -c "echo hello") != "hello" || "<\(shell -c 'echo hello')>" != "<hello>" {
    echo "FAILED: output of an external command"
    $failed = $failed + 1
}
let $number = shell -c "echo 42"
if $number != "42" {
    echo "FAILED: captured output is a string"
    $failed = $failed + 1
}
if (shell -c "echo a; echo ''") != "a\n" || (shell -c "null") != "" {
    echo "FAILED: newline at the end of the output"
    $failed = $failed + 1
}
save (shell -c 'var $k = 0; while $k < 500 { echo 0123456789; $k = $k + 1 }') to $file
if (file size $file) != 5499 {
    echo "FAILED: output that is bigger than a pipe"
    $failed = $failed + 1
}
if (try? shell -c "echo wrong; exit 3") != null || (try { shell -c "echo wrong; exit 3" } catch { $status }) != 3 {
    echo "FAILED: output of a command that has failed"
    $failed = $failed + 1
}
if (echo abc def) != "abc def" || (echo x) != "x" || (echo "") != "" || (pwd) != $oldDir {
    echo "FAILED: output of a builtin command"
    $failed = $failed + 1
}
if (cd .) != null {
    echo "FAILED: builtin command without any output"
    $failed = $failed + 1
}
let $brk = while true { break shell -c "echo b" }
if $brk != "b" {
    echo "FAILED: output of a command that belongs to a break"
    $failed = $failed + 1
}
echo "The next two lines should be: one, two"
let $lastOut = if true {
    shell -c "echo one"
    echo two
    shell -c "echo three"
}
if $lastOut != "three" {
    echo "FAILED: only the last command of a block is captured"
    $failed = $failed + 1
}


# Arrays
let $arr = [1, "two", true, null, [3, 4]]
var $c = [
    1,      # a comment
    1 + 1,
    (count [1, 2, 3]),
]
if (count $arr) != 5 || (count []) != 0 || (count $c) != 3 {
    echo "FAILED: number of array elements"
    $failed = $failed + 1
}
if $arr[0] != 1 || $arr[1] != "two" || $arr[3] != null || $arr[4][1] != 4 || $c[$c[0]] != 2 || [5, 6][1] != 6 {
    echo "FAILED: array elements"
    $failed = $failed + 1
}
if $c != [1, 2, 3] || [1, "2"] == [1, 2] || [1] == [1, 2] || [1] + [[2], 3] != [1, [2], 3] || [] == null {
    echo "FAILED: array operators"
    $failed = $failed + 1
}
var $copy = $c
$copy[1] = "x"
if $c != [1, 2, 3] || $copy != [1, "x", 3] {
    echo "FAILED: a copy of an array is independent"
    $failed = $failed + 1
}
$copy = [[1, 2], $c]
$copy[1][2] = $copy
if $copy != [[1, 2], [1, 2, [[1, 2], [1, 2, 3]]]] || $c != [1, 2, 3] {
    echo "FAILED: change an element of a nested array"
    $failed = $failed + 1
}
if (try { $c[3] } catch { $message }) != "Index out of range" || (try? $c[-1]) != null || (try? $c["a"]) != null || (try? $failed[0]) != null {
    echo "FAILED: wrong index"
    $failed = $failed + 1
}
try? { $c[3] = 4 }
try? { $arr[0] = 2 }
if $c != [1, 2, 3] || $arr[0] != 1 {
    echo "FAILED: assignments that must not work"
    $failed = $failed + 1
}
var $deepArray = []
try? {
    while true {
        $deepArray = [$deepArray]
    }
}
if (count $deepArray) != 1 {
    echo "FAILED: array that is nested too deeply"
    $failed = $failed + 1
}

# Arrays and commands
if (echo $c) != "[1, 2, 3]" || (echo $c[0] [1, "a b"] x) != "1 [1, \"a b\"] x" || "\($c[1]) $c[1]" != "2 [1, 2, 3][1]" {
    echo "FAILED: array as text"
    $failed = $failed + 1
}
if (echo "file[1].txt" a[ "[1]" 5\[a] a[]) != "file[1].txt a[ [1] 5[a] a[]" {
    echo "FAILED: brackets that are just text"
    $failed = $failed + 1
}
if (json $arr) != "[1, \"two\", true, null, [3, 4]]" || (json "a\n\"") != "\"a\\n\\\"\"" {
    echo "FAILED: json"
    $failed = $failed + 1
}
let $cmdArgs = ["-c", "echo a b"]
if (shell $cmdArgs) != "a b" || (try? shell -c "exit 0" [null]) != null {
    echo "FAILED: array as arguments of an external command"
    $failed = $failed + 1
}
save "a" to $file
delete [$file]
if exists $file {
    echo "FAILED: array as arguments of a builtin command"
    $failed = $failed + 1
}


# Dictionaries
let $key = "size"
var $dict = {
    "name": "foo",      # a comment
    $key: 1 + 4,
    "tags": ["a", {"b": null}],
}
if (count $dict) != 3 || (count {}) != 0 || $dict["name"] != "foo" || $dict[$key] != 5 || $dict["tags"][1]["b"] != null || {"a": 7}["a"] != 7 {
    echo "FAILED: dictionary elements"
    $failed = $failed + 1
}
if $dict["none"] != null || (try? $dict[0]) != null || (try? ({1: 2})) != null || (try? $dict["none"]["x"]) != null {
    echo "FAILED: missing or wrong key"
    $failed = $failed + 1
}
if {"a": 1, "b": 2} != {"b": 2, "a": 1} || {"a": 1} == {"a": 2} || {"a": null} == {"b": null} || {} == {"a": 1} || {"a": 1, "a": 2} != {"a": 2} {
    echo "FAILED: compare dictionaries"
    $failed = $failed + 1
}
if "$dict" != "{\"name\": \"foo\", \"size\": 5, \"tags\": [\"a\", {\"b\": null}]}" || (json {}) != "{}" {
    echo "FAILED: dictionary as text"
    $failed = $failed + 1
}
var $dict2 = $dict
$dict2["name"] = "bar"
$dict2["new"] = 1
$dict2["tags"][1]["b"] = {"c": 2}
if $dict["name"] != "foo" || (count $dict) != 3 || $dict["tags"] != ["a", {"b": null}] {
    echo "FAILED: a copy of a dictionary is independent"
    $failed = $failed + 1
}
if (json $dict2) != "{\"name\": \"bar\", \"size\": 5, \"tags\": [\"a\", {\"b\": {\"c\": 2}}], \"new\": 1}" {
    echo "FAILED: change a dictionary"
    $failed = $failed + 1
}
try? { $dict2["none"]["x"] = 1 }
if (count $dict2) != 4 {
    echo "FAILED: assignment to a missing dictionary"
    $failed = $failed + 1
}

# '{' starts a block or a dictionary
if $dict == {} {
    echo "FAILED: empty dictionary in a header"
    $failed = $failed + 1
}
if (echo {"a": 1} x) != "{\"a\": 1} x" {
    echo "FAILED: dictionary as an argument"
    $failed = $failed + 1
}
if (try? echo {"a": 1}) != "{\"a\": 1}" || "\(json {"a": 1})" != "{\"a\": 1}" {
    echo "FAILED: dictionary as an argument inside of another expression"
    $failed = $failed + 1
}
var $isBlock = false
if exists $noFile || exists . {
    $isBlock = true
}
if !$isBlock || (if true { {"a": 1} }) != {"a": 1} || (do { {} }) != {} {
    echo "FAILED: block"
    $failed = $failed + 1
}
save "a" to $file
if (try? shell -c "exit 0" {"a": null}) != "" || (try? { delete {"a": 1} }) != null {
    echo "FAILED: dictionary as an argument of a command"
    $failed = $failed + 1
}


# for and do
var $forSum = 0
for $x in $c {
    if $x == 2 {
        continue
    }
    $forSum = $forSum + $x
    $c[1] = 100
}
if $forSum != 4 || $c != [1, 100, 3] {
    echo "FAILED: for loop"
    $failed = $failed + 1
}
if (for $x in [1, 2, 3] { $x * 2 }) != 6 || (for $x in [] { 1 }) != null || (for $x in [1, 2, 3] { if $x == 2 { break $x * 10 } }) != 20 {
    echo "FAILED: result of a for loop"
    $failed = $failed + 1
}
$forSum = 0
for $x in [[1, 2], [3, 4]] {
    for $y in $x {
        $forSum = $forSum + $y
    }
}
if $forSum != 10 || (try? for $x in 5 { 1 }) != null {
    echo "FAILED: nested for loops"
    $failed = $failed + 1
}
let $done = do {
    let $x = 3
    $x * 2
}
if $done != 6 || (do { shell -c "echo a" }) != "a" || (echo do for in) != "do for in" {
    echo "FAILED: do"
    $failed = $failed + 1
}


# Too many levels are an error and don't crash the shell. We can not look at the
# error message of another shell yet. The expressions are too long for an argument of
# an external command (max 1024 characters). So we pass them in a file
var $chain = "1"
$i = 0
while $i < 11 {
    $chain = "$chain+$chain"
    $i = $i + 1
}
var $paras = "("
$i = 0
while $i < 10 {
    $paras = "$paras$paras"
    $i = $i + 1
}
var $words = " a"
$i = 0
while $i < 11 {
    $words = "$words$words"
    $i = $i + 1
}
echo "The next lines should be: Nested too deeply (2x), Stack overflow, foo: Unknown command, type: Type mismatch, Missing space between command name and '(', Text needs quotes and a command needs parentheses here (2x), load: expected a string instead of an array, load: expected a string instead of a dictionary"
save $chain to $file
try? shell $file
save $paras to $file
try? shell $file
save "echo$words" to $file
try? shell $file
try? shell -c foo
try? shell -c 'let $x = null; type $x'
try? shell -c 'echo(1)'
try? shell -c 'echo [foo]'
try? shell -c '{ echo a }'
try? shell -c 'load [1]'
try? shell -c 'load {}'


# Functions. They may be called before their declaration
var $counter = 0
if (addTwo 1 2) != 3 || (addTwo 007 -5) != 2 || (try? addTwo 1 "2") != null || (try? addTwo 1 2 3) != null {
    echo "FAILED: function with positional parameters"
    $failed = $failed + 1
}
if (describe --to 5 -n 7 foo) != "foo 5 7 false" || (describe 007 --to=6 -n=1 --verbose) != "007 6 1 true" || (describe true --no-verbose -n 1 --to 2) != "true 2 1 false" {
    echo "FAILED: function with named parameters"
    $failed = $failed + 1
}
if (try { addTwo 1 } catch { "$command: $message" }) != "addTwo: expected a value for the parameter '\$b'" || (try { describe -n 1 foo } catch { $message }) != "expected the option '--to'" {
    echo "FAILED: missing argument"
    $failed = $failed + 1
}
if (sumOf [1, 2, 3]) != 6 || (nameOf {"name": "foo"}) != "foo" || (try? sumOf 1) != null || (try? nameOf []) != null || (negate true) || (try? negate 1) != null {
    echo "FAILED: types of parameters"
    $failed = $failed + 1
}
if (dry-run --dry-run) != true || (dry-run) != false || (dry-run --no-dry-run) != false {
    echo "FAILED: names with a dash"
    $failed = $failed + 1
}
if (factorial 5) != 120 || (firstBig [1, 20, 30]) != 20 || (firstBig [1]) != null || (nothing) != null || (empty) != null {
    echo "FAILED: result of a function"
    $failed = $failed + 1
}
echo "The next line should be: one"
if (oneTwo) != "two" || (external) != "out" {
    echo "FAILED: output of a function"
    $failed = $failed + 1
}
do {
    let $callerLocal = 1
    if (try { readLocal } catch { $message }) != "Undefined variable" {
        echo "FAILED: function sees a variable of its caller"
        $failed = $failed + 1
    }
}
countUp
countUp
if (try { badCountUp } catch { $message }) != "A function has to use '\$script:' or '\$global:' to change an outer variable" || $counter != 2 || (readCounter) != 2 {
    echo "FAILED: function and script variables"
    $failed = $failed + 1
}
if (for $x in [1, 2] { try { badBreak; $x } catch { $message } }) != "Not inside a loop body" {
    echo "FAILED: break leaves a function"
    $failed = $failed + 1
}
if (try { failing } catch { $command }) != "load" || (try? { badParameter 1; 5 }) != null {
    echo "FAILED: exception in a function"
    $failed = $failed + 1
}
if (withDefaults) != "10 10 a false" || (withDefaults 1) != "1 1 a false" || (withDefaults 1 --text b 2 --verbose) != "1 2 b true" || (loud) != true || (loud --no-loud) != false {
    echo "FAILED: default values"
    $failed = $failed + 1
}
if (try { badDefault } catch { "$command: $message" }) != "badDefault: parameter '\$n': the default value has the wrong type" || (badDefault 5) != 5 {
    echo "FAILED: default value with the wrong type"
    $failed = $failed + 1
}
if (collect 1) != "1 []" || (collect 1 a 007 -x) != "1 [\"a\", \"007\", \"-x\"]" || (collect 1 ["a", "b"] c) != "1 [\"a\", \"b\", \"c\"]" || (collect 1 -- -x) != "1 [\"-x\"]" {
    echo "FAILED: remaining arguments"
    $failed = $failed + 1
}
if (sumAll 1 2 007) != 10 || (sumAll) != 0 || (try? sumAll 1 a) != null || (try? collect 1 [["a"]]) != null || (countArrays [1] [2, 3]) != 2 {
    echo "FAILED: types of the remaining arguments"
    $failed = $failed + 1
}
if (try { check -1 } catch { "$command $status: $message" }) != "check 1: -1 is negative" || (check 1) != "ok" || (try { throw "a" } catch { "$command $message" }) != "null a" {
    echo "FAILED: throw"
    $failed = $failed + 1
}
if (try? { throw "a" }) != null || (try { throw 5 } catch { $message }) != "Type mismatch" || (try { try { check -1 } catch { throw "again" } } catch { $message }) != "again" {
    echo "FAILED: throw inside of a try"
    $failed = $failed + 1
}

fun withDefaults($a: Int = 5 + 5, $b: Int = $a, text $text: String = "a", verbose $isVerbose: Bool) {
    "$a $b $text $isVerbose"
}
fun loud(loud $isLoud: Bool = true) { $isLoud }
fun badDefault($n: Int = (echo a)) { $n }
fun collect($n: Int, $strs: String...) { "$n $strs" }
fun countArrays($arrays: Array...) { count $arrays }

fun sumAll($values: Int...) {
    sumOf $values
}

fun check($n: Int) {
    if $n < 0 {
        throw "$n is negative"
    }
    "ok"
}


fun addTwo($a: Int, $b: Int) {
    $a + $b
}

fun describe(
    to $size: Int,
    n $n: Int,
    verbose $isVerbose: Bool,       # false by default
    $name: String,
) {
    "$name $size $n $isVerbose"
}

fun sumOf($values: Array) {
    var $sum = 0

    for $x in $values {
        $sum = $sum + $x
    }
    $sum
}

fun nameOf($dict: Dictionary) { $dict["name"] }
fun negate($flag: Bool) { !$flag }
fun dry-run(dry-run $isDry: Bool) { $isDry }
fun nothing() { return }
fun empty() {}

fun factorial($n: Int) {
    if $n <= 1 {
        return 1
    }
    $n * (factorial ($n - 1))
}

fun firstBig($values: Array) {
    for $x in $values {
        if $x > 10 {
            return $x
        }
    }
    null
}

fun oneTwo() {
    echo one
    echo two
}

fun external() { shell -c "echo out" }
fun readLocal() { $callerLocal }
fun countUp() { $script:counter = $script:counter + 1 }
fun badCountUp() { $counter = 10 }
fun readCounter() { $counter }
fun badBreak() { break }
fun failing() { load $noFile }
fun badParameter($x: Int) { $x = 2 }

echo "The next lines should be: Nested too deeply, cd: There is a builtin command with this name, f: Function redefinition, A function can not be declared inside of a block, A parameter needs a type, Unknown type, Not inside a function, A required parameter can not follow an optional one, The parameter with the remaining arguments has to be the last one, Type mismatch, line 2: f: oops"
try? shell -c 'fun f() { f }; f'
try? shell -c 'fun cd() { }'
try? shell -c 'fun f() { }; fun f() { }'
try? shell -c 'if true { fun f() { } }'
try? shell -c 'fun f($a) { }'
try? shell -c 'fun f($a: Foo) { }'
try? shell -c 'return 1'
try? shell -c 'fun f($a: Int = 1, $b: Int) { }'
try? shell -c 'fun f($a: Int..., $b: Int) { }'
try? shell -c 'fun f($a: Int = "a") { }'
try? shell -c "f\nfun f() { throw 'oops' }"
echo "The next lines should be the help page of the function 'f' with the options --help, --to and --by"
shell -c 'fun f(to $x: Int, by $z: Int = 1, $y: String...) { }; f --help'


# Redirection
let $in = "/tmp/shell_tests_in.tmp"
let $out = "/tmp/shell_tests_out.tmp"
let $noDir = "/tmp/does_not_exist/file"
echo hello > $out
echo world>>$out
if (load $out) != "hello\nworld\n" {
    echo "FAILED: output of a builtin command"
    $failed = $failed + 1
}
shell -c "echo a" > $out
shell -c "echo b" >> $out
echo c >> $out
if (load $out) != "a\nb\nc\n" {
    echo "FAILED: output of an external command"
    $failed = $failed + 1
}
save "x\ny" to $in
load $in > $out
if (load $out) != "x\ny\n" {
    echo "FAILED: value of a command"
    $failed = $failed + 1
}
load $out > $in
if (load $in) != "x\ny\n" || (echo a > $out) != null || (load $out) != "a\n" {
    echo "FAILED: value of a redirected command"
    $failed = $failed + 1
}
do {
    echo a
    shell -c "echo b"
    echo c
    echo d > $in
    let $captured = (echo e)
    5 + 1
} > $out
if (load $out) != "a\nb\nc\n6\n" || (load $in) != "d\n" {
    echo "FAILED: redirected block"
    $failed = $failed + 1
}
redirected > $out
if (load $out) != "one\ntwo\n3\n" {
    echo "FAILED: redirected function"
    $failed = $failed + 1
}
try? shell -c "echo out; load $noDir" > $out err> $in
if (load $out) != "out\n" || (load $in) == "" {
    echo "FAILED: error output"
    $failed = $failed + 1
}
let $errValue = (shell -c "echo out" err> $out)
if $errValue != "out" || (load $out) != "" {
    echo "FAILED: value of a command with redirected error output"
    $failed = $failed + 1
}
try? shell -c "echo out; load $noDir" all> $out
let $all = (load $out)
echo more all>> $out
if (load $out) != "$all\(echo more)\n" || $all == "out\n" {
    echo "FAILED: output and error output"
    $failed = $failed + 1
}
save "typed\n" to $in
shell -c "save (input \"\") to $file" < $in > $out
if (load $file) != "typed" {
    echo "FAILED: input"
    $failed = $failed + 1
}
if (try { echo a > $noDir } catch { "$command $status" }) != "null 1" || (try? echo a > (null)) != null || (try? echo a > [1]) != null {
    echo "FAILED: file that can not be opened"
    $failed = $failed + 1
}
echo a > "/tmp/"shell_tests"_out".tmp
if (load $out) != "a\n" || (echo "a > b" 'c' err all "err>" 1 >= 2) != "a > b c err all err> 1 >= 2" || !((count [1, 2]) > 1) {
    echo "FAILED: path of a redirection and text"
    $failed = $failed + 1
}
if (do { 5 }) > 3 {} else {
    echo "FAILED: comparison with a block"
    $failed = $failed + 1
}
if (try { do { echo a; throw "x" } > $out } catch { $message }) != "x" || (load $out) != "a\n" || (echo back) != "back" {
    echo "FAILED: exception in a redirected block"
    $failed = $failed + 1
}

fun redirected() {
    echo one
    shell -c "echo two"
    3
}

echo "The next lines should be: Put the command in parentheses to compare or redirect its output here (2x), A redirection has to follow the last argument, Input or output is redirected more than once (2x), Syntax error (3x), /tmp/does_not_exist/file: ..."
try? shell -c 'if count [1] > 0 { }'
try? shell -c 'if count [1] >= 0 { }'
try? shell -c 'echo > /tmp/a b'
try? shell -c 'echo > /tmp/a > /tmp/b'
try? shell -c 'echo err> /tmp/a all> /tmp/b'
try? shell -c 'echo >'
try? shell -c 'echo >>= a'
try? shell -c 'echo > > a'
try? shell -c "echo > $noDir"

# Pipes
let $big = (shell -c 'var $k = 0; while $k < 500 { echo 0123456789; $k = $k + 1 }')
if (echo hello | type) != "hello" || (shell -c "echo a; echo b" | type) != "a\nb" || ([1, "x"] | type) != "1\nx" || (null | type) != "" || (1 + 2 | type) != "3" || (echo -n x | type --raw) != "x" || ("x\n\n" | type --raw) != "x\n" {
    echo "FAILED: input of an external command"
    $failed = $failed + 1
}
if ($big | type | type) != $big || (shell -c "echo a" | type | type | type) != "a" || ($big | passOn | type) != $big || ($big | type | passOn | readAll) != $big {
    echo "FAILED: long pipe"
    $failed = $failed + 1
}
if echo a | inputIs a && !(echo a | inputIs b) && (shell -c "echo b" | inputIs b || false) {} else {
    echo "FAILED: precedence of a pipe"
    $failed = $failed + 1
}
if (readAll) != null || (echo a | readTwice) != "aa" || ([1, 2] | readAll) != [1, 2] || (try { echo a | readAgain } catch { $message }) != "The input has already been read" {
    echo "FAILED: variable with the input"
    $failed = $failed + 1
}
if (try { shell -c "echo a; exit 3" | type } catch { "$command $status" }) != "shell 3" || (try { echo a | shell -c "exit 4" } catch { "$command $status" }) != "shell 4" || (try { shell -c "exit 5" | readAll } catch { $status }) != 5 || (try { shell -c "exit 6" | tryRead } catch { $status }) != "caught" {
    echo "FAILED: failure in a pipe"
    $failed = $failed + 1
}
if (try { echo a | pwd } catch { "$command: $message" }) != "pwd: does not read the input of the pipe" || (try? echo a | redirected) != null || (try? shell -c "echo a" | doesNotExist) != null {
    echo "FAILED: command that does not read its input"
    $failed = $failed + 1
}
save $big to $file
if (type $file | ignoreInput) != "done" || (type $file | type | ignoreInput) != "done" {
    echo "FAILED: input that is not read to the end"
    $failed = $failed + 1
}
echo a | type > $out
if (load $out) != "a\n" || (echo b | passOn > $out) != null || (load $out) != "b\n" {
    echo "FAILED: redirected pipe"
    $failed = $failed + 1
}

# Lazy builtins
if (lines "a\nb\n") != ["a", "b"] || (lines "a\n\nb") != ["a", "", "b"] || (lines "") != [] || (lines "\n") != [""] || (shell -c "echo a; echo b" | lines) != ["a", "b"] || (json [1, "x"] | lines) != ["[1, \"x\"]"] {
    echo "FAILED: lines"
    $failed = $failed + 1
}
if (first 2 [1, 2, 3]) != [1, 2] || (first 5 [1]) != [1] || (first 0 [1]) != [] || ([1, [2], null] | first 3) != [1, [2], null] || ($big | type | lines | first 1) != ["0123456789"] {
    echo "FAILED: first"
    $failed = $failed + 1
}
if ($big | lines | count) != 500 || (type $file | lines | count) != 500 || ([1, 2] | count) != 2 || ({"a": 1} | count) != 1 {
    echo "FAILED: count with a pipe"
    $failed = $failed + 1
}
save "a\nb\n\n" to $in
load $in | save to $out
if (load $out) != "a\nb\n\n" || (load $in | readAll) != "a\nb\n\n" || (load $in | lines) != ["a", "b", ""] || (load $in | type --raw) != "a\nb\n" {
    echo "FAILED: load with a pipe"
    $failed = $failed + 1
}
[1, "x"] | save to $out
echo b | save --append to $out
if (load $out) != "1\nx\nb\n" || (try? echo a | save b to $out) != null || (try? echo a | save b $out) != null || (try? load $out | save to $out) != null || (try? load $out | type > $out) != null || (load $out) != "1\nx\nb\n" {
    echo "FAILED: save with a pipe"
    $failed = $failed + 1
}
var $lineCount = 0
var $lastLine = null
for $line in (load $file | lines) {
    $lineCount = $lineCount + 1
    if $lineCount == 3 { break }
}
for $line in (shell -c "echo a; echo b" | lines) {
    $lastLine = (echo $line | type)
}
if $lineCount != 3 || $lastLine != "b" || (load $in | linesOf) != "ab" || (for $x in ([1, 2, 3] | first 2) { $x }) != 2 {
    echo "FAILED: for loop with a pipe"
    $failed = $failed + 1
}
if (try { shell -c "echo a; exit 3" | lines | count } catch { $status }) != 3 || (try { for $x in (shell -c "echo a; exit 4" | lines) { $x } } catch { $status }) != 4 || (try { load /tmp/does_not_exist | lines | count } catch { $command }) != "load" {
    echo "FAILED: failure in front of a lazy command"
    $failed = $failed + 1
}
if (try? echo a | count) != null || (try? lines [1]) != null || (try? lines) != null || (try? count) != null || (try? first 1 "a") != null || (try? first -1 [1]) != null || (try? [1] | first 1 [2]) != null || (try? for $x in (echo a) { $x }) != null {
    echo "FAILED: wrong input of a lazy command"
    $failed = $failed + 1
}

fun readAll() { $input }
fun linesOf() { var $all = ""; for $x in ($input | lines) { $all = "$all$x" }; $all }
fun readTwice() { let $first = $input; "$first$input" }
fun readAgain() { let $text = ($input | type); $input | type }
fun tryRead() { try { $input } catch { "caught" } }
fun passOn() { $input | type }
fun inputIs($text: String) { $input == $text }
fun ignoreInput() { if false { $input }; "done" }

echo "The next lines should be: Only the last command in a pipe can redirect its output and only the first one its input (2x), '\$input' is always the input of a pipe (2x), Syntax error"
try? shell -c 'echo a > /tmp/a | type'
try? shell -c 'echo a | type < /tmp/a'
try? shell -c 'let $input = 1'
try? shell -c 'fun f($input: Int) { }'
try? shell -c 'echo a | 5'

# Background commands
delete $in
do {
    do { while !(exists $in) { wait 20ms }; save "a" to $out }&
    save "x" to $in
}
if (load $out) != "a" {
    echo "FAILED: scope waits for a background command"
    $failed = $failed + 1
}
var $bg = 1
do {
    do { wait 100ms; echo $bg > $out }&
    $bg = 2
}
if (load $out) != "1\n" || (bgFunction) != 7 || (load $out) != "f\n" || (do { wait 1ms&; 6 }) != 6 {
    echo "FAILED: variables of a background command"
    $failed = $failed + 1
}
if (try { do { do { $bg = 5 }& } } catch { $message }) != "A background command can not change an outer variable" || $bg != 2 || (try { do { do { var $bg = 5; $bg = 6 }& }; "ok" } catch { $message }) != "ok" {
    echo "FAILED: change of an outer variable in the background"
    $failed = $failed + 1
}
if (try { do { do { wait 60 }&; shell -c "wait 60"&; do { wait 50ms; throw "oops" }& } } catch { $message }) != "oops" || (try { do { shell -c "exit 3"& } } catch { $status }) != 3 || (try { do { try? shell -c "exit 3"& }; "ok" } catch { $status }) != "ok" {
    echo "FAILED: failure of a background command"
    $failed = $failed + 1
}
if (for $x in [1] { do { shell -c "wait 60"&; wait 60&; break 5 } }) != 5 || (bgReturn) != 8 || (try { do { do { do { wait 60 }&; shell -c "wait 60" }&; throw "stop" } } catch { $message }) != "stop" {
    echo "FAILED: stopping background commands"
    $failed = $failed + 1
}
for $x in [1, 2, 3, 4, 5] {
    wait 10ms&; wait 10ms&; wait 10ms&; wait 10ms&
}
do { echo a&; shell -c "echo b"&; shell -c "echo a" | type& } > $out
if (load $out | lines | count) != 3 {
    echo "FAILED: redirected block with background commands"
    $failed = $failed + 1
}
let $cwd = (pwd)
do {
    do { wait 200ms; echo (pwd) > $out; shell -c "echo (pwd)" >> $out }&
    pushcd /tmp
}
popcd
if (load $out) != "$cwd\n$cwd\n" || (try { do { cd /tmp& } } catch { $message }) != "can not change the directory in the background" || (pwd) != $cwd {
    echo "FAILED: directory of a background command"
    $failed = $failed + 1
}
if (try { do { exit 1& } } catch { $message }) != "not possible in the background" || (try { echo a | bgInput } catch { $message }) != "A background command can not use the '\$input' of the function that has started it" || (try { do { type& }; "ok" } catch { $message }) != "ok" {
    echo "FAILED: input of a background command"
    $failed = $failed + 1
}
if (try { job wait } catch { $message }) != "only works at the prompt" || (try { do { job list& } } catch { $message }) != "not possible in the background" {
    echo "FAILED: job in a script"
    $failed = $failed + 1
}

fun bgFunction() { bgSave f&; 7 }
fun bgSave($text: String) { wait 50ms; echo $text > $out }
fun bgReturn() { shell -c "wait 60"&; return 8 }
fun bgInput() { do { $input }& }

echo "The next lines should be: Only a command, a pipe or a block can run in the background (3x), Syntax error"
try? shell -c 'let $x = 1&'
try? shell -c 'while true { break& }'
try? shell -c '&'
try? shell -c 'echo a& | type'


delete $in $out


# Globbing
let $globDir = "/tmp/shell_tests.dir"
makedir --parents "$globDir/sub/deep" "$globDir/.git"
for $name in ["a.c", "b.c", "b.h", "B.c", "-x.c", ".hidden.c", "sp ace.c", "ü.c", "a1", "x[1]", "sub/c.c", "sub/deep/d.c", ".git/e.c"] {
    save "a" to "$globDir/$name"
}
pushcd $globDir
if (glob "*.c") != ["./-x.c", "B.c", "a.c", "b.c", "sp ace.c", "ü.c"] || (glob *.h) != ["b.h"] || (glob "?.c") != ["B.c", "a.c", "b.c", "ü.c"] || (glob "*a*c*") != ["a.c", "sp ace.c"] || (glob "*.none") != [] {
    echo "FAILED: glob with * and ?"
    $failed = $failed + 1
}
if (glob '[ab].[ch]') != ["a.c", "b.c", "b.h"] || (glob '[a-b].c') != ["a.c", "b.c"] || (glob '[!a-z]*.c') != ["./-x.c", "B.c", "ü.c"] || (glob '[^a-z]*.c') != ["./-x.c", "B.c", "ü.c"] || (glob '[ü-]*.c') != ["./-x.c", "ü.c"] {
    echo "FAILED: glob with a set"
    $failed = $failed + 1
}
if (glob '[[:upper:][:digit:]]*') != ["B.c"] || (glob 'a[[:digit:]]') != ["a1"] || (glob '[![:alnum:]]*.c') != ["./-x.c", "ü.c"] {
    echo "FAILED: glob with a character class"
    $failed = $failed + 1
}
if (glob 'x\[1]') != ["x[1]"] || (glob 'x[[]1[]]') != ["x[1]"] || (glob 'x[1]') != [] || (glob 'x[1') != [] || (glob '\*.c') != [] {
    echo "FAILED: glob with an escaped character"
    $failed = $failed + 1
}
if (glob ".*") != [".git", ".hidden.c"] || (glob "?hidden.c") != [] || (glob ".git/*") != [".git/e.c"] || (glob "*/e.c") != [] {
    echo "FAILED: glob with hidden files"
    $failed = $failed + 1
}
if (glob "*/*.c") != ["sub/c.c"] || (glob "*/") != ["sub/"] || (glob "./sub//*.c") != ["./sub/c.c"] || (glob "$globDir/s*/c.c") != ["$globDir/sub/c.c"] || (glob "a.c") != ["a.c"] || (glob "none" "a.c/*" "none/*") != [] {
    echo "FAILED: glob with a path"
    $failed = $failed + 1
}
if (glob "**/*.c") != ["./-x.c", "B.c", "a.c", "b.c", "sp ace.c", "sub/c.c", "sub/deep/d.c", "ü.c"] || (glob "sub/**") != ["sub/c.c", "sub/deep", "sub/deep/d.c"] || (glob "**/") != ["sub/", "sub/deep/"] || (glob "**/**/d.c") != ["sub/deep/d.c"] || (glob "**/deep/*") != ["sub/deep/d.c"] {
    echo "FAILED: glob with **"
    $failed = $failed + 1
}
var $names = ""
for $f in glob "*.h" "a?c" {
    $names = "$names$f,"
}
do { do { wait 50ms; glob "*.h" > $file }&; pushcd /tmp }
popcd
if $names != "b.h,a.c," || (load $file) != "[\"b.h\"]\n" || (try { glob } catch { "$command: $message" }) != "glob: expected a pattern" {
    echo "FAILED: glob in a loop and in the background"
    $failed = $failed + 1
}
let $star = "*"
if (echo *.h) != "b.h" || (echo x *.c y) != "x ./-x.c B.c a.c b.c sp ace.c ü.c y" || (echo ?.h ./[ab].h a[0-9]) != "b.h ./b.h a1" || (echo $globDir/sub/*.c "$globDir"/s*/c.c) != "$globDir/sub/c.c $globDir/sub/c.c" || (echo **/d.c) != "sub/deep/d.c" {
    echo "FAILED: patterns as arguments"
    $failed = $failed + 1
}
if (echo "sp "*.c a["0"-9]) != "sp ace.c a1" || (echo "*".c \*.c '?' $star.c 2 \* 3 a\?) != "*.c *.c ? *.c 2 * 3 a?" || (echo x\[1] x[[]1]) != "x[1] x[1]" || (try? echo a[0"-"9]) != null {
    echo "FAILED: quoted patterns"
    $failed = $failed + 1
}
if (type *.h) != "a" || (load b.h*) != "a" || (collect 1 *.h -x *.h) != "1 [\"b.h\", \"-x\", \"b.h\"]" || (shell -c "echo *.h") != "b.h" || (for $f in [1] { echo *.h }) != "b.h" {
    echo "FAILED: patterns for different kinds of commands"
    $failed = $failed + 1
}
if (try { echo *.none } catch { "$status $message" }) != "1 *.none: No file matches. Use quotes if this is not a pattern" || (try? echo what?) != null || (try { echo a > *.h } catch { $message }) != "*.h: The path of a redirection can not be a pattern" || (load b.h) != "a" {
    echo "FAILED: pattern errors"
    $failed = $failed + 1
}
echo b > x\[1]
echo c > a[
if (load "x[1]") != "b\n" || (load a[) != "c\n" {
    echo "FAILED: redirection to a file with brackets in its name"
    $failed = $failed + 1
}
delete a[
if (glob $star.c) != [] || (glob "*"*.c) != [] || (glob \*) != [] || (glob $star".h") != ["b.h"] || (count (glob $star)) != 10 || (glob $globDir/*.h) != ["$globDir/b.h"] {
    echo "FAILED: glob with quoted parts"
    $failed = $failed + 1
}
pushcd su*
do { do { echo *.c > $file }& }
if (pwd) != "$globDir/sub" || (load $file) != "c.c\n" {
    echo "FAILED: pattern for a directory and in the background"
    $failed = $failed + 1
}
popcd

makedir dst1 dst2
copy *.h a?c dst1
copy a[0-9] dst1
if (glob dst1/*) != ["dst1/a.c", "dst1/a1", "dst1/b.h"] || (load dst1/b.h) != "a" {
    echo "FAILED: copy with more than one source"
    $failed = $failed + 1
}
rename dst1/* dst2
rename dst2/a1 dst1
if (glob dst1/*) != ["dst1/a1"] || (glob dst2/*) != ["dst2/a.c", "dst2/b.h"] {
    echo "FAILED: rename with more than one source"
    $failed = $failed + 1
}
if (list dst1 dst2 | lines | count) != 3 || (list *.h a.c dst2 | lines | count) != 4 {
    echo "FAILED: list with more than one path"
    $failed = $failed + 1
}
echo "The next lines should be: copy: none: No such file or directory, copy: a1: Not a directory, copy: dst2/a.c: more than one source has this name, copy: a.c: source and destination are the same file, copy: sub: Is a directory, copy: expected a path to the destination, rename: dst2/a.c: more than one source has this name"
try? copy a.c b.c none
try? copy a.c b.c a1
try? copy a.c dst2/a.c dst1
try? copy a.c .
try? copy sub a.c dst1
try? copy a.c
try? rename a.c dst2/a.c dst1
if (load a.c) != "a" || (load a1) != "a" || (glob dst1/*) != ["dst1/a.c", "dst1/a1"] {
    echo "FAILED: copy and rename with a wrong destination"
    $failed = $failed + 1
}
delete dst1/* dst2/* dst1 dst2
popcd
delete "$globDir/a.c" "$globDir/b.c" "$globDir/b.h" "$globDir/B.c" "$globDir/-x.c" "$globDir/.hidden.c" "$globDir/sp ace.c" "$globDir/ü.c" "$globDir/a1" "$globDir/x[1]"
delete "$globDir/sub/deep/d.c" "$globDir/sub/deep" "$globDir/sub/c.c" "$globDir/sub" "$globDir/.git/e.c" "$globDir/.git" $globDir


delete $file

if $failed > 0 {
    echo "$failed shell tests failed"
    exit 1
}
echo "All shell tests passed"

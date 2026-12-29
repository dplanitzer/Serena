# Operators

The Serena shell supports a number of mathematical and logical operators. The following table lists the supported infix operators:

| Operator | Description |
|----------|-------------|
| +        | Addition, string concatenation |
| -        | Subtraction |
| *        | Multiplication |
| /        | Division |
| %        | Modulo |
| ==       | Equals |
| !=       | Not equals |
| <        | Less than |
| <=       | Less than or equals |
| >        | Greater than |
| >=       | Greater than or equals |
| &#124;&#124; | Logical or |
| &&       | Logical and |
| &#124;   | Pipeline connector |
| =        | Assignment |

Behind a command, `<` and `>` are [redirections](Redirection.md) and not comparisons.

The operators `==` and `!=` accept `null` on either side, no matter what the type of the other side is. `null` is only equal to itself. Two arrays are equal if they have the same elements in the same order. Two dictionaries are equal if they have the same keys and values, no matter in which order. The operator `+` joins two arrays. All other operators require that both sides have the same type, and they do not support `null`.


The following prefix operators are supported:

| Operator | Description |
|----------|-------------|
| +        | Positive number |
| -        | Negative number |
| !        | Logical not |


The following table lists each operator in descending order of precedence.

| Precedence | Operator |
|----------|-------------|
| 0        | !, + (prefix), - (prefix) |
| 1        | *, /, % |
| 2        | +, - |
| 3        | ==, !=, <, <=, >, >= |
| 4        | &#124; |
| 5        | && |
| 6        | &#124;&#124; |
| 7        | = |

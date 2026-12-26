# cb
This is a very small C interpreter, based on c4. C4
is a bit famous C interpreter written in *only 4
C functions*, which can compile itself.

I've decided to expand C4 a bit, now it has
11 (0xb) functions.

# New features in CB
CB implements the following
features which were absent in C4:

* local variables defined anywhere
* initialization of local variables (`int n = 2`)
* `break` statement
* `switch` statement with `case` labels
* `NULL` constant (as a keyword)
* constant expressions and constant folding

# Improvements in bytecode
...

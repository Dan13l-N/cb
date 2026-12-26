# cb
This is a very small C interpreter, based on c4. C4
is a bit famous C interpreter written by Robert Swierczek, in *only 4
C functions*, which can compile itself:

https://github.com/rswier/c4

It's safe to say Robert is a much greater programmer than me.

Nevertheless, I've decided to expand his codd a bit, and ended up with a C interpreter with
11 (0xb) functions.

## New features in CB
CB implements the following
features which were absent in C4:

* local variables defined anywhere
* initialization of local variables (`int n = 2`)
* `break` statement
* `switch` statement with `case` labels
* `NULL` constant (as a keyword)
* `__LINE__` macro (as a keyword)
* constant expressions and constant folding
* rudimentary support for C-style comments (`/* ... */`)
* more compile-time errors (division by 0, etc.)
* support for both 32 and 64-bit platforms

Of course, this comes with a cost -- C4 was a bit over 500 lines of (quite dense) C code, while CB is about 1000 (a bit more readable) lines.

## Improvements in bytecode
...

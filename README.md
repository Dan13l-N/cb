# CB - a small C interpreter
This is a very small C interpreter, based on C4.

C4 is a bit famous C interpreter written by Robert Swierczek, in *only 4 C functions*, which can compile and run itself:

https://github.com/rswier/c4

It's safe to say Robert is a much greater programmer than me. *Brawo!*

Nevertheless, I've decided to expand his code a bit, and ended up with a C interpreter with 11 (0xb) functions.

## New features in CB
CB implements the following features which were absent in C4:

* local variables defined anywhere, shadowing in inner scopes
* initialization of local variables (`int n = 2`)
* `break` statement
* `switch` statement with `case` labels
* `NULL` constant (as a keyword)
* `__LINE__` macro (as a keyword)
* constant expressions and constant folding
* rudimentary support for C-style comments (`/* ... */`)
* some code optimizations
* more compile-time errors (division by 0, etc.)
* name of the variable shown in errors related to variables
* support for standard C library functions `clock()` and `puts()`
* support for standard `CLOCKS_PER_SEC` macro (as a keyword)
* support for octal escape sequences in strings
* support for both 32 and 64-bit platforms

Of course, this comes with a cost -- C4 was a bit over 500 lines of (quite dense) C code, while CB is 999 (only a bit more readable) lines.

## What is lacking in CB
Like in C4, some standard features of C are not supported at all:
* preprocessor: all `#define`, `#ifdef`, `#include` etc. directives are completely ignored
* `for` and `do` loops are not supported
* arrays and structures are not supported
* no floating-point types
* no combined assignment operators (e.g. `+=`)
* no `typedef`
* no local `enum` declaration
* no `static` variables
* arguments in function calls aren't checked at all
* duplicate labels in `switch` and more than one `default` aren't checked
* no `continue`

## Improvements in bytecode
There are a couple of new opcodes, and one opcode removed.

### `PHI` *nn*

This opcode directly puts a value onto the stack. It replaces a very common sequence `IMM` *nn*, `PHA`.

It also enables optimization of expressions such as `expr + 3`, where `expr` is an arbitrary expression. In C4, they were compiled to the following bytecode:

```
expr
PHA
IMM 3
ADD
```
Now we don't have to push the result of `expr` to the stack, because we can push directly the right operand to the stack and do the operation; of course, it
can work only for operations that commute:
```
expr
PHI 3
ADD
```

### `ADI` *nn*, `ADC` *nn*

These new opcodes are used to translate increment and decrement operators (`++`, `--`). Previously, a lot of code was generated to increment or decrement a variable. Now it's just 2 instructions for a local variable:
```
LEA offs
ADI nn
```

### `SWI` *addr*, `CAS` *nn*, *addr*

This is a biggest change in the bytecode interpreter. The `SWI` instruction points to a `CAS` instruction, which can point to another `CAS` instruction; the bytecode interpreter goes over that linked list trying to match the value in the a register. The final `CAS` points to something else (I use `IMM` to mark the end of the list) which is then jumped to if no values match (which then corresponds to the `default` label in the `switch` statement). The `CAS` instruction is the only instruction with two arguments. It's just skipped in execution.

### `ENT` *nn*, `LEV`

Furthermore, opcode `ENT` has been removed. In C4, it adjusted the bp register and reserved room for local variables. In CB, adjustment of bp is done in `JSR`, and to adjust sp, I use the existing `ADJ` instruction with a negative offset. Consequently, I've renamed the `LEV` opcode to `RET`.

## Speed ##

These bytecode improvements have improved the speed. The greatest improvement comes from the ability to use `switch` in the bytecode interpreter, which improved the speed roughly by the factor of 4.

## How constant folding works

Constant folding is a feature beginners often ask about -- when a compiler sees `3 + 4`, why it can't *add numbers right away*? Of course compilers can do it, and do it, except the simplest ones -- such as C4. The reason is that the simplest compilers, when they reach `+`, have forgotten that left of it they had a *constant*. They simply keep track of the last thing (token) only. Even more important: they have no idea what's ahead! Imagine you see only `3 + 4 ` -- if it's followed by `* a`, where `a` is a variable, it can't be computed right away, but if it's followed by `* 2`, it can be.

My improvement, in the `expr` function, was to return what the function has produced. If it produced a single `IMM` *nn* statement, it returns `IMM`. After the compiler handles the left side, it knows if it was a constant. Then it *recursively calls itself* to handle the right side, and gets back information if that was a constant too. And only *then* it can add two constants, remove the code the right-side handling created, and update the argument of the `IMM` instruction from the left side. So `1 + 2 * 3` will be compiled to `IMM 7`.

And then it continues, because we can have `1 + 2 * 3 + 5`, which will be converted to just `IMM 12`. When it sees something on the right side that's not a constant, it stops, but everything before has been "folded", e.g. `1 + 2 + x` will be converted to `3 + x`. And when it's done, it returns.

The algorithm I have invented is probably far from optimal, uses too much variables and can be done more elegantly (AI disliked it) -- but I leave such improvements for later. Without constant folding, you can't write `case -1:` or `case C1 | C2:`. You can't set values of `enum`s to some constant expression, which I do to define `TRUE`:

```
enum { FALSE, TRUE = !FALSE };
```

## Use of AI

I've used the free version of [Claude Sonnet 5.5](https://claude.ai/) to review my code and find why it crashed once. It did found some bugs I wasn't aware of, and proposed some changes I didn't accepted (it disliked the way I implemented the `rs()` function which does the final step of constant folding), because they would just move the complexity to another location and add yet another `switch`-`case`. AI never did a really full review, it never checked my comments and so on, likely because I've used a free version. Some things it proposed, e.g. to change from printing disassembled code during parse to the final stage, I will implement in future versions.

## Further plans

My plans are to implement `float` and `double` (likely both internally as `double`), which is a considerable work (at the moment, everything is either an `int` or a `char`) and a few simpler things -- check of argument count in function calls and `for` and `continue` statements.

But to implement `for` in one pass without awkward jumps, I'll have to change jumps to relative offsets, since then I'll be able to move the "step" in the `for` loop to be after the body. This is impossible now since `JMP` contains an absolute address in code, and a step can contain jumps (e.g. if `||` or `?:` are used). The idea is to compile code as it comes, and then swap the body and the step:

| before | after reorder |
|--------|---------------|
| init | init |
| condition | condition |
| jump if not met | jump if not met |
| **step** | **body** |
| **body** | **step** |
| jump to condition | jump to condition |

Another possible improvement (suggested by AI I have used for code review, but I postponed it for now) is to output the disassembled listing (`-s` option) to the time when everything has been compiled, and all code rewrites and reorders have been done, because the way it works now crashed the program more than once (I have fixed it).

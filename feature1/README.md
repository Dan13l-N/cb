# Feature #1: Have less `ADJ`

## Better handling of local variables

The original C4 compiler had a very simple handling of local variables: *all local variables had to be declared at the start of the function*. 
It simply looped over the initial declarations which stated with `int` or `float`, assigned their slots relative to the `bp` register, kept the
count and then emitted a single `ENT` statement which adjusted the `bp` "register":

```C
while (tk == Int || tk == Char) {
  bt = (tk == Int) ? INT : CHAR;
  next();
  while (tk != ';') {
    ty = bt;
    while (tk == Mul) { next(); ty = ty + PTR; }
    if (tk != Id) { printf("%d: bad local declaration\n", line); return -1; }
    if (id[Class] == Loc) { printf("%d: duplicate local definition\n", line); return -1; }
    id[HClass] = id[Class]; id[Class] = Loc;
    id[HType]  = id[Type];  id[Type] = ty;
    id[HVal]   = id[Val];   id[Val] = ++i;
    next();
    if (tk == ',') next();
  }
  next();
}
*++e = ENT; *++e = i - loc;
```
My change was to make variable declaration basically a *statement*, with an optional initial value (which can be any expression). Whenever variables are declared, 
I emit instructions that reserve stack locations (using `ADJ`) when variables are not initialized, or push values to stack locations (`PHA` or `PHI`) when they are
initialized.

However, when the block where variables are declared is closed (i.e. `}`) I have to free these stack locations, using `ADJ`. I do it like this:

```C
if (ofloc != floc) {
  *++e = ADJ; *++e = floc - ofloc; // drop local vars
  floc = ofloc;
}
```
My `floc` is "free location", i.e. the first slot on the stack which is *not* used by a variable. The variable `ofloc` is the old value before we entered the block.

Therefore, this C code:

```C
int a = 10;
printf("%d ", a);

{
  int a = 20;
  printf("%d ", a);
}
printf("%d\n", a);
```
Will produce the following bytecode (I have removed the boring parts):

```
22:   int a = 10;
   00082 PHI  10            // here we push the initial value of the variable
23:   printf("%d ", a);
   00084 PHI  10354688
   00086 LEA  -1
   . . .
   00091 ADJ  2
24:
25:   {
26:     int a = 20;
   00093 PHI  20            // here we push the initial value of the variable
27:     printf("%d ", a);
   00095 PHI  10354692
   00097 LEA  -2
   . . .
   00102 ADJ  2
28:   }
   00104 ADJ  1
29:
30:   printf("%d ", a);
   00106 PHI  10354696
   00108 LEA  -1
   . . .
   00113 ADJ  2
31: }
   00115 RET
```

In the inner block, the stack situation is:

| address  | content        |   
|----------|----------------|
| `bp` + 1 | return address |
| `bp` + 0 | saved old `bp` |
| `bp` - 1 | outer `a`      |
| `bp` - 2 | inner `a`      |

We can see how three `LEA` instructions get addresses of different local variables and the instruction at 00104 removes the inner local 
variable by adjusting the `sp` up by 1.

There are three problems with this.

The first problem: the inner block can be a body of a loop which executes 1000 times, and every time we move the `sp` "register` down (to make room for the variable)
and up (to destroy it). It's maybe not the most efficient -- but some educational compilers, such as [lox](https://github.com/munificent/craftinginterpreters) by 
Robert Nystrom do exactly that. Performance is not their priority.

The second problem is that we have to be very careful to adjust `sp` whenever we jump from block to block, and it's harder than it seems. First, there's `break`
which doesn't jump to the outer block, but to out of the enclosing `while` or `switch`. So it has to remove not just local variables from its block, but maybe a
a lot more:

```C
while (some_cond)
{
  int i, j = 10;

  if (other_cond())
  {
    int k = i + j;

    if (third_cond)
    {
      int g = k / 2;
      printf("exiting, g = %d\", g);
      break;
    }
  }

  int t = j;
}
```
In this example, `break` has to remove `i`, `j`, `k` and `g`, but *not* `t`.

The third problem is that such handling makes jumps to the middle of the block very hard, because you have skipped all `ADJ` and `PHI` instructions that
made room for variables. This is why I banned creating variables in `switch` blocks (you can create them in nested blocks inside the `switch` block, but not in the
`switch` block) because `switch` jumps to the middle of its block, to the corresponding `case`. I mean, it *could* be done, you could calculate how much stack
must be adjusted for each `case`, but it's a lot of work. This also makes `goto` very hard to implement.

But there's a simple solution, implemented by basically all modern C compilers: reserve all the room you need for local variables immediately at the start of 
each function, just have an `ADJ` by some value. And then initializations will be basically normal writes. This will make initialization by constants a bit
less efficient (instead of just `PHI` *val*, we'll have `IMM` *val*, `SLI` *offs*) but we won't have to emit `ADJ` at the end of each block, so these things will
even up.

The best thing is that our interpreter will be simpler and shorter.

## How to implement it

We'll simply emit `ADJ 0` at the start of each function and store the location of that `0` (in a global pointer). Every time we create a variable, we also
check compiler variable `floc`. The expression `floc - loc` is the number of slot below `bp`.

The variable name `loc` is misleading. Actually, this is the difference between the variable number, including function arguments, and the `bp`.

Then we can get rid of all ADJ's at the end of blocks!

With this, we're down to 987 lines, and when compiled, down to 8417 instructions.

## Adjusting stack after each external call

After each external function call -- i.e. `read()`, `printf()`, or functions I've added, like `clock()`, there's an `ADJ` instruction (unless the function
had no arguments) that discards the arguments from the stack. Just look how each `printf` looks compiled:

Actually, C4 bytecode interpreter *expects* that `ADJ` in a bit ugly hack. Look how `PRTF` is interpreted:

```C
case PRTF: t = sp + pc[1]; a = printf((char*)t[-1], t[-2], t[-3], t[-4], t[-5], t[-6]); break;
```
What is that `pc[1]`? That's reading the argument of the *following* `ADJ`, so it's getting the number of arguments to `PRTF` so that we could pass them to the C library `printf()` in the reverse order (as it expects it)!

But *why* we have that adjustment at all? I mean, `close()` has always one argument (and I have implemented checking that in calls, the original C4 made no
check). Why can't the implementation of each call adjust `sp`? Of course it can. This means one instruction less in each library call!

But it leaves a problem with `printf()`. For it, we don't know the number of arguments! Fortunately, we can have that stack adjustment as an *argument* of each `PRTF` instruction? And that makes the implementation of `PRNF` much less of a hack! We have to adjust three places:

* the disassembler
* code that emits function calls
* the bytecode interpreter

For example, the code that handles function calls now looks like this:

```C
switch (d[Class])
{
case Sys: *++e = d[Val]; break;
case Fun: *++e = JSR; *++e = d[Val]; break;
default: err_("bad function call", d);
}

if (d[Args] < 99 && d[Args] != t) err_("wrong number of args in a call to", d);
      
if (d[Class] == Fun) {
  if (t) { *++e = lc = ADJ; *++e = t; } // add ADJ to drop args from stack
}
else if (d[Args] == 99) { *++e = t; } // func with vararg (PRTF) has arg count as its arg
```

The `PRTF` is now interpreted much cleaner, without any reference to the instructions following it:
```C
case PRTF: t = sp + *pc; a = printf((char*)t[-1], t[-2], t[-3], t[-4], t[-5], t[-6]); sp = t; ++pc; break;
```

And after these changes, we're a bit up, to 991 lines.

## Fixing disassembler output

If you do `-s` on a source code, you'll now see something like:

```
20: void locals()
21: {
22:   int a = 10;
   00083 ADJ  -1
   00085 IMM  10
   00087 SLI  -1
23:
24:   printf("%d ", a);
   00089 PHI  18808856
   00091 LEA  -1
   00093 LI
   00094 PSH
   00095 PRTF 2
25:
26:   {
27:     int a = 20;
   00097 IMM  20
   00099 SLI  -2
```

That is, the instruction `ADJ` at the start of the function shows we move `sp` to make room for just one variable. But we have more than one variable, and hopefully, we have changed that instruction! But you can't see it, since disassembled code is printed immediately when we read the next line, before any
additional adjustments took place, before our compiler even saw there are more variables in the function.

It's time to move printing bytecode to after everything has been compiled. But how to keep information what parts of code correspond to what lines?

I have asked AI (Claude Sonnet) what my options are, and it listed some, some of them looking very complicated. I've decided not to copy the code it produced,
but to make something simpler. I will have two additional arrays:

* an array with pairs: source code position, matching line number
* and another array with start positions of lines within the source

```
```

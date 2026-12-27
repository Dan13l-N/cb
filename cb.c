// cb.c - (a subset of) C in ELEVEN functions, less than 1000 lines

// Written by Robert Swierczek
//
// char, int, and pointer types
// if, while, return, and expression statements
// just enough features to allow self-compilation and a bit more

// Additions by Daniel N:
//  - added clock(), puts(), 'break', and 'switch', NULL, /* */comments
//  - possibility to declare variables anywhere & initialize them
//  - added opcodes ADI, ADC, SWI, CAS, SLI; removed ENT

#define _CRT_SECURE_NO_WARNINGS // for MSVC
#include <stdio.h>   // printf()
#include <stdlib.h>  // malloc() 
#include <memory.h>  // memset() etc
#include <time.h>    // clock()
#include <stdint.h>  // INTPTR_MAX

#ifdef _MSC_VER
#include <io.h>      // open(), read(), close() live here on Windows
#define open _open   // MSVC prefers the underscore names (the plain ones are deprecated)
#define close _close
#define read _read
#else
#include <fcntl.h>   // ...and here on Linux/macOS
#include <unistd.h>  // (maybe you'll have to adapt this for your compiler!)
#endif

#if INTPTR_MAX == INT64_MAX // 64-bit platforms
#define int   long long // an UGLY hack that ensures pointers fit into int's
#endif

char* p, * lp, // current position in source code
* data;   // data/bss pointer

int* e, * le, *e0,  // current position in emitted code
* id,     // currently parsed identifier
* sym,    // symbol table (simple list of identifiers)
tk,       // current token
ival,     // current token value
ty,       // current expression type
loc,      // local variable offset = slots used for args + 2
floc,     // first free variable offset
line,     // current line number
src,      // print source and assembly flag
debug,    // print executed instructions
* loops,  // positions of break-jumps
* frsym,  // free symbol slot
* scope;  // current scope (start of local symbols)

// tokens and classes (operators last and in precedence order)
enum {
  // [Class] field can be one of these values:
  Num = 128 /*ival*/, Fun /*id*/, Sys /*id*/, Glo /*id*/, Loc /*id*/, Id /*id*/,

  // keywords (and a few constants): Null MUST be the last "keyword"
  Char, Else, Enum, If, Int, Return, Break, Sizeof, For, Switch, Case, Default, While, Line_, CPS, Null,
  
  // operators; Brak = [
  Assign, Cond, Lor, Lan, Or, Xor, And, Eq, Ne, 
  Lt, Gt, Le, Ge, Shl, Shr, Add, Sub, Mul, Div, Mod, Ref, Inc, Dec, Brak
};

// opcodes of the bytecode
enum {
  LEA, IMM, PHI, SLI, SAI, JMP, JSR, BZ, BNZ, SWI, ADI, ADC, ADJ, // have arg
  RET, LI, LC, SI, SC, PHA, OR, XOR, AND, // no args
  EQ, NE, LT, GT, LE, GE, SHL, SHR, ADD, SUB, MUL, DIV, MOD, 
  CAS, // TWO args :O
  OPEN, READ, CLOS, PRTF, MALC, FREE, MSET, MCMP, CLCK, PUTS, EXIT // sys; no args
};

enum { CHAR, INT, PTR }; // types

// identifier offsets (since we can't create an ident struct), Idsz is the count
enum { Tk, Hash, Name, Class, Type, Val, Args, Idsz };

enum { FALSE, TRUE = !FALSE }; // handy boolean constants

// reports an error and exits
int err_(char* text, int* show)
{
  printf("Error in line %d: %s", line, text);
  if (show) printf(" '%.*s'", show[Hash] & 63, (char*)show[Name]); // .* = len from arg
  
  puts(""); exit(-1);
}

int is_alpha(int c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_'; }

int* dis(int* ptr)
{
  printf("   %05d%5.4s", ptr - e0 + 1,
   &"LEA ,IMM ,PHI ,SLI ,SAI ,JMP ,JSR ,BZ  ,BNZ ,SWI ,ADI ,ADC ,ADJ ,RET ,LI  ,LC  ,SI  ,SC  ,"
    "PSH ,OR  ,XOR ,AND ,EQ  ,NE  ,LT  ,GT  ,LE  ,GE  ,SHL ,SHR ,ADD ,SUB ,MUL ,DIV ,MOD ,CAS ,"
    "OPEN,READ,CLOS,PRTF,MALC,FREE,MSET,MCMP,CLCK,PUTS,EXIT,"[*++ptr * 5]);

  if (*ptr <= ADJ) printf(" %d", *++ptr);
  else if (*ptr == CAS) { ++ptr; printf(" %d %d", *ptr, *(ptr + 1)); ++ptr; }
  
  puts(""); return ptr;
}

void next() // reads a token from input and stores into variable tk
{
  char* pp;

  while (tk = *p) {
    ++p;
    if (tk == '\n') {
      if (src) {
        printf("%d: %.*s", line, p - lp, lp);
        lp = p;
        while (le < e) le = dis(le); // print bytecode
      }
      ++line;
    }
    else if (tk == '#') {
      while (*p && *p != '\n') ++p; // skip #define, #include.. lines
    }
    else if (is_alpha(tk)) { // identifier, e.g. _AB, printf, x
      pp = p - 1;
      while (is_alpha(*p) || (*p >= '0' && *p <= '9')) {
        tk = tk * 147 + *p; // calc hash
        ++p;
      }
      tk = (tk << 6) + (p - pp); // low 6 bits are token length
     
      int *t = NULL;
      id = sym; // now try to find the identifier in the symbol table
       
      while (id[Tk]) {
        if (tk == id[Hash] && !memcmp((char*)id[Name], pp, p - pp)) { t = id; } // one candidate
        id = id + Idsz;
      }

      if (t) { // found in symbol table
        frsym = id; // update free symbol slot
        id = t; tk = id[Tk]; 
        return; 
      }

      id[Class] = 0; 
      id[Hash] = tk; id[Name] = (int)pp; // add to the end, provisory      
      tk = id[Tk] = Id;

      frsym = id + Idsz; // update free symbol slot
      return;
    }
    else if (tk >= '0' && tk <= '9') {
      if (ival = tk - '0') {
        while (*p >= '0' && *p <= '9') {
          ival = ival * 10 + *p - '0'; // dec constants 
          ++p;
        }
      }
      else if (*p == 'x' || *p == 'X') { // hex constants
        while ((tk = *++p) && ((tk >= '0' && tk <= '9') ||
          (tk >= 'a' && tk <= 'f') || (tk >= 'A' && tk <= 'F'))) {
          ival = ival * 16 + (tk & 15) + (tk >= 'A' ? 9 : 0);
        }
      }
      else {
        while (*p >= '0' && *p <= '7') {
          ival = ival * 8 + *p - '0'; // octal :(
          ++p;
        }
      } 
      tk = Num; return; // done
    }
    else switch (tk)
    {
    case '/':
      if (*p == '/') { // line (//...) comments
        ++p;
        while (*p && *p != '\n') ++p;
      }
      else if (*p == '*') { // C-style multi-line /* ... */ comments
        ++p;
        while (*p && !(*p == '*' && p[1] == '/')) {
          if (*p == '\n') ++line;
          ++p;
        }
        if (*p) { ++p; ++p; } // skip the closing "*/"
      }
      else { // a / b
        tk = Div; return;
      }
      break;

    case '\'': case '"':
      pp = data;
      while (*p && *p != tk) {
        if ((ival = *p++) == '\\') {
          if ((ival = *p++) == 'n') ival = '\n'; // handle \n; todo: \t, octal
        }
        if (tk == '"') *data++ = ival; // copy string to data byte by byte
      }
      ++p;
      if (tk == '"') ival = (int)pp; else tk = Num;
      return;

    case '=': if (*p == '=') { ++p; tk = Eq; }  else tk = Assign; return;
    case '+': if (*p == '+') { ++p; tk = Inc; } else tk = Add; return;
    case '-': if (*p == '-') { ++p; tk = Dec; } else tk = Sub; return;
    case '!': if (*p == '=') { ++p; tk = Ne; } /* else: leave as is */ return;
    case '<': if (*p == '=') { ++p; tk = Le; }  else if (*p == '<') { ++p; tk = Shl; } else tk = Lt; return;
    case '>': if (*p == '=') { ++p; tk = Ge; }  else if (*p == '>') { ++p; tk = Shr; } else tk = Gt; return;
    case '|': if (*p == '|') { ++p; tk = Lor; } else tk = Or; return;
    case '&': if (*p == '&') { ++p; tk = Lan; } else tk = And; return;
    case '^': tk = Xor; return;
    case '%': tk = Mod; return;
    case '*': tk = Mul; return;
    case '[': tk = Brak; return;
    case '?': tk = Cond; return;

    case '~': case ';': case '{': case '}': case '(': // keep these symbols
    case ')': case ']': case ',': case ':': return;   // as they are
    }
  }
}

void expect(int tok, char* errText) // expect an character or report an error
{
  if (tk != tok) err_(errText, NULL);
  next(); // eat the character
}

int parse_ptr(int t) // adds consecutive *'s
{
  while (tk == Mul) { next(); t = t + PTR; }
  return t;
}

void ls(int prev) // optimizes left side in binary ops
{
  next();

  if (prev == IMM) e[-1] = PHI; // convert IMM nn => PHI nn
  /*anything*/else *++e = PHA;  // push a to stack
}

// does the right side by either emitting an op or calculating the value
int rs(int l, int r, int op, int res, int comm)
{
  if (l == IMM && r == IMM) { // constant folding: calculate while compiling
    --e; --e; e[-1] = IMM; *e = res; // discard generated code
    if (le > e) le = e; // fix the disassembler
    return IMM; // propagate info we just have a constant to the caller
  }
  else if (r == IMM && comm) { // convert PHA, IMM x => PHI x
    --e; e[-1] = PHI; *e = *(e + 1); // copy arg
    if (le > e) le = e; // fix the disassembler
  }

  *++e = op; // we have to emit an opcode
  return EXIT;
}

// returns the last significant opcode:
// IMM, LC, LI, or EXIT if anything else
int expr(int lev)
{
  int t, * d, q, lc = EXIT, * oe = e, lls = 0, gls = 0;

  switch (tk) // single item or left side first
  {
  case 0: err_("unexpected end of file in expression", NULL);

  case Line_: ival = line; // fall-through :)  __LINE__
  case Num:   *++e = lc = IMM; *++e = ival; ty = INT; next(); break; // 123
  case CPS:   *++e = lc = IMM; *++e = CLOCKS_PER_SEC; ty = INT; next(); break;
  case Null:  *++e = lc = IMM; *++e = 0; ty = PTR; next(); break; // NULL

  case '"':
    *++e = lc = IMM; *++e = ival; next();
    while (tk == '"') next(); // ??
    data = (char*)((int)data + sizeof(int) & -(int)sizeof(int)); ty = PTR; // :O
    break;

  case Sizeof:
    next(); expect('(', "open paren expected in sizeof");

    ty = INT; 
    if (tk == Int) next(); else if (tk == Char) { next(); ty = CHAR; }

    ty = parse_ptr(ty); // do *'s
    expect(')', "close paren expected in sizeof");

    *++e = lc = IMM; *++e = (ty == CHAR) ? sizeof(char) : sizeof(int);
    ty = INT; break;

  case Id: // variaćble, enum, function...
    d = id; next();
    if (tk == '(') { // somefunc(
      next();
      t = 0; // arg count in call
      while (tk != ')') {
        if (expr(Assign) == IMM) { e[-1] = PHI; } // IMM x => PHI x
        else { *++e = PHA; }

        ++t;
        if (tk == ',') next(); // eat ,
      }
      next(); lc = EXIT;

      switch (d[Class])
      {
      case Sys: *++e = d[Val]; break;
      case Fun: *++e = JSR; *++e = d[Val]; break;
      default: err_("bad function call", d);
      }

      if (d[Args] < 99 && d[Args] != t) err_("wrong number of args in a call to", d);
      
      if (t) { *++e = lc = ADJ; *++e = t; } // drop args from stack
      ty = d[Type];
    }
    else if (d[Class] == Num) { // enum
      *++e = lc = IMM; *++e = d[Val]; ty = INT;
    }
    else { // local or global variable
      switch (d[Class]) 
      {
      case Loc: *++e = LEA; *++e = lls = loc - d[Val]; break;
      case Glo: *++e = IMM; *++e = gls = d[Val]; break;
      default: err_("undefined variable", d);
      }
      *++e = lc = ((ty = d[Type]) == CHAR) ? LC : LI; // load val
    }
    break;

  case '(': // cast or nested expression
    next();
    if (tk == Int || tk == Char) { // (int), (int*) etc.
      t = (tk == Int) ? INT : CHAR; next();
      t = parse_ptr(t); // count *'s
      expect(')', "bad cast");
      lc = expr(Inc);
      ty = t;
    }
    else { // just a sub-expression in (...)
      lc = expr(Assign); // the lowest precedence
      expect(')', "close paren expected");
    }
    break;

  case Mul: // *a
    next(); expr(Inc);
    if (ty < PTR) err_("bad dereference, not a pointer", NULL);
    ty = ty - PTR;
    *++e = lc = (ty == CHAR) ? LC : LI; // load from address in a
    break;

  case And: // &a
    next(); q = expr(Ref);
    if (q == LC || q == LI) --e; else err_("bad address-of", NULL);
    ty = ty + PTR;
    break;

  case '!': // !a => a == 0
    next(); lc = expr(Inc); // => value in a
    if (lc == IMM) { *e = !*e; } // IMM 1 => IMM 0
    else { *++e = PHI; *++e = 0; *++e = EQ; } // !{} => {} == 0
    ty = INT; break;

  case '~': // ~a => a ^ -1
    next(); lc = expr(Inc); // => value in a
    if (lc == IMM) { *e = ~*e; } // IMM 7 => IMM ~7
    else { *++e = PHI; *++e = -1; *++e = XOR; } // ~{} => {} ^ -1
    ty = INT; break;

  case Add: // +a => NOP
    next(); lc = expr(Inc); ty = INT; break;

  case Sub: // -3, -a
    next(); lc = expr(Inc); // => value in a
    if (lc == IMM) { *e = -*e; } // IMM 3 => IMM -3
    else { *++e = PHI; *++e = -1; *++e = MUL; } // -{} => {} * -1
    ty = INT; break;

  case Inc: case Dec: // ++a, --a
    t = (tk == Inc) ? 1 : -1; next(); // next must be after checking tk!

    switch (expr(Ref)) // variable expected
    {
    case LI: // int x; ++x
      if (ty > PTR) t = sizeof(int) * t; // int[]
      *e = ADI;  // LI => ADI nn
      break;
    case LC: // char y; ++y
      *e = ADC; // LI => ADC +/- 1
      break;
    default: err_("bad lvalue in pre-increment", NULL);
    }

    *++e = t; lc = EXIT; break;
    
  default: err_("bad expression", NULL);
  }

  while (tk >= lev) { // right side: "precedence climbing" or "Top Down Operator Precedence" method
    t = ty;
    int olc = lc;
    lc = EXIT;

    switch (tk)
    {
    case Assign: // = ...
      next();
      if (olc != LC && olc != LI) err_("bad lvalue in assignment", NULL);
      
      if ((lls || gls) && olc == LI) { 
        --e; --e; --e; if (le > e) le = e; // discard LEA nn, LI
      } 
      else *e = PHA; // convert LI to PHA
      expr(Assign); // expr right from =
      ty = t;
      if (lls && olc == LI) { *++e = SLI; *++e = lls; }
      else if (gls && olc == LI) { *++e = SAI; *++e = gls; }
      else { *++e = t == CHAR ? SC : SI; }
      lls = gls = 0;
      break;

    case Cond: // ? ... : .... (we must take care NOT to return IMM!)
      next(); *++e = BZ; d = ++e; expr(Assign); // then-expression
      expect(':', "conditional missing colon");
      *d = (int)(e + 3); // patch the first jump
      *++e = JMP; d = ++e; // jump over else-expression
      expr(Cond); // else-expression
      *d = (int)(e + 1); // patch the jump over else-expression
      break;

    case Lor: // ||
      next(); *++e = BNZ; d = ++e; expr(Lan); // the only place where BNZ is used...
      *d = (int)(e + 1); ty = INT; // patch
      break;

    case Lan: // &&
      next(); *++e = BZ; d = ++e; expr(Or);
      *d = (int)(e + 1); ty = INT; // patch
      break;

    case Or:  ls(olc); q = expr(Xor); lc = rs(olc, q, OR,  e[-2] | *e, 1); ty = INT; break;
    case Xor: ls(olc); q = expr(And); lc = rs(olc, q, XOR, e[-2] ^ *e, 1); ty = INT; break;
    case And: ls(olc); q = expr(Eq);  lc = rs(olc, q, AND, e[-2] & *e, 1); ty = INT; break;
    case Eq:  ls(olc); q = expr(Lt);  lc = rs(olc, q, EQ, e[-2] == *e, 1); ty = INT; break;
    case Ne:  ls(olc); q = expr(Lt);  lc = rs(olc, q, NE, e[-2] != *e, 1); ty = INT; break;
    case Lt:  ls(olc); q = expr(Shl); lc = rs(olc, q, LT,  e[-2] < *e, 0); ty = INT; break;
    case Gt:  ls(olc); q = expr(Shl); lc = rs(olc, q, GT,  e[-2] > *e, 0); ty = INT; break;
    case Le:  ls(olc); q = expr(Shl); lc = rs(olc, q, LE, e[-2] <= *e, 0); ty = INT; break;
    case Ge:  ls(olc); q = expr(Shl); lc = rs(olc, q, GE, e[-2] >= *e, 0); ty = INT; break;
    case Shl: ls(olc); q = expr(Add); lc = rs(olc, q, SHL, e[-2] << *e, 0); ty = INT; break;
    case Shr: ls(olc); q = expr(Add); lc = rs(olc, q, SHR, e[-2] >> *e, 0); ty = INT; break;
    case Mul: ls(olc); q = expr(Inc); lc = rs(olc, q, MUL, e[-2] * *e,  1); ty = INT; break;

    case Div:
      ls(olc); if ((q = expr(Inc)) == IMM && !*e) err_("division by 0", NULL);
      lc = rs(olc, q, DIV, *e ? e[-2] / *e : 0, 0);
      ty = INT; break;

    case Mod:
      ls(olc); if ((q = expr(Inc)) == IMM && !*e) err_("remainder by 0", NULL);
      lc = rs(olc, q, MOD, *e ? e[-2] % *e : 0, 0);
      ty = INT; break;

    case Add:
      ls(olc); q = expr(Mul);
      if ((ty = t) > PTR) { // intptr + 2 => we actually add 2*sizeof(int)
        if (q == IMM) { *e = *e * sizeof(int); } // change the generated code
        else { *++e = PHI; *++e = sizeof(int); *++e = q = MUL; }
      }
      lc = rs(olc, q, ADD, e[-2] + *e, 1);
      break;

    case Sub:
      ls(olc); q = expr(Mul);
      if (t > PTR && t == ty) { // ptr1 - ptr2 (pointer diff)
        *++e = SUB; *++e = PHA; *++e = IMM; *++e = sizeof(int); *++e = q = DIV; ty = INT;
      }
      else if ((ty = t) > PTR) { // ptr - n (pointer offset)
        if (q == IMM) { *e = *e * sizeof(int); } // change the generated code
        else { *++e = PHI; *++e = sizeof(int); *++e = MUL; }
        *++e = q = SUB;
      }
      else { // x - y (two integers)
        lc = rs(olc, q, SUB, e[-2] - *e, 0);
      }
      break;

    case Inc: case Dec: { // a++, a--
      if (olc != LC && olc != LI) err_("bad lvalue in post-increment", NULL);

      int inc = (ty > PTR) ? sizeof(int) : sizeof(char);
      if (tk == Dec) { inc = -inc; }

      *e = (ty == CHAR) ? ADC : ADI; *++e = inc; // Lx =>- ADI / ADC
      *++e = PHI; *++e = -inc; *++e = ADD;
      next();
    } break;

    case Brak:  //  [
      ls(olc); q = expr(Assign); // expr within [...]
      expect(']', "close bracket expected");

      if (t > PTR) { // int[] => multiply index by sizeof
        if (q == IMM) { *e = *e * sizeof(int); } // change the generated code
        else { *++e = PHI; *++e = sizeof(int); *++e = MUL; }
      }
      else if (t < PTR) err_("pointer type expected", NULL);

      if (q == IMM && !e) { --e; le = --e; } else *++e = ADD;
      *++e = lc = ((ty = t - PTR) == CHAR) ? LC : LI;
      lls = gls = 0; // SLI etc don't apply to lv[n]
      break;

    default: printf("Error in line %d: compiler error tk=%d\n", line, tk); exit(-1);
    }
  }

  if (lc == IMM && (oe + 2 != e || *(e - 1) != IMM)) err_("Internal error in expr()", NULL);

  return lc;
}

// marks for patching
enum { MARK_DEFL, MARK_CASE, MARK_BRK };

// the arg is a pointer to break locations to be patched
// consumes the end semicolon from thre source
// returns pointer to the first *unused* break patch loc
// swblock: bit 0 = not switch, 1.. =s witch sub-block
int* stmt(int* brk, int outvars, int swblk)
{
  int *branch;
  int subblk = swblk > 0 ? swblk + 1 : swblk; // inc depth

  switch (tk)
  {
  case Int: case Char: { // local variable
    if (swblk == 2) { // {..} just after switch
      err_("declarations not allowed in switch body", NULL);
    }
    int bt = (tk == Int) ? INT : CHAR;
    int adj = 0;
    next();
    while (tk != ';') { // <type> {*} <v1>, {*} <v2>;
      ty = parse_ptr(bt); // handle **...

      if (tk != Id) err_("bad local declaration", NULL);

      if (id[Class]) // already existing enum, global or local var
      {
        if (id >= scope) err_("duplicate local definition", id);

        frsym[Name] = id[Name]; // add new symbol
        frsym[Tk] = Id; frsym[Hash] = id[Hash]; // fill id and hash!!
        id = frsym;
        frsym = frsym + Idsz; // update free sym
      }

      int* vid = id;
      vid[Type] = ty; vid[Val] = floc;

      ++floc; next();

      if (tk == Assign) { // init value
        if (adj) { // first reserve uninitialized
          *++e = ADJ; *++e = adj; // for unitialized
          adj = 0; // reset
        }
        next();

        if (expr(Assign) == IMM) { *(e - 1) = PHI; } // IMM => PHI
        else { *++e = PHA; } // A => stack
      }
      else { --adj; } // we will adjust sp later

      vid[Class] = Loc; // definition done!
      if (tk == ',') next();
    }

    if (adj) { *++e = ADJ; *++e = adj; } // for unitialized vars
    next();
  } break;

  case If:
    next(); expect('(', "open paren expected");
    expr(Assign); // condition
    expect(')', "close paren expected");

    *++e = BZ; branch = ++e;
    brk = stmt(brk, outvars, subblk); // if-statement

    if (tk == Else) {
      *branch = (int)(e + 3);
      *++e = JMP; branch = ++e;
      next();
      brk = stmt(brk, outvars, subblk); // else-statement
    }
    *branch = (int)(e + 1);
    break;
 
  case While: {
    int* a = e + 1; // start of loop

    next(); expect('(', "open paren expected");

    if (expr(Assign) == IMM && *e) { // condition, *e = arg of IMM
      --e; --e; // discard the generated instruction
      if (le > e) le = e; // fix the disassembler
      branch = NULL; // no need for test, e.g. while (1)
    }
    else {
      *++e = BZ; branch = ++e; // branch -> address in BZ instruction
    }

    expect(')', "close paren expected");

    int* brk1 = brk ? brk : loops; // ensure there's room for breaks
    int* brk2 = stmt(brk1, floc, subblk); // while-body

    *++e = JMP; *++e = (int)a; // jump to start of loop

    // patch BZ -> after the loop
    if (branch) { *branch = (int)(e + 1); }

    while (brk2 > brk1) { // patch all breaks
      brk2--;
      *(int*)*brk2 = (int)(e + 1); // -> after the loop
    }
  } break;

  case Switch: {
    next(); expect('(', "open paren expected");
    expr(Assign);
    expect(')', "close paren expected");

    *++e = SWI; branch = ++e;

    int* brk1 = brk ? brk : loops; // ensure there's room for breaks
    int* brk2 = stmt(brk1, floc, 1); // switch-body

    int* t = brk1; 
    while (t < brk2) { // patch all breaks and cases
      int* mark = (int*)*t; ++t;

      if (*mark == MARK_BRK) {
        *mark = (int)(e + 1); // -> after the switch
      }
      else if (*mark == MARK_CASE) { // make branch point to it
        *branch = (int)(mark - 2); // prev jumps to CAS; CAS has 2 args
        branch = mark; // now we have to patch this
      }
    }

    while (brk1 < brk2) { // patch 'default', if used
      int* mark = (int*)*brk1; ++brk1;

      if (*mark == MARK_DEFL) {
        *branch = (int)(mark - 1); // last jump will jump to IMM
        branch = NULL; break; // patching complete
      }
    }

    if (branch) { // last 'case' not patched (i.e. no 'default')
      *branch = (int)(e + 1); // -> after the switch-block
      *++e = IMM; *++e = 0; // to prevent link to the enclosing case-chain!
    }
  } break;

  case Return:
    next(); if (tk != ';') expr(Assign);
    *++e = RET;
    expect(';', "semicolon expected");
    break;
  
  case For: err_("for loops not implemented yet", NULL);
 
  case Break: 
    if (!brk) err_("break outside any loop or switch", NULL);

    next();

    if (outvars != floc) {
      *++e = ADJ; *++e = floc - outvars; // discard vars
    }
    *++e = JMP; *++e = MARK_BRK; // patched later
    *brk = (int)e; ++brk; // add to the patch list

    expect(';', "semicolon expected");
    break;

  case Case:
    if (swblk != 2) err_("case outside of a switch block", NULL);

    next();

    // must be followed by a constant (IMM) expr...
    if (expr(Assign) != IMM) err_("constant expected after case", NULL);

    *(e - 1) = CAS; // convert IMM to CAS, the value is at the right place
    *++e = MARK_CASE; // add a link to be patched later
    *brk = (int)e; ++brk; // add to the patch list
    le = e - 3; // fix disassembler
    expect(':', "colon expected"); // ... followed by ':'
    break;

  case Default:
    if (swblk != 2) err_("default outside of switch block", NULL);

    next(); expect(':', "colon expected");
    
    *++e = IMM; *++e = MARK_DEFL; // IMM is a "neutral" VM op
    *brk = (int)e; ++brk; // add to the patch list
    break;
 
  case '{': { // block
    next();

    int* oscope = scope; // save scope
    int ofloc = floc;
    scope = frsym;

    while (tk != '}') { brk = stmt(brk, outvars, subblk); }

    memset(scope, 0, (frsym - scope) * sizeof(int)); // destroy all
    frsym = scope; // discard all symbols defined
    scope = oscope;

    if (ofloc != floc) {
      *++e = ADJ; *++e = floc - ofloc; // drop local vars
      floc = ofloc;
    }
    next();
  } break;

  case ';': next(); break; // empty statement
  
  default: // expression, function call...
    expr(Assign); expect(';', "semicolon expected");
  }
  return brk;
}

#if INTPTR_MAX == INT64_MAX // 64-bit platforms
#undef int // revert to standard int
#endif
int main(int argc, char** argv)
#if INTPTR_MAX == INT64_MAX // 64-bit platforms
#define int long long // again 64-bit int
#endif
{
  int ty, *sp, a, *t; // type, "registers", temp

  --argc; ++argv;
  if (argc > 0 && **argv == '-' && (*argv)[1] == 's') { src = 1; --argc; ++argv; }
  if (argc > 0 && **argv == '-' && (*argv)[1] == 'd') { debug = 1; --argc; ++argv; }
  if (argc < 1) { 
    puts("CB mini C-compiler\n\nusage: cb [-s] [-d] file ...\n\n"
         "  -s  list source and generated bytecode\n"
         "  -d  enable debug mode\n");
    return -1;
  }

  int fd = open(*argv, 0);
  if (fd < 0) { printf("Error: couldn't open '%s'\n", *argv); return -1; }

  int poolsz = 256 * 1024; // arbitrary size of various memory pools...

  if (!(sym = malloc(poolsz)) || !(le = e = malloc(poolsz)) ||
      !(data = malloc(poolsz)) || !(sp = malloc(poolsz)) ||
      !(loops = malloc(1024))) {
    err_("could not allocate work memory", NULL);
  }

  memset(sym, 0, poolsz);
  memset(e, 0, poolsz);
  memset(data, 0, poolsz); // no need to set all breaks to 0

  e0 = e; // start of bytecode

  p = "char else enum if int return break sizeof for switch case default while " // keywords
    "__LINE__ CLOCKS_PER_SEC NULL " // constants we smuggle as keywords
    " 2 open 3 read 1 close 99 printf 1 malloc 1 free 3 memset 3 memcmp 0 clock 1 puts 1 exit void main"; // std func

  // add keywords and "keywords" to symbol table
  int i = Char; while (i <= Null) { next(); id[Tk] = i++; }

  // add predefined functions to symbol table
  i = OPEN; while (i <= EXIT) { next(); ty = ival; next(); id[Class] = Sys; id[Type] = INT; id[Val] = i++; id[Args] = ty; }
  
  next(); id[Tk] = Char; // handle void type
  next(); // read 'main' from the string above

  int * idmain = id; // keep track of main, which must be the last in the above list

  // read the whole file into memory
  if (!(lp = p = malloc(poolsz))) { printf("could not malloc(%d) source area\n", poolsz); return -1; }
  if ((i = read(fd, p, poolsz - 1)) <= 0) { printf("read() returned %d\n", i); return -1; }
  p[i] = 0;
  close(fd);

  // parse global-level declarations
  line = 1; next();
  scope = sym; // global scope = start of symbol table

  while (tk) {
    int bt = INT; // basetype
    if (tk == Int) next();
    else if (tk == Char) {
      next(); bt = CHAR;
    }
    else if (tk == Enum) {
      next();
      if (tk != '{') next(); // skip enum name
      if (tk == '{') {
        next();
        i = 0; // the first value in enum is 0 by default
        while (tk != '}') {
          if (tk != Id) { 
            printf("Error in line %d: bad enum identifier %d\n", line, tk); return -1; 
          }
          next();
          int* eid = id; // remember it, since expr() changes id
          if (tk == Assign) { // val = ...
            next();
            if (expr(Assign) != IMM) err_("bad enum initializer", NULL);
            i = *e; --e; --e; // take value from the generated code, and discard the code
            if (le > e) le = e;
          }
          eid[Class] = Num; eid[Type] = INT; eid[Val] = i++;
          if (tk == ',') next();
        }
        next();
      }
    }

    while (tk != ';' && tk != '}') { // get names of variables
      ty = parse_ptr(bt); // int * a, int ** a...

      if (tk != Id) err_("bad global declaration", NULL); // var name

      if (id[Class]) err_("duplicate global definition", id);

      next();
      id[Type] = ty;

      if (tk == '(') { // function decl
        t = id;
        t[Class] = Fun; t[Val] = (int)(e + 1); // entry point
       
        scope = frsym; // new scope for args and locals
        next(); i = 0;
        while (tk != ')') { // parse arguments
          ty = INT;

          if (tk == Int) next(); // int
          else if (tk == Char) { next(); ty = CHAR; } // char

          ty = parse_ptr(ty); // handle possible **

          if (tk != Id) err_("bad parameter declaration", NULL);
          if (id[Class] == Loc) err_("duplicate parameter definition", id);

          if (id < scope) { 
            frsym[Name] = id[Name]; // add new symbol
            frsym[Hash] = id[Hash]; frsym[Tk] = Tk; // copy all fields!!
            id = frsym;
            frsym = frsym + Idsz;
          }

          id[Class] = Loc; // set other fields
          id[Type] = ty;
          id[Val] = i; // one local offset defined
          ++i; next();

          if (tk == ',') next();
        }

        t[Args] = i; // store arg count
        next(); // no forward declarations for now...
        if (tk != '{') err_("bad function definition", NULL);

        // arg "locations": <bp> <pc> i-1 i-2 ... 1  0
        // relative to bp:   0    1    2   3  ... i i+1
        floc = loc = i + 1; // variables are at loc - id[Val]
        ++floc; // the first new variable will be at floc
        next();

        while (tk != '}') stmt(NULL, 0, 0); // func body

        *++e = RET; // add return

        memset(scope, 0, (frsym - scope) * sizeof(int)); // destroy all
        frsym = scope;
        scope = sym; // restore scope to global
      }
      else {
        id[Class] = Glo;
        id[Val] = (int)data;
        data = data + sizeof(int);
      }
      if (tk == ',') next();
    }
    next();
  }

  int* pc = (int*)idmain[Val]; // start at the entry point of main()
  if (!pc) err_("main() not defined", NULL);

  if (src) { printf("Total: %d instructions\n", e - e0); return 0; }

  sp = (int*)((int)sp + poolsz); // stack starts from the top

  // function frame looks like:
  //
  // .... [lv][lv][bp][pc][ar][ar]...
  //               |
  //               bp
  //
  *--sp = EXIT; // call EXIT if main returns <--- small stub ON STACK
  *--sp = PHA; t = sp; // this comes before EXIT

  *--sp = argc; // args for main()
  *--sp = (int)argv;
  *--sp = (int)t; // saved IP (for RET)
  --sp;           // saved BP (not really used...)

  int * bp = sp, cycle = 0;  // initial BP, cycle counter

  while (TRUE) { // run the bytecode!
    i = *pc; ++cycle;

    if (debug) { printf("%d> ", cycle); dis(pc); }

    ++pc;
    switch (i) // dispatch and execute current instruction
    {
    case LEA: a = (int)(bp + *pc); ++pc; break; // local var address -> a
    case IMM: a = *pc; ++pc; break;
    case PHI: *--sp = *pc; ++pc; break; // push global address or immediate
    case SLI: *(bp + *pc) = a; ++pc; break; // a -> local int var
    case SAI: *(int*)(*pc) = a; ++pc; break; // a -> global int var
    case JMP: pc = (int*)*pc; break;    // jump
    case JSR: *--sp = (int)(pc + 1); pc = (int*)*pc; // save PC, jump to subroutine
              *--sp = (int)bp; bp = sp; break;       // save BP, adjust BP
    case BZ:  pc = a ? pc + 1 : (int*)*pc; break; // branch if zero
    case BNZ: pc = a ? (int*)*pc : pc + 1; break; // branch if not zero
    case SWI: pc = (int*)*pc; // switch: it points to CAS
              while (*pc == CAS) { // follow CAS list
                if (*++pc == a) { ++pc; ++pc; break; } // value is after CAS, if it matches...
                pc = (int*)*(pc + 1); // no match: go to the next CAS label in the list via the link
              } break;
    case ADI: t = (int*)a; a = *t + *pc; ++pc; *t = a; break;  // add to integer var
    case ADC: { char* q = (char*)a; a = (char)(*q + *pc); ++pc; *q = a; } break; // add to char var
    case ADJ: sp = sp + *pc; ++pc; break;                         // adjust sp
    case RET: sp = bp; bp = (int*)*sp++; pc = (int*)*sp++; break; // leave subroutine
    case LI:  a = *(int*)a; break;                                  // load int
    case LC:  a = *(char*)a; break;         // load char
    case SI:  *(int*)*sp = a; ++sp; break;  // store int, discard stack loc
    case SC:  a = *(char*)*sp++ = a; break; // store char, discard stack loc
    case PHA: *--sp = a; break;             // push a
    case OR:  a = *sp | a; ++sp; break;
    case XOR: a = *sp ^ a; ++sp; break;
    case AND: a = *sp & a; ++sp; break;
    case EQ:  a = *sp == a; ++sp; break;
    case NE:  a = *sp != a; ++sp; break;
    case LT:  a = *sp < a;  ++sp; break;
    case GT:  a = *sp > a; ++sp; break;
    case LE:  a = *sp <= a; ++sp; break;
    case GE:  a = *sp >= a; ++sp; break;
    case SHL: a = *sp << a; ++sp; break;
    case SHR: a = *sp >> a; ++sp; break;
    case ADD: a = *sp + a; ++sp; break;
    case SUB: a = *sp - a; ++sp; break;
    case MUL: a = *sp * a; ++sp; break;
    case DIV: a = a ? *sp / a : 0; ++sp; break;
    case MOD: a = a ? *sp % a : 0; ++sp; break;
    case CAS: ++pc; ++pc; break; // just skip

    case OPEN: a = open((char*)sp[1], *sp); break;
    case READ: a = read(sp[2], (char*)sp[1], *sp); break;
    case CLOS: a = close(*sp); break;
    case PRTF: t = sp + pc[1]; a = printf((char*)t[-1], t[-2], t[-3], t[-4], t[-5], t[-6]); break;
    case MALC: a = (int)malloc(*sp); break;
    case FREE: free((void*)*sp); break;
    case MSET: a = (int)memset((char*)sp[2], sp[1], *sp); break;
    case MCMP: a = memcmp((char*)sp[2], (char*)sp[1], *sp); break;
    case CLCK: a = clock(); break;
    case PUTS: t = sp + pc[1]; a = puts((char*)t[-1]); break;
    case EXIT: printf("exit(%d) executed cycles: %d\n", *sp, cycle); return *sp;
    default: printf("unknown instruction = %d! cycle = %d\n", i, cycle); return -1;
    }
  }
}
// end of file

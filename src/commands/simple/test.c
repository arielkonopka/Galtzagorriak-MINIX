/* test - test conditions		Author: Erik Baalbergen */

/* Test-	version 7-like test(1).
 *
 * Grammar:	expr	::= bexpr | bexpr "-o" expr ;
 *		bexpr	::= primary | primary "-a" bexpr ;
 *		primary	::= unary-operator operand
 *			| operand binary-operator operand
 *			| operand
 *			| "(" expr ")"
 *			| "!" expr
 *			;
 *		unary-operator ::= "-r"|"-w"|"-f"|"-d"|"-s"|"-t"|"-z"|"-n"|"-x"
 *				 |"-e"|"-b"|"-c"|"-p"|"-L"|"-h"|"-u"|"-g"|"-k";
 *		binary-operator ::= "="|"!="|"-eq"|"-ne"|"-ge"|"-gt"|"-le"|"-lt";
 *		operand ::= <any legal UNIX file name>
 *
 * Author:	Erik Baalbergen	erikb@cs.vu.nl
 *
 * History:	Fix Bert Reuling #571 (03/09/89 FVK)	bert@kyber.UUCP
 *
 * 		Add Jeroen van der Pluijm  09/25/89 jeroen@minixug.nluug.nl
 *		    Enabled linking to /usr/bin/[ so you cn use structures
 *		    like:
 *		 	   if [ -f ./test.c ]
 *		    and so on. Also added checking of argv[0] to see if it
 *		    is '[' and the last argument if it is ']'.
 *
 *		Mod Fred van Kempen 09/27/89 waltje@minixug.nluug.nl
 *		    Adapted source to MINIX Style Sheet.
 *
 *		Mod Bruce Evans 09/27/89 evans@ditsyda.oz.au
 *		    Allow whitespace in numbers.
 *		    Deleted bloat from single use of stdio (fprintf).
 *
 *		Mod Paul Wood 10/10/91 paul@max.uk.mugnet.org
 *		    Added support for -x option.
 *
 *		Add Kees J. Bot 02/19/92 kjb@cs.vu.nl
 *		    Binary operator 'f1 -newer f2'.
 *
 *		Add Galtzagorriak MINIX (#118)
 *		    The POSIX file tests -e -b -c -p -L -h -u -g -k.  Before,
 *		    they were taken as strings, so "test -c /nofile" was true.
 *		    MINIX 2.0 has no symbolic links (no lstat): there -L and -h
 *		    are always false.
 *
 *		Mod Galtzagorriak MINIX (review of the original code, 2026-11-29)
 *		    Also built into the shell (-DSH_BUILTIN: test_builtin(), see
 *		    sh3.c), so it keeps no state between calls and does not
 *		    exit: its state is on the stack and a syntax error is a flag.
 *		    The operator table is constant (it was 264 bytes of data).
 *		    "-a" and "-o" are loops; "!" and "(" may nest TEST_DEPTH
 *		    deep (they used the stack without a limit).
 */

#include <sys/types.h>
#include <sys/stat.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define EOI	0
#define FILRD	1
#define FILWR	2
#define FILND	3
#define FILID	4
#define FILGZ	5
#define FILTT	6
#define STZER	7
#define STNZE	8
#define STEQL	9
#define STNEQ	10
#define INTEQ	11
#define INTNE	12
#define INTGE	13
#define INTGT	14
#define INTLE	15
#define INTLT	16
#define UNEGN	17
#define BAND	18
#define BOR	19
#define LPAREN	20
#define RPAREN	21
#define OPERAND	22
#define FILXQ	23
#define FILNW	24
#define FILEX	25
#define FILBK	26
#define FILCH	27
#define FILPI	28
#define FILLN	29
#define FILSU	30
#define FILSG	31
#define FILSK	32

#define UNOP	1
#define BINOP	2
#define BUNOP	3
#define BBINOP	4
#define PAREN	5

#define TEST_DEPTH	16	/* nested "!" and "(" */

/* The two functions with a struct stat stay out of primary(), which calls
 * itself through expr(): its frame is then 32 bytes, not 120.
 */
#ifdef __GNUC__
#define LEAF	__attribute__((noinline))
#else
#define LEAF
#endif

struct op {
  char op_text[7];
  unsigned char op_num, op_type;
};

/* The operators and the two messages, one constant object: a program built
 * for the Flipper pays 4 bytes of RAM for each object it names.
 */
static const struct {
  struct op ops[33];
  char missing[17];
  char synerr[16];
} tc = {
  {
	{ "-r", FILRD, UNOP },
	{ "-w", FILWR, UNOP },
	{ "-f", FILND, UNOP },
	{ "-d", FILID, UNOP },
	{ "-s", FILGZ, UNOP },
	{ "-t", FILTT, UNOP },
	{ "-z", STZER, UNOP },
	{ "-n", STNZE, UNOP },
	{ "=", STEQL, BINOP },
	{ "!=", STNEQ, BINOP },
	{ "-eq", INTEQ, BINOP },
	{ "-ne", INTNE, BINOP },
	{ "-ge", INTGE, BINOP },
	{ "-gt", INTGT, BINOP },
	{ "-le", INTLE, BINOP },
	{ "-lt", INTLT, BINOP },
	{ "!", UNEGN, BUNOP },
	{ "-a", BAND, BBINOP },
	{ "-o", BOR, BBINOP },
	{ "(", LPAREN, PAREN },
	{ ")", RPAREN, PAREN },
	{ "-x", FILXQ, UNOP },
	{ "-newer", FILNW, BINOP },
	{ "-e", FILEX, UNOP },
	{ "-b", FILBK, UNOP },
	{ "-c", FILCH, UNOP },
	{ "-p", FILPI, UNOP },
	{ "-L", FILLN, UNOP },
	{ "-h", FILLN, UNOP },
	{ "-u", FILSU, UNOP },
	{ "-g", FILSG, UNOP },
	{ "-k", FILSK, UNOP },
	{ "", 0, 0 }
  },
  "test: ] missing\n",
  ": syntax error\n"
};

/* One evaluation. */
struct tctx {
  char **ip;			/* the argument looked at */
  const struct op *ip_op;	/* its operator, if it is one */
  char *prog;
  int depth;			/* "!" and "(" open */
  int err;			/* syntax error: the result does not count */
};

_PROTOTYPE(static int syntax, (struct tctx *c));
_PROTOTYPE(static long num, (struct tctx *c, char *s));
_PROTOTYPE(static int filstat, (struct tctx *c, char *nm, int mode));
_PROTOTYPE(static int newer, (char *fil1, char *fil2));
_PROTOTYPE(static int lex, (struct tctx *c, char *s));
_PROTOTYPE(static int primary, (struct tctx *c, int n));
_PROTOTYPE(static int bexpr, (struct tctx *c, int n));
_PROTOTYPE(static int expr, (struct tctx *c, int n));

/* Say it once and return 0.  After it nobody may look at another argument:
 * the error can be the end of the list.
 */
static int syntax(c)
struct tctx *c;
{
  if (!c->err) {
	write(2, c->prog, strlen(c->prog));
	write(2, tc.synerr, 15);
  }
  c->err = 1;
  return(0);
}


static long num(c, s)
struct tctx *c;
register char *s;
{
  long l = 0;
  long sign = 1;

  while (*s == ' ' || *s == '\t') ++s;
  if (*s == '\0') return(syntax(c));
  if (*s == '-') {
	sign = -1;
	s++;
  }
  while (*s >= '0' && *s <= '9') l = l * 10 + *s++ - '0';
  while (*s == ' ' || *s == '\t') ++s;
  if (*s != '\0') return(syntax(c));
  return(sign * l);
}


static LEAF int filstat(c, nm, mode)
struct tctx *c;
char *nm;
int mode;
{
  struct stat s;
  long fd;

  switch (mode) {
      case FILRD:
	return(access(nm, 4) == 0);
      case FILWR:
	return(access(nm, 2) == 0);
      case FILND:
	return(stat(nm, &s) == 0 && ((s.st_mode & S_IFMT) != S_IFDIR));
      case FILID:
	return(stat(nm, &s) == 0 && ((s.st_mode & S_IFMT) == S_IFDIR));
      case FILGZ:
	return(stat(nm, &s) == 0 && (s.st_size > 0L));
      case FILTT:
	fd = num(c, nm);
	return(!c->err && isatty((int) fd));
      case FILXQ:
	return(access(nm, 1) == 0);
      case FILLN:
#ifdef S_ISLNK
	return(lstat(nm, &s) == 0 && S_ISLNK(s.st_mode));
#else
	return(0);		/* no symbolic links */
#endif
  }
  if (stat(nm, &s) != 0) return(0);
  switch (mode) {
      case FILEX:
	return(1);
      case FILBK:
	return(S_ISBLK(s.st_mode));
      case FILCH:
	return(S_ISCHR(s.st_mode));
      case FILPI:
	return(S_ISFIFO(s.st_mode));
      case FILSU:
	return((s.st_mode & S_ISUID) != 0);
      case FILSG:
	return((s.st_mode & S_ISGID) != 0);
      case FILSK:
	return((s.st_mode & S_ISVTX) != 0);
  }
  return(0);
}


static LEAF int newer(fil1, fil2)
char *fil1, *fil2;
/* True iff fil1 is not older (!) then fil2. */
{
  struct stat s1, s2;

  if (stat(fil1, &s1) != 0) return 0;
  if (stat(fil2, &s2) != 0) return 1;
  return s1.st_mtime >= s2.st_mtime;
}


static int lex(c, s)
struct tctx *c;
register char *s;
{
  register const struct op *op = tc.ops;

  c->ip_op = (const struct op *) 0;
  if (s == 0) return EOI;
  while (op->op_text[0]) {
	if (strcmp(s, op->op_text) == 0) {
		c->ip_op = op;
		return(op->op_num);
	}
	op++;
  }
  return(OPERAND);
}


static int primary(c, n)
struct tctx *c;
int n;
{
  register char *opnd1, *opnd2;
  int res;
  long n1, n2;

  if (n == EOI) return(syntax(c));
  if (n == UNEGN || n == LPAREN) {
	if (c->depth >= TEST_DEPTH) return(syntax(c));
	c->depth++;
	res = expr(c, lex(c, *++c->ip));
	c->depth--;
	if (n == UNEGN) return(!res);
	if (c->err) return(0);
	if (lex(c, *++c->ip) != RPAREN) return(syntax(c));
	return(res);
  }
  if (n == OPERAND) {
	opnd1 = *c->ip;
	(void) lex(c, *++c->ip);
	if (c->ip_op && c->ip_op->op_type == BINOP) {
		const struct op *op = c->ip_op;

		if ((opnd2 = *++c->ip) == (char *) 0) return(syntax(c));

		switch (op->op_num) {
		    case STEQL:
			return(strcmp(opnd1, opnd2) == 0);
		    case STNEQ:
			return(strcmp(opnd1, opnd2) != 0);
		    case FILNW:
			return(newer(opnd1, opnd2));
		}
		n1 = num(c, opnd1);
		if (c->err) return(0);
		n2 = num(c, opnd2);
		switch (op->op_num) {
		    case INTEQ:
			return(n1 == n2);
		    case INTNE:
			return(n1 != n2);
		    case INTGE:
			return(n1 >= n2);
		    case INTGT:
			return(n1 > n2);
		    case INTLE:
			return(n1 <= n2);
		    case INTLT:
			return(n1 < n2);
		}
	}
	c->ip--;
	return(strlen(opnd1) > 0);
  }

  /* Unary expression */
  if (c->ip_op == 0 || c->ip_op->op_type != UNOP || *++c->ip == 0)
	return(syntax(c));
  if (n == STZER) return (strlen(*c->ip) == 0);
  if (n == STNZE) return (strlen(*c->ip) != 0);
  return(filstat(c, *c->ip, n));
}


/* primary { "-a" primary }: all of them are looked at, as before. */
static int bexpr(c, n)
struct tctx *c;
int n;
{
  int res;

  res = primary(c, n);
  while (!c->err && lex(c, *++c->ip) == BAND)
	res = primary(c, lex(c, *++c->ip)) && res;
  if (!c->err) c->ip--;
  return(res);
}


/* bexpr { "-o" bexpr } */
static int expr(c, n)
struct tctx *c;
int n;
{
  int res;

  res = bexpr(c, n);
  while (!c->err && lex(c, *++c->ip) == BOR)
	res = bexpr(c, lex(c, *++c->ip)) || res;
  if (!c->err) c->ip--;
  return(res);
}


#ifdef SH_BUILTIN
int test_builtin(argc, argv)
#else
int main(argc, argv)
#endif
int argc;
char **argv;
{
  struct tctx c;
  int res;

  if (argv[0][0] == '[' && argv[argc - 1][0] != ']') {
	write(2, tc.missing, 16);
	return(1);
  }
  if (argv[0][0] == '[') argc--;

  if (argc == 1) return(1);
  c.prog = argv[0];
  c.ip = &argv[1];
  c.depth = 0;
  c.err = 0;
  res = expr(&c, lex(&c, *c.ip));
  return(c.err ? 1 : !res);
}

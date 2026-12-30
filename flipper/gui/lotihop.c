/* lotihop - the way from one scene of Galtzagorriak to the next when the
 * memory is in pieces.
 *
 *	lotihop PROGRAM
 *
 * exec keeps the old program in memory until there is room for the new one
 * (without an MMU nothing can move, and the MPU covers only some places).  A
 * scene of 48 KB in the middle of the free memory leaves 14 KB on one side and
 * 31 KB on the other: too little for the next one, though there is enough in
 * all.  This program fits anywhere.  Once it runs, the old scene is gone, and
 * the next one has all the free memory but these 4 KB. */
#include <sys/types.h>
#include <stdlib.h>
#include <unistd.h>

int main(int argc, char **argv)
{
	if (argc == 2) execl(argv[1], argv[1], (char *) 0);
	/* another program is in the way: the title says so (lotititle.c) */
	(void) putenv("LOTI_FULL=1");
	execl("/usr/bin/loti", "loti", (char *) 0);
	return 1;
}

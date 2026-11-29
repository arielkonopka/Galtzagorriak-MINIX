/* $Header$ */
#include	<stdlib.h>
#include	<errno.h>

#define ALIGN(x)	(((x) + (sizeof(size_t) - 1)) & ~(sizeof(size_t) - 1))

void *
calloc(size_t nelem, size_t elsize)
{
	register char *p;
	register size_t *q;
	size_t size;

	/* nelem * elsize was not checked: a product past 4 GB wrapped
	 * around, and the caller got a block far smaller than it asked for.
	 */
	if (elsize != 0 && nelem > (size_t) -1 / elsize) {
		errno = ENOMEM;
		return NULL;
	}
	size = ALIGN(nelem * elsize);
	p = malloc(size);
	if (p == NULL) return NULL;
	q = (size_t *) (p + size);
	while ((char *) q > p) *--q = 0;
	return p;
}


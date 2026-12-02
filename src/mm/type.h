/* If there were any type definitions local to the Memory Manager, they would
 * be here.  This file is included only for symmetry with the kernel and File
 * System, which do have some local type definitions.
 */


#if (CHIP == ARM_CM)
/* The one piece of flash work in progress: an install into the installed
 * region (finst.c), a step per call, so that it costs no RAM of its own
 * and MM serves everybody else in between. */
enum { J_IDLE, J_INST_ERASE, J_INST_PROGRAM, J_INST_RECORD };
#define J_INSTALLING(s)	((s) >= J_INST_ERASE)
struct mmjob {			/* packed: MM's static RAM (rule 0.1) */
  unsigned char state;
  unsigned char fd;		/* the program file, kept open */
  unsigned char page;		/* first reserved page of the region */
  unsigned short toff, owner;	/* text offset in the file; the caller's
				 * slot */
  unsigned long size, crc;	/* the text; the file's ctime */
  unsigned long done;		/* bytes erased/programmed */
  unsigned long vcrc;		/* the caller's pid */
};
extern struct mmjob mjob;
#endif

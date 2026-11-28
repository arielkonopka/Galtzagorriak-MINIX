/* This file deals with creating processes (via FORK) and deleting them (via
 * EXIT/WAIT).  When a process forks, a new slot in the 'mproc' table is
 * allocated for it, and a copy of the parent's core image is made for the
 * child.  Then the kernel and file system are informed.  A process is removed
 * from the 'mproc' table when two events have occurred: (1) it has exited or
 * been killed by a signal, and (2) the parent has done a WAIT.  If the process
 * exits first, it continues to occupy a slot until the parent does a WAIT.
 *
 * The entry points into this file are:
 *   do_fork:	 perform the FORK system call
 *   do_mm_exit: perform the EXIT system call (by calling mm_exit())
 *   mm_exit:	 actually do the exiting
 *   do_wait:	 perform the WAITPID or WAIT system call
 */


#include "mm.h"
#include <sys/wait.h>
#include <minix/callnr.h>
#include <signal.h>
#include "mproc.h"
#include "param.h"

#define LAST_FEW            2	/* last few slots reserved for superuser */

PRIVATE pid_t next_pid = INIT_PID+1;	/* next pid to be assigned */

FORWARD _PROTOTYPE (void cleanup, (register struct mproc *child) );
FORWARD _PROTOTYPE (int fork_proc, (int vfork) );

/*===========================================================================*
 *				do_fork					     *
 *===========================================================================*/
PUBLIC int do_fork()
{
  /* A vfork child may only exec or exit (R2c.3): its memory is its
   * parent's, and a fork would make a shadow group out of the two. */
  if (mp->mp_flags & VFORKED) return(EAGAIN);
  return(fork_proc(FALSE));
}


/*===========================================================================*
 *				do_vfork				     *
 *===========================================================================*/
PUBLIC int do_vfork()
{
/* vfork (R2c.1): the child runs in the parent's memory, on its stack, and
 * the parent waits until the child's exec or exit - no shadow buffer, no
 * image copy.  With shadowing only when the parent's addresses have no
 * other user (a background subshell): the shadow swaps of such a group
 * would move the image from under the child.  Then it is a plain fork.
 */
#if (SHADOWING == 1)
  struct mproc *q;

  if (mp->mp_flags & VFORKED) return(EAGAIN);	/* as do_fork */
  for (q = &mproc[0]; q < &mproc[NR_PROCS]; q++)
	if (q != mp && (q->mp_flags & IN_USE) && !(q->mp_flags & SWAPPED)
			&& q->mp_seg[D].mem_phys == mp->mp_seg[D].mem_phys)
		return(fork_proc(FALSE));
  return(fork_proc(TRUE));
#else
  return(fork_proc(FALSE));
#endif
}


/*===========================================================================*
 *				vfork_done				     *
 *===========================================================================*/
PUBLIC void vfork_done(rmc)
struct mproc *rmc;		/* the child: it exec'd or exits */
{
/* A vfork child leaves its parent's memory: the parent goes on, with the
 * child's pid, and gets the signals that waited meanwhile. */
  struct mproc *rmp;
  int i;

  if (!(rmc->mp_flags & VFORKED)) return;
  rmc->mp_flags &= ~VFORKED;
  rmp = &mproc[rmc->mp_parent];
  rmp->mp_flags &= ~VFORKING;
  reply(rmc->mp_parent, rmc->mp_pid, 0, NIL_PTR);
  for (i = 1; i <= _NSIG; i++)
	if (sigismember(&rmp->mp_sigpending, i)
			&& !sigismember(&rmp->mp_sigmask, i)
			&& (rmp->mp_flags & IN_USE) && !(rmp->mp_flags & HANGING)) {
		sigdelset(&rmp->mp_sigpending, i);
		sig_proc(rmp, i);
	}
}


/*===========================================================================*
 *				fork_proc				     *
 *===========================================================================*/
PRIVATE int fork_proc(vfork)
int vfork;			/* vfork: no copy, the parent waits */
{
/* The process pointed to by 'mp' has forked.  Create a child process. */

  register struct mproc *rmp;	/* pointer to parent */
  register struct mproc *rmc;	/* pointer to child */
  int i, child_nr, t;
  phys_clicks prog_clicks, child_base = 0;
  phys_bytes prog_bytes, parent_abs, child_abs;	/* Intel only */

 /* If tables might fill up during FORK, don't even start since recovery half
  * way through is such a nuisance.
  */
  rmp = mp;
  if (procs_in_use == NR_PROCS) return(EAGAIN);
  if (procs_in_use >= NR_PROCS-LAST_FEW && rmp->mp_effuid != 0)return(EAGAIN);

  /* Determine how much memory to allocate.  Only the data and stack need to
   * be copied, because the text segment is either shared or of zero length.
   */
  prog_clicks = (phys_clicks) rmp->mp_seg[S].mem_len;
  prog_clicks += (rmp->mp_seg[S].mem_vir - rmp->mp_seg[D].mem_vir);
#if (SHADOWING == 0)
  prog_bytes = (phys_bytes) prog_clicks << CLICK_SHIFT;
#endif
  if (!vfork) {
	child_base = alloc_mem(prog_clicks);
#if (CHIP == ARM_CM)
	if (child_base == NO_MEM) {
		sw_room(prog_clicks);	/* R12.5: swap idle ones out, once */
		child_base = alloc_mem(prog_clicks);
	}
#endif
	if (child_base == NO_MEM) return(ENOMEM);
  }

#if (SHADOWING == 0)
  /* Create a copy of the parent's core image for the child. */
  child_abs = (phys_bytes) child_base << CLICK_SHIFT;
  parent_abs = (phys_bytes) rmp->mp_seg[D].mem_phys << CLICK_SHIFT;
  i = sys_copy(ABS, 0, parent_abs, ABS, 0, child_abs, prog_bytes);
  if (i < 0) panic("do_fork can't copy", i);
#endif

  /* Find a slot in 'mproc' for the child process.  A slot must exist. */
  for (rmc = &mproc[0]; rmc < &mproc[NR_PROCS]; rmc++)
	if ( (rmc->mp_flags & IN_USE) == 0) break;

  /* Set up the child and its memory map; copy its 'mproc' slot from parent. */
  child_nr = (int)(rmc - mproc);	/* slot number of the child */
  procs_in_use++;
  *rmc = *rmp;			/* copy parent's process slot to child's */
#if (CHIP == ARM_CM)
  rmp->mp_flags &= ~FGEXEC;	/* the child execs the foreground app */
  rmc->mp_flags &= ~(SWAPHOT | SWAPHDR | BLKUSED);	/* its slot's header is not its */
#endif

  rmc->mp_parent = who;		/* record child's parent */
  rmc->mp_flags &= ~TRACED;	/* child does not inherit trace status */
#if (SHADOWING == 0)
  /* A separate I&D child keeps the parents text segment.  The data and stack
   * segments must refer to the new copy.
   */
  if (!(rmc->mp_flags & SEPARATE)) rmc->mp_seg[T].mem_phys = child_base;
  rmc->mp_seg[D].mem_phys = child_base;
  rmc->mp_seg[S].mem_phys = rmc->mp_seg[D].mem_phys + 
			(rmp->mp_seg[S].mem_vir - rmp->mp_seg[D].mem_vir);
#endif
  rmc->mp_exitstatus = 0;
  rmc->mp_sigstatus = 0;

  /* Find a free pid for the child and put it in the table. */
  do {
	t = 0;			/* 't' = 0 means pid still free */
	next_pid = (next_pid < 30000 ? next_pid + 1 : INIT_PID + 1);
#if (CHIP == ARM_CM)
	if (next_pid == INIT_PID + 1) blk_wrap();	/* R12.35 */
#endif
	for (rmp = &mproc[0]; rmp < &mproc[NR_PROCS]; rmp++)
		if (rmp->mp_pid == next_pid || rmp->mp_procgrp == next_pid) {
			t = 1;
			break;
		}
	rmc->mp_pid = next_pid;	/* assign pid to child */
  } while (t);

  /* Tell kernel and file system about the (now successful) FORK. */
  sys_fork(who, child_nr, rmc->mp_pid, child_base); /* child_base is 68K only*/
  tell_fs(FORK, who, child_nr, rmc->mp_pid);

#if (SHADOWING == 0)
  /* Report child's memory map to kernel. */
  sys_newmap(child_nr, rmc->mp_seg);
#endif

  /* Reply to child to wake it up. */
  reply(child_nr, 0, 0, NIL_PTR);
  if (vfork) {			/* the parent waits for the child */
	rmc->mp_flags |= VFORKED;
	mp->mp_flags |= VFORKING;
	dont_reply = TRUE;
	return(OK);
  }
  return(next_pid);		 /* child's pid */
}


#if (CHIP == ARM_CM)
/*===========================================================================*
 *				pid_wrap				     *
 *===========================================================================*/
PUBLIC void pid_wrap(want)
pid_t want;
{
/* Test hook (MI_SWAPTEST 3, root): the pid counter wraps now, as after
 * 30000 forks, and the next fork tries want first (R12.35, AC12.19). */
  if (want <= INIT_PID || want > 30000) want = INIT_PID + 1;
  next_pid = want - 1;
  blk_wrap();
}
#endif


/*===========================================================================*
 *				do_mm_exit				     *
 *===========================================================================*/
PUBLIC int do_mm_exit()
{
/* Perform the exit(status) system call. The real work is done by mm_exit(),
 * which is also called when a process is killed by a signal.
 */

#if (CHIP == ARM_CM)
  /* The image is in place: MM runs before any other user process. */
  if (mem_trace) mem_report(mp);
#endif
  mm_exit(mp, status);
  dont_reply = TRUE;		/* don't reply to newly terminated process */
  return(OK);			/* pro forma return code */
}


/*===========================================================================*
 *				mm_exit					     *
 *===========================================================================*/
PUBLIC void mm_exit(rmp, exit_status)
register struct mproc *rmp;	/* pointer to the process to be terminated */
int exit_status;		/* the process' exit status (for parent) */
{
/* A process is done.  Release most of the process' possessions.  If its
 * parent is waiting, release the rest, else hang.
 */

  register int proc_nr;
  int parent_waiting, right_child;
  pid_t pidarg, procgrp;
  phys_clicks base, size, s;		/* base and size used on 68000 only */

  proc_nr = (int) (rmp - mproc);	/* get process slot number */
#if (CHIP == ARM_CM)
  sw_touch(proc_nr);		/* no reserve swap-out of it (swap.c) */
  blk_end(proc_nr);		/* its block run is free (blk.c, R12.35) */
#endif

  /* Remember a session leader's process group.  Of the process that ends
   * ('rmp'), not of the caller ('mp', as it was): a leader killed by a
   * process of another session, or by the kernel ('mp' is then no process
   * at all), left its group without the SIGHUP.
   */
  procgrp = (rmp->mp_pid == rmp->mp_procgrp) ? rmp->mp_procgrp : 0;

  /* If the exited process has a timer pending, kill it. */
  if (rmp->mp_flags & ALARM_ON) set_alarm(proc_nr, (unsigned) 0);

  /* Tell the kernel and FS that the process is no longer runnable. */
  tell_fs(EXIT, proc_nr, 0, 0);  /* file system can free the proc slot */
  sys_xit(rmp->mp_parent, proc_nr, &base, &size);
#if (SHADOWING == 1)
  /* a vfork child's memory is its parent's: kept, the parent goes on */
  if (rmp->mp_flags & VFORKED) vfork_done(rmp);
#if (CHIP == ARM_CM)
  /* swapped: its RAM was freed at swap-out, its slot is free now; killed
   * without a swap-in (R12.6) */
  else if (rmp->mp_flags & SWAPPED) rmp->mp_flags &= ~(SWAPPED | SWAPBAD);
#endif
  else free_mem(base, size);
#endif

#if (SHADOWING == 0)
  /* Release the memory occupied by the child. */
  if (find_share(rmp, rmp->mp_ino, rmp->mp_dev, rmp->mp_ctime) == NULL) {
	/* No other process shares the text segment, so free it. */
	free_mem(rmp->mp_seg[T].mem_phys, rmp->mp_seg[T].mem_len);
  }
  /* Free the data and stack segments. */
  free_mem(rmp->mp_seg[D].mem_phys,
      rmp->mp_seg[S].mem_vir + rmp->mp_seg[S].mem_len - rmp->mp_seg[D].mem_vir);
#endif

  /* The process slot can only be freed if the parent has done a WAIT. */
  rmp->mp_exitstatus = (char) exit_status;
  pidarg = mproc[rmp->mp_parent].mp_wpid;	/* who's being waited for? */
  parent_waiting = mproc[rmp->mp_parent].mp_flags & WAITING;
  if (pidarg == -1 || pidarg == rmp->mp_pid || -pidarg == rmp->mp_procgrp)
	right_child = TRUE;		/* child meets one of the 3 tests */
  else
	right_child = FALSE;		/* child fails all 3 tests */
#if (CHIP == ARM_CM)
  /* A swapped parent comes back first; if it cannot yet, the child waits
   * as a zombie and swap.c retries (R12.6). */
  if (parent_waiting && right_child && sw_in(&mproc[rmp->mp_parent]) != OK)
	right_child = FALSE;
#endif
  if (parent_waiting && right_child)
	cleanup(rmp);			/* tell parent and release child slot */
  else
	rmp->mp_flags |= HANGING;	/* parent not waiting, suspend child */

  /* If the process has children, disinherit them.  INIT is the new parent. */
  for (rmp = &mproc[0]; rmp < &mproc[NR_PROCS]; rmp++) {
	if (rmp->mp_flags & IN_USE && rmp->mp_parent == proc_nr) {
		/* 'rmp' now points to a child to be disinherited. */
		rmp->mp_parent = INIT_PROC_NR;
		parent_waiting = mproc[INIT_PROC_NR].mp_flags & WAITING;
		if (parent_waiting && (rmp->mp_flags & HANGING)) cleanup(rmp);
	}
  }

  /* Send a hangup to the process' process group if it was a session leader. */
  if (procgrp != 0) check_sig(-procgrp, SIGHUP);
}


/*===========================================================================*
 *				do_waitpid				     *
 *===========================================================================*/
PUBLIC int do_waitpid()
{
/* A process wants to wait for a child to terminate. If one is already waiting,
 * go clean it up and let this WAIT call terminate.  Otherwise, really wait.
 * Both WAIT and WAITPID are handled by this code.
 */

  register struct mproc *rp;
  int pidarg, options, children, res2;

  /* A process calling WAIT never gets a reply in the usual way via the
   * reply() in the main loop (unless WNOHANG is set or no qualifying child
   * exists).  If a child has already exited, the routine cleanup() sends 
   * the reply to awaken the caller.
   */

  /* Set internal variables, depending on whether this is WAIT or WAITPID. */
  pidarg  = (mm_call == WAIT ? -1 : pid);	/* first param of waitpid */
  options = (mm_call == WAIT ?  0 : sig_nr);	/* third param of waitpid */
  if (pidarg == 0) pidarg = -mp->mp_procgrp;	/* pidarg < 0 ==> proc grp */

  /* Is there a child waiting to be collected? At this point, pidarg != 0:
   *	pidarg  >  0 means pidarg is pid of a specific process to wait for
   *	pidarg == -1 means wait for any child
   *	pidarg  < -1 means wait for any child whose process group = -pidarg
   */
  children = 0;
  for (rp = &mproc[0]; rp < &mproc[NR_PROCS]; rp++) {
	if ( (rp->mp_flags & IN_USE) && rp->mp_parent == who) {
		/* The value of pidarg determines which children qualify. */
		if (pidarg  > 0 && pidarg != rp->mp_pid) continue;
		if (pidarg < -1 && -pidarg != rp->mp_procgrp) continue;

		children++;		/* this child is acceptable */
		if (rp->mp_flags & HANGING) {
			/* This child meets the pid test and has exited. */
			cleanup(rp);	/* this child has already exited */
			dont_reply = TRUE;
			return(OK);
		}
		if ((rp->mp_flags & STOPPED) && rp->mp_sigstatus) {
			/* This child meets the pid test and is being traced.*/
			res2 =  0177 | (rp->mp_sigstatus << 8);
			reply(who, rp->mp_pid, res2, NIL_PTR);
			dont_reply = TRUE;
			rp->mp_sigstatus = 0;
			return(OK);
		}
	}
  }

  /* No qualifying child has exited.  Wait for one, unless none exists. */
  if (children > 0) {
	/* At least 1 child meets the pid test exists, but has not exited. */
	if (options & WNOHANG) return(0);    /* parent does not want to wait */
	mp->mp_flags |= WAITING;	     /* parent wants to wait */
	mp->mp_wpid = (pid_t) pidarg;	     /* save pid for later */
	dont_reply = TRUE;		     /* do not reply now though */
	return(OK);			     /* yes - wait for one to exit */
  } else {
	/* No child even meets the pid test.  Return error immediately. */
	return(ECHILD);			     /* no - parent has no children */
  }
}


#if (CHIP == ARM_CM)
/*===========================================================================*
 *				wait_retry				     *
 *===========================================================================*/
PUBLIC void wait_retry(rmp)
struct mproc *rmp;		/* waits, back from swap: did a child exit? */
{
  struct mproc *c;
  pid_t w = rmp->mp_wpid;

  if (!(rmp->mp_flags & WAITING)) return;
  for (c = &mproc[0]; c < &mproc[NR_PROCS]; c++) {
	if ((c->mp_flags & (IN_USE | HANGING)) != (IN_USE | HANGING)
				|| c->mp_parent != (int) (rmp - mproc))
		continue;
	if (w == -1 || w == c->mp_pid || -w == c->mp_procgrp) {
		cleanup(c);
		return;
	}
  }
}
#endif


/*===========================================================================*
 *				cleanup					     *
 *===========================================================================*/
PRIVATE void cleanup(child)
register struct mproc *child;	/* tells which process is exiting */
{
/* Finish off the exit of a process.  The process has exited or been killed
 * by a signal, and its parent is waiting.
 */

  int exitstatus;

  /* Wake up the parent. */
  /* & 0377: mp_exitstatus is a (signed) char, exit(128) and up came back
   * with the sign in the upper half of the status word. */
  exitstatus = ((child->mp_exitstatus & 0377) << 8)
				| (child->mp_sigstatus & 0377);
  reply(child->mp_parent, child->mp_pid, exitstatus, NIL_PTR);
  mproc[child->mp_parent].mp_flags &= ~WAITING;	/* parent no longer waiting */

  /* Release the process table entry. */
  child->mp_flags = 0;
  procs_in_use--;
}

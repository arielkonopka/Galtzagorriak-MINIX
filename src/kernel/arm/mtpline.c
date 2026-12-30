/* The MTP line (spec R10.4, T29a, T29b): /dev/mtpline, minor 21 of major 6,
 * part of the Flipper device task (flipdev.c includes this file).  Raw
 * bytes both ways, mtpd's framed stream (mtpd/mtpfd.c): on QEMU the second
 * serial line (the HAL's CMSDK UART1), with tools/mtphost.py on the other
 * end of QEMU's socket; on the Flipper the USB MTP interface, where the
 * HAL makes and takes the frames (hal/flipper/usb.c) and `devd` starts
 * mtpd when the host speaks.  No tty: no echo, no line editing, no special
 * characters.
 *
 * A read returns what has arrived (at least one byte, at most a ring's
 * worth; it waits for one, or EAGAIN with O_NONBLOCK); one reader at a
 * time.  A write sends all of it, in pieces: when the HAL cannot take a
 * piece (the USB endpoint is busy) the writer waits for line_event() and
 * goes on (one waiting reader or writer at a time: EIO for a second).  select(): readable when bytes have arrived.
 *
 * RAM: QEMU the 64 B receive ring and the state; the Flipper no ring (the
 * USB packet waits in the HAL, which hands over bytes on demand) and ~25 B
 * of state.  A read or write takes at most 64 B at a time; the one process
 * (mtpd) is either reading or writing, so both wait with the same record.
 */

#define LINE_MINOR	21
#define LINE_CHUNK	64		/* at most this much per read or write */
#ifdef BOARD_QEMU
#define LINE_RING	LINE_CHUNK	/* divides 256: u8_t indices wrap */
PRIVATE u8_t ln_ring[LINE_RING];
PRIVATE volatile u8_t ln_head, ln_tail;	/* free-running */
PRIVATE volatile u8_t ln_full;		/* RX interrupt off: ring was full */
#define LINE_AVAIL()	(ln_tail != ln_head)
#else
#define LINE_AVAIL()	hal_line_avail()
#endif
PRIVATE u8_t ln_rd, ln_wr, ln_sel;	/* a reader, a writer waits; select() */
PRIVATE int ln_caller, ln_proc, ln_count;	/* the waiting one */
PRIVATE vir_bytes ln_vir;
PRIVATE int ln_wdone;			/* the writer: bytes gone */
PRIVATE volatile u8_t ln_ev;		/* line_event() (Flipper) */

#ifdef BOARD_QEMU
/*===========================================================================*
 *				line_fill				     *
 *===========================================================================*/
PRIVATE void line_fill()
{
/* Move received bytes into the ring; with the ring full, the RX interrupt
 * goes off and the byte stays in the UART (QEMU then waits). */
  int c;

  while ((u8_t) (ln_head - ln_tail) < LINE_RING) {
	if ((c = hal_line_getc()) < 0) return;
	ln_ring[ln_head % LINE_RING] = c;
	ln_head++;
  }
  hal_line_rx_irq(0);
  ln_full = TRUE;
}


/*===========================================================================*
 *				line_int				     *
 *===========================================================================*/
PRIVATE int line_int(irq)
int irq;
{
  line_fill();
  if (ln_rd) interrupt(PRINTER);
  return(1);
}
#endif


/*===========================================================================*
 *				line_event				     *
 *===========================================================================*/
PUBLIC void line_event()
{
/* The Flipper's USB backend, at interrupt level: bytes have come, the
 * packet buffer is free again, or the host has gone.  Wake the task if
 * somebody waits for it. */
  ln_ev = TRUE;
  if (ln_rd || ln_wr || ln_sel) interrupt(PRINTER);
}


/*===========================================================================*
 *				line_init				     *
 *===========================================================================*/
PRIVATE void line_init()
{
  hal_line_init();
#ifdef BOARD_QEMU
  put_irq_handler(hal_line_irq(), line_int);
  enable_irq(hal_line_irq());
#endif
}


/*===========================================================================*
 *				line_give				     *
 *===========================================================================*/
PRIVATE int line_give(proc, vir, count)
int proc;
vir_bytes vir;
int count;
{
/* Copy what has arrived (up to count) to the reader; the byte count. */
  u8_t buf[LINE_CHUNK];
  phys_bytes user;
  int n = 0;

  /* #438: at most one chunk.  On QEMU the RX interrupt is on while this
   * loop runs (the ring was not full) and refills the ring behind it, so
   * ln_head - ln_tail alone does not bound n: a long read ran past buf
   * into the saved registers (the caller's r4, PRINTER's &fm) and
   * flipdev_task took a bus fault.  A short read is the rule here. */
  if (count > LINE_CHUNK) count = LINE_CHUNK;
#ifdef BOARD_QEMU
  while (ln_tail != ln_head && n < count) {
	buf[n++] = ln_ring[ln_tail % LINE_RING];
	ln_tail++;
  }
  if (ln_full) {		/* room again: take what QEMU holds */
	lock();
	ln_full = FALSE;
	hal_line_rx_irq(1);
	line_fill();
	unlock();
  }
#else
  for (n = 0; n < count; n++) {
	int c = hal_line_getc();

	if (c < 0) break;
	buf[n] = c;
  }
#endif
  if ((user = numap(proc, vir, (vir_bytes) n)) == 0) return(EFAULT);
  phys_copy(vir2phys(buf), user, (phys_bytes) n);
  return(n);
}


/*===========================================================================*
 *				line_put				     *
 *===========================================================================*/
PRIVATE int line_put()
{
/* Give the writer's bytes to the HAL, a chunk at a time, from where it
 * stopped.  The count when all are gone; SUSPEND when the HAL's buffer is
 * full (line_check goes on); EIO when the host has gone. */
  u8_t buf[LINE_CHUNK];
  phys_bytes user;
  int k, r;

  while (ln_wdone < ln_count) {
	k = ln_count - ln_wdone;
	if (k > LINE_CHUNK) k = LINE_CHUNK;
	if ((user = numap_src(ln_proc, ln_vir + ln_wdone, (vir_bytes) k)) == 0)
		return(EFAULT);
	phys_copy(user, vir2phys(buf), (phys_bytes) k);
	r = hal_line_write(buf, k);
	if (r < 0) return(EIO);		/* the host has gone (#593) */
	ln_wdone += r;
	if (r < k) return(SUSPEND);
  }
  return(ln_count);
}


/*===========================================================================*
 *				line_rw					     *
 *===========================================================================*/
PRIVATE int line_rw(m_ptr, user, count)
message *m_ptr;
phys_bytes user;
int count;
{
  int r;

  (void) user;
  if (ln_rd || ln_wr) return(EIO);	/* one at a time */
  if (m_ptr->m_type == DEV_WRITE) {
	ln_proc = m_ptr->PROC_NR;
	ln_vir = (vir_bytes) m_ptr->ADDRESS;
	ln_count = count;
	ln_wdone = 0;
	r = line_put();
	if (r == SUSPEND) {
		ln_caller = m_ptr->m_source;
		ln_wr = TRUE;
	}
	return(r);
  }
  /* The empty test and ln_rd under lock: an RX interrupt between them
   * would fill the ring without a wakeup (ln_rd still FALSE), and with
   * the last bytes of a command in it the reader would sleep for good,
   * since the PC waits for the answer (M2's 60 s mtpd hang, #330). */
  lock();
#ifdef BOARD_QEMU
  line_fill();
#endif
  if (LINE_AVAIL()) {
	unlock();
	return(line_give(m_ptr->PROC_NR, (vir_bytes) m_ptr->ADDRESS, count));
  }
  if (m_ptr->TTY_FLAGS & O_NONBLOCK) { unlock(); return(EAGAIN); }
  ln_rd = TRUE;
  ln_caller = m_ptr->m_source;
  ln_proc = m_ptr->PROC_NR;
  ln_vir = (vir_bytes) m_ptr->ADDRESS;
  ln_count = count;
  unlock();
  return(SUSPEND);
}


/*===========================================================================*
 *				line_select				     *
 *===========================================================================*/
PRIVATE int line_select(m_ptr)
message *m_ptr;
{
/* DEV_SELECT: readable when bytes have arrived (devd waits for the host's
 * first words); writing is always allowed. */
  int ops = m_ptr->COUNT, r = ops & (SEL_RD | SEL_WR);

  if (ops == 0) { ln_sel = FALSE; return(0); }
  lock();
#ifdef BOARD_QEMU
  line_fill();
#endif
  if (!LINE_AVAIL()) r &= ~SEL_RD;
  unlock();
  if ((ops & SEL_NOTIFY) && (ops & SEL_RD) && !(r & SEL_RD)) ln_sel = TRUE;
  return(r);
}


/*===========================================================================*
 *				line_check				     *
 *===========================================================================*/
PRIVATE void line_check()
{
/* From do_hardint: bytes for the waiting reader, room for the writer. */
  int r;

  if (ln_ev) {
	ln_ev = FALSE;
#ifdef BOARD_QEMU
	lock();
	line_fill();
	unlock();
#endif
  }
  if (ln_rd && LINE_AVAIL()) {
	ln_rd = FALSE;
	reply(REVIVE, ln_caller, ln_proc, line_give(ln_proc, ln_vir, ln_count));
  }
  if (ln_wr && hal_line_room()) {
	r = line_put();
	if (r != SUSPEND) {
		ln_wr = FALSE;
		reply(REVIVE, ln_caller, ln_proc, r);
	}
  }
  if (ln_sel && LINE_AVAIL()) {
	ln_sel = FALSE;
	reply(DEV_SELECTED, FS_PROC_NR, LINE_MINOR, SEL_RD);
  }
}

/*===========================================================================*
 *				line_ioctl				     *
 *===========================================================================*/
PRIVATE int line_ioctl(m_ptr)
message *m_ptr;
{
/* "USB files" (#572, <minix/usbfiles.h>): the MTP interface on demand.
 * /dev/mtpline is root's (0600), so only root gets here. */
  phys_bytes user;
  int v;

  int (*set)(int) = hal_usb_files;

  switch (m_ptr->TTY_REQUEST) {
  case USBIOCSDRIVE: case USBIOCGDRIVE:	/* "USB drive" (R10.3) */
	set = hal_usb_drive;
	break;
  case USBIOCSFILES: case USBIOCGFILES:
	break;
  default:
	return(ENOTTY);
  }
  user = numap(m_ptr->PROC_NR, (vir_bytes) m_ptr->ADDRESS, (vir_bytes) sizeof(v));
  if (user == 0) return(EFAULT);
  if (m_ptr->TTY_REQUEST == USBIOCSFILES
      || m_ptr->TTY_REQUEST == USBIOCSDRIVE) {
	phys_copy(user, vir2phys(&v), (phys_bytes) sizeof(v));
	(void) (*set)(v != 0);
  } else {
	v = (*set)(-1);
	phys_copy(vir2phys(&v), user, (phys_bytes) sizeof(v));
  }
  return(OK);
}

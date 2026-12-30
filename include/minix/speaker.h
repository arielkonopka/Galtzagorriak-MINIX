/* <minix/speaker.h> - samples through the piezo (/dev/speaker).
 *
 * A write whose first note is SPK_PCM carries no notes: the note's duration
 * field is the sample rate (Hz), and the rest of the write is unsigned 8-bit
 * mono samples.  The write returns when the last sample has been taken, a
 * few ms before it sounds; a next write within that time goes on without a
 * gap.  The rate played is 250000 / n Hz, the nearest to the asked one.
 */
#ifndef _MINIX_SPEAKER_H
#define _MINIX_SPEAKER_H

#define SPK_PCM		0xFFFD		/* the note's "frequency" */
#define SPK_PCM_MIN	4000		/* Hz */
#define SPK_PCM_MAX	48000
#define SPK_PCM_RATE	15625		/* exact; use it unless there is a reason */

#endif /* _MINIX_SPEAKER_H */

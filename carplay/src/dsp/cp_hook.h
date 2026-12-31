/* The link between Audi's program on the video chip and our decoder. Audi's H.264 part calls its decoder through TI's
 * published XDAIS/XDM interface (a table of functions). cp_hook_table is ours; a loader points Audi's H.264 part at it.
 * Own code, from TI's public interface description (SPRU352, SPRUEC8) and the facts in docs/CARPLAY.md. */
#ifndef CP_HOOK_H
#define CP_HOOK_H
#define CP_HOOK_MEMTABS 2
#define CP_HOOK_POOL 0x81470000u                       /* the chip's largest memory pool, number 6 of Audi's nine */
#define CP_HOOK_KEEP 0x80000u                          /* its start is ours: this program */
#define CP_HOOK_ARENA 0x900000                         /* what our decoder may use, stack included; needs 5 to 7 MB, Audi's pool has 11.5 MB */
struct cp_memtab { unsigned size; int alignment, space, attrs; void *base; };
struct cp_bufs { unsigned char **bufs; int n; int *sizes; };
struct cp_in { int size, bytes; unsigned id; unsigned *flags; };
struct cp_out { int size, error, used, type; unsigned id, flags; int unknown6, unknown7, unknown8, unknown9, pictures; };
extern const void *const cp_hook_table[13];     /* implementation id, then XDAIS order, then process and control */
/* for the test card, written after every picture */
extern volatile struct cp_hook_stat { unsigned magic, opened, calls, pictures, errors, last_error, clocks_last, clocks_most, memory, kept, pool_free, stage, cached, ccfg, csr, ier, bench[8], bytes[8], took[8], used[8], cut, repeats, onchip[2], ksum, tasks, gap[16], probe[2]; } cp_hook_stat;
#endif

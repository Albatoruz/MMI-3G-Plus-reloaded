/* cp-dsp check FILE (reads only) | load FILE | off | status FILE      our decoder on the video chip, by hand or from a card's script. Changes RAM only. */
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include "cpdsp.h"
#include "iomplay.h"
/* a short film that is not shown, with Audi's decoder: Audi's media engine sets its video input up afresh, as before our test */
static int blank(const char *file)
{
    int f = iom_open("cp_blank"), i, r; if (f < 0) { printf("blank: no player: %s\n", strerror(errno)); return 1; }
    r = iom_input(f, file, 1) < 0 || iom_play(f) < 0; for (i = 0; !r && i < 15; i++) usleep(200000);
    iom_stop(f); iom_input_off(f); close(f); usleep(300000); printf("blank film: %s\n", r ? "FAILED" : "ok"); return r;
}
int main(int c, char **v)
{
    struct cpd_stat s; int r;
    if (c == 3 && !strcmp(v[1], "load")) return cpd_car_load(v[2]) != 0;
    if (c == 3 && !strcmp(v[1], "check")) return cpd_car_file(v[2]) || cpd_car_look() != 0;
    if (c == 2 && !strcmp(v[1], "regs")) return cpd_car_regs() != 0;
    if (c == 2 && !strcmp(v[1], "off")) return cpd_car_off() != 0;
    if (c == 3 && !strcmp(v[1], "status")) {
        if ((r = cpd_car_file(v[2])) || (r = cpd_car_status(&s))) { printf("no status from our decoder\n"); return 1; }
        printf("opened %u, calls %u, pictures %u, errors %u (last %x), clocks last %u most %u, memory %u, place kept %u, largest free %u, stage %u, cached %u\n",
            s.opened, s.calls, s.pictures, s.errors, s.last_error, s.clocks_last, s.clocks_most, s.memory, s.kept, s.pool_free, s.stage, s.cached);
        printf("ccfg %08x csr %08x ier %08x\nbench", s.ccfg, s.csr, s.ier); for (r = 0; r < 8; r++) printf(" %u", s.bench[r]);
        printf("\ncalls"); for (r = 0; r < 8; r++) printf(" %u/%u:%u", s.used[r], s.bytes[r], s.took[r]); printf(" cut %u repeats %u onchip %u %u\nspeed: %u pictures decoded, %u repeats, %u.%u M clocks a picture\n", s.cut, s.repeats, s.onchip[0], s.onchip[1],
            s.pictures - s.repeats, s.repeats, cpd_avg(&s) / 10, cpd_avg(&s) % 10);
        return 0;
    }
    if (c == 3 && !strcmp(v[1], "blank")) return blank(v[2]);
    printf("cp-dsp check FILE | load FILE | off | status FILE | blank FILM\n"); return 2;
}

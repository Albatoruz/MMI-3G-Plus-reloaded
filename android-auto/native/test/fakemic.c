/* PC: stand-in for aa-mic: a rising count at the real speed; file "mmode" = busy: it cannot start */
#include <fcntl.h>
#include <io.h>
#include <stdio.h>
#include <windows.h>
int main(void)
{
    static short w[320]; int q = 0, i;
    if (!access("mmode", 0)) { fprintf(stderr, "microphone: not free: Device busy\n"); return 1; }
    _setmode(1, _O_BINARY);
    for (;;) { for (i = 0; i < 320; i++) w[i] = (short)++q; if (write(1, w, sizeof w) != sizeof w) return 0; Sleep(20); }
}

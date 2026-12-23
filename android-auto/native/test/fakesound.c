/* PC: stand-in for aa-sound: takes the sound at its real speed (faster x4) and writes it down. mode file "smode": ok, hang, die */
#include <fcntl.h>
#include <io.h>
#include <stdio.h>
#include <string.h>
#include <windows.h>
int main(int c, char **v)
{
    char b[1280], m[20] = "ok"; int r; long n = 0; FILE *f = fopen("smode", "r"), *o; if (f) { fscanf(f, "%19s", m); fclose(f); }
    _setmode(0, _O_BINARY); o = fopen("heard.pcm", "ab"); f = fopen("sound.txt", "a"); fprintf(f, "start %s %s\n", v[2], v[4]); fflush(f);
    if (!strcmp(m, "die")) return 1;
    if (!strcmp(m, "busy")) { printf("output refused for 1.5 s\n"); return 1; }
    printf("ready\n"); fflush(stdout);
    if (!strcmp(m, "hang")) Sleep(60000);
    while ((r = read(0, b, sizeof b)) > 0) { fwrite(b, 1, r, o); fflush(o); n += r; Sleep(r / 128); }
    fclose(o); fprintf(f, "end %ld\n", n); fclose(f); printf("%ld bytes\n", n); return 0;
}

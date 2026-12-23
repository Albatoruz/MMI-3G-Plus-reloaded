/* First test program for the MMI 3G+ (QNX 6.3.2, SH7785): prints, does float maths, reads uname. */
#include <stdio.h>
#include <math.h>
#include <sys/utsname.h>
int main(void)
{
    struct utsname u;
    double x = 2.0;
    uname(&u);
    printf("aa-carplay hello: %s %s %s %s, sqrt(2)=%.6f\n", u.sysname, u.release, u.version, u.machine, sqrt(x));
    return 0;
}

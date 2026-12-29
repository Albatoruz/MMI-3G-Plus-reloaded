#ifndef AMI_DISPLAY_H
#define AMI_DISPLAY_H
#include <stdint.h>

/* libgf.so.1 on HN+R. gf_display_query(dev, index, info) returns zero
 * even if its internal query fails. Zero the complete result and validate
 * the mode. Display zero is the primary output in both FS0 configurations. */
typedef int (*ami_query_fn)(void *, unsigned, void *);
static void ami_query_primary(ami_query_fn query, void *dev, int *width, int *height)
{
    struct {
        uint32_t layers, main_layer;
        uint16_t xres, yres;
        uint32_t format, refresh, reserved[6];
    } info = {0};
    *width = *height = 0;
    if (!query || query(dev, 0, &info) || !info.xres || !info.yres) return;
    *width = info.xres;
    *height = info.yres;
}
#endif

/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef AMI_AVC_H
#define AMI_AVC_H
/* Single viewer-thread session. Trace contains counts and codec metadata only. */
void ami_avc_open(void (*trace)(const char *));
int ami_avc_push(unsigned char *annexb, int size);
void ami_avc_close(void);
#endif

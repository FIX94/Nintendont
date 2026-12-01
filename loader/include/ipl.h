
#ifndef _IPL_H_
#define _IPL_H_

#include <stdbool.h>

#define IPL_PAL_REV_UNKNOWN 0
#define IPL_PAL_REV_10      1
#define IPL_PAL_REV_12      2

int  ipl_get_pal_rev(const unsigned char *buf);
void load_ipl(unsigned char *buf, bool wiiu_pal_fix);

#endif

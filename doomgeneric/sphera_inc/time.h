#ifndef _SPHERA_TIME_H
#define _SPHERA_TIME_H
typedef long time_t;
static inline time_t time(time_t *t) { if (t) *t = 0; return 0; }
#endif

#ifndef ORION_TINYCC_SYS_TIME_H
#define ORION_TINYCC_SYS_TIME_H
#include <time.h>
struct timeval {
    time_t tv_sec;
    long tv_usec;
};
int gettimeofday(struct timeval *value, void *timezone);
#endif

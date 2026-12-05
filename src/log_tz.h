#ifndef SF_LOG_TZ_H
#define SF_LOG_TZ_H

#include <time.h>

struct tm *sf_android_localtime(time_t t, struct tm *out);

#endif

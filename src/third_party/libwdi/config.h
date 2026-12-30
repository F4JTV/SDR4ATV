/* SDR4ATV: what pki.c needs of the configuration of libwdi */
#pragma once
#define INCLUDE_DEBUG_LOGGING
#ifndef min /* SDR4ATV is built with NOMINMAX */
#define min(a, b) (((a) < (b)) ? (a) : (b))
#endif

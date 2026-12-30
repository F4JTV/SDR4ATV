// SPDX-License-Identifier: GPL-3.0-or-later
//
// See limesuite_usb.h. Compiled into libLimeSuite.so.
#define SDR4ATV_LIME_USB_C
#include "limesuite_usb.h"

#include <pthread.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
static int usb_fd = -1;
static libusb_device_handle *usb_handle = NULL;

void sdr4atv_lime_usb(int fd)
{
    pthread_mutex_lock(&mutex);
    if (usb_handle)
        libusb_close(usb_handle);
    usb_handle = NULL;
    usb_fd = fd;
    pthread_mutex_unlock(&mutex);
}

int sdr4atv_libusb_init(libusb_context **ctx)
{
    libusb_set_option(NULL, LIBUSB_OPTION_NO_DEVICE_DISCOVERY);
    return libusb_init(ctx);
}

/* Each kind of LimeSDR has its own driver and libusb context in LimeSuite: the
 * LimeSDR Mini in ConnectionFTDI, the LimeSDR USB in ConnectionFX3. Only the
 * right one may take the device. */
static int belongs_to(const char *file)
{
    uint8_t d[18]; /* device descriptor */
    if (usb_fd < 0 || pread(usb_fd, d, sizeof(d), 0) != (ssize_t) sizeof(d))
        return 0;
    const int mini = (d[8] | d[9] << 8) == 0x0403;
    return mini == (strstr(file, "FT601") != NULL);
}

ssize_t sdr4atv_libusb_list(libusb_context *ctx, libusb_device ***list, const char *file)
{
    *list = (libusb_device **) calloc(2, sizeof(libusb_device *));
    if (!*list)
        return LIBUSB_ERROR_NO_MEM;
    ssize_t count = 0;
    pthread_mutex_lock(&mutex);
    if (belongs_to(file)) {
        if (!usb_handle && libusb_wrap_sys_device(ctx, (intptr_t) usb_fd, &usb_handle) != LIBUSB_SUCCESS)
            usb_handle = NULL;
        if (usb_handle)
            (*list)[count++] = libusb_get_device(usb_handle);
    }
    pthread_mutex_unlock(&mutex);
    return count;
}

void sdr4atv_libusb_free_list(libusb_device **list)
{
    free(list);
}

int sdr4atv_libusb_open(libusb_device *device, libusb_device_handle **handle)
{
    pthread_mutex_lock(&mutex);
    const int known = usb_handle && libusb_get_device(usb_handle) == device;
    *handle = known ? usb_handle : NULL;
    pthread_mutex_unlock(&mutex);
    return known ? LIBUSB_SUCCESS : LIBUSB_ERROR_NO_DEVICE;
}

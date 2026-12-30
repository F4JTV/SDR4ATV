// SPDX-License-Identifier: GPL-3.0-or-later
//
// Included ahead of every file of LimeSuite when build_deps.sh builds it for
// Android, where a program cannot list the USB devices: SDR4ATV hands over the
// file descriptor that the USB manager gives once the user has allowed the
// LimeSDR (sdr4atv_lime_usb), and LimeSuite then finds that one device.
#pragma once

#include <libusb.h>

#ifdef __cplusplus
extern "C" {
#endif

/* fd < 0: the device is closed */
__attribute__((visibility("default"))) void sdr4atv_lime_usb(int fd);

int sdr4atv_libusb_init(libusb_context **ctx);
ssize_t sdr4atv_libusb_list(libusb_context *ctx, libusb_device ***list, const char *file);
void sdr4atv_libusb_free_list(libusb_device **list);
int sdr4atv_libusb_open(libusb_device *device, libusb_device_handle **handle);

#ifdef __cplusplus
}
#endif

#ifndef SDR4ATV_LIME_USB_C
#define libusb_init(ctx) sdr4atv_libusb_init(ctx)
#define libusb_get_device_list(ctx, list) sdr4atv_libusb_list(ctx, list, __FILE__)
#define libusb_free_device_list(list, unref) sdr4atv_libusb_free_list(list)
#define libusb_open(device, handle) sdr4atv_libusb_open(device, handle)
#define libusb_close(handle) ((void) (handle)) /* by sdr4atv_lime_usb(-1) */
#endif

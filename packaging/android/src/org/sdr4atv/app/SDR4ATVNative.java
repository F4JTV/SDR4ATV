// SPDX-License-Identifier: GPL-3.0-or-later
//
// Android services used by the SDR4ATV native code (see
// src/platform/AndroidPlatform.cpp): USB access to the radios and content:// files.
package org.sdr4atv.app;

import android.app.Activity;
import android.app.PendingIntent;
import android.content.BroadcastReceiver;
import android.content.ContentValues;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.pm.ActivityInfo;
import android.database.Cursor;
import android.hardware.usb.UsbDevice;
import android.hardware.usb.UsbDeviceConnection;
import android.hardware.usb.UsbManager;
import android.net.Uri;
import android.os.Build;
import android.os.Environment;
import android.os.ParcelFileDescriptor;
import android.provider.MediaStore;
import android.provider.OpenableColumns;
import android.view.WindowManager;
import android.webkit.MimeTypeMap;

import java.util.HashMap;
import java.util.HashSet;
import java.util.Locale;
import java.util.Map;
import java.util.Set;

public final class SDR4ATVNative {
    private static final String ACTION_USB_PERMISSION = "org.sdr4atv.app.USB_PERMISSION";

    // Same values as UsbRadio in AndroidPlatform.h
    private static final int HACKRF = 0;
    private static final int PLUTO = 1;
    private static final int RTLSDR = 2;
    private static final int LIMESDR = 3;
    private static final int AIRSPY = 4;
    private static final int HYDRASDR = 5;
    private static final int FOBOS = 6;

    // Same values as in AndroidPlatform.cpp
    private static final int NONE = -1;    // none plugged in, or it cannot be opened
    private static final int ASKED = -2;   // the user has not answered yet
    private static final int BUSY = -3;    // SDR4ATV uses all of them already
    private static final int REFUSED = -4; // by the user

    // The device list of librtlsdr (vendor and product numbers). The same ones
    // are in res/xml/device_filter.xml.
    private static final int[] RTL = {
        0x0bda2832, 0x0bda2838, 0x04136680, 0x04136f0f, 0x0458707f, 0x0ccd00a9, 0x0ccd00b3, 0x0ccd00b4,
        0x0ccd00b5, 0x0ccd00b7, 0x0ccd00b8, 0x0ccd00b9, 0x0ccd00c0, 0x0ccd00c6, 0x0ccd00d3, 0x0ccd00d7,
        0x0ccd00e0, 0x15545020, 0x15f40131, 0x15f40133, 0x185b0620, 0x185b0650, 0x185b0680, 0x1b80d393,
        0x1b80d394, 0x1b80d395, 0x1b80d397, 0x1b80d398, 0x1b80d39d, 0x1b80d3a4, 0x1b80d3a8, 0x1b80d3af,
        0x1b80d3b0, 0x1d191101, 0x1d191102, 0x1d191103, 0x1d191104, 0x1f4da803, 0x1f4db803, 0x1f4dc803,
        0x1f4dd286, 0x1f4dd803,
    };

    private static final class Radio {
        final String name;
        final UsbDeviceConnection connection;

        Radio(String name, UsbDeviceConnection connection) {
            this.name = name;
            this.connection = connection;
        }
    }

    // Radios in use, by file descriptor: one may receive while another transmits
    private static final Map<Integer, Radio> sOpen = new HashMap<>();
    // Radios (device names) whose permission dialog is waiting for an answer
    private static final Set<String> sAsked = new HashSet<>();
    private static BroadcastReceiver sAnswers;

    private SDR4ATVNative() {}

    private static boolean isRadio(UsbDevice d, int kind) {
        final int id = d.getVendorId() << 16 | d.getProductId();
        switch (kind) {
        case PLUTO: // ADALM-Pluto and Pluto+ (Analog Devices ids)
            return id == 0x0456b673 || id == 0x2fa25a32;
        case HACKRF: // HackRF One, Jawbreaker and rad1o (Great Scott Gadgets vendor id)
            return id == 0x1d506089 || id == 0x1d50604b || id == 0x1d50cc15;
        case RTLSDR:
            for (int r : RTL)
                if (r == id)
                    return true;
            return false;
        case LIMESDR: // LimeSDR USB, LimeSDR Mini
            return id == 0x1d506108 || id == 0x0403601f;
        case AIRSPY: // R2, Mini; the first HydraSDR have the same numbers
            return id == 0x1d5060a1 && !isNamed(d, "hydra");
        case HYDRASDR: // RFOne
            return id == 0x38af0001 || (id == 0x1d5060a1 && isNamed(d, "hydra"));
        case FOBOS:
            return id == 0x16d0132e;
        default:
            return false;
        }
    }

    private static boolean isNamed(UsbDevice d, String word) {
        return (d.getManufacturerName() + " " + d.getProductName()).toLowerCase(Locale.ROOT).contains(word);
    }

    private static String kindName(int kind) {
        switch (kind) {
        case PLUTO: return "PlutoSDR";
        case RTLSDR: return "RTL-SDR";
        case LIMESDR: return "LimeSDR";
        case AIRSPY: return "Airspy";
        case HYDRASDR: return "HydraSDR";
        case FOBOS: return "Fobos SDR";
        default: return "HackRF";
        }
    }

    private static UsbManager usb(Context ctx) {
        return (UsbManager) ctx.getSystemService(Context.USB_SERVICE);
    }

    // One "device name <TAB> product name" line per radio plugged in
    public static String listUsbRadio(Context ctx, int kind) {
        final StringBuilder sb = new StringBuilder();
        try {
            for (UsbDevice d : usb(ctx).getDeviceList().values()) {
                if (!isRadio(d, kind))
                    continue;
                String product = d.getProductName();
                if (product == null)
                    product = kindName(kind);
                sb.append(d.getDeviceName()).append('\t').append(product).append('\n');
            }
        } catch (Exception e) {
            // no USB host support
        }
        return sb.toString();
    }

    // The system tells here that the user has answered a permission dialog
    private static void listenToAnswers(Context ctx) {
        if (sAnswers != null)
            return;
        sAnswers = new BroadcastReceiver() {
            @Override
            public void onReceive(Context c, Intent intent) {
                final UsbDevice d = intent.getParcelableExtra(UsbManager.EXTRA_DEVICE);
                synchronized (SDR4ATVNative.class) {
                    if (d != null)
                        sAsked.remove(d.getDeviceName());
                    else
                        sAsked.clear();
                }
            }
        };
        final IntentFilter filter = new IntentFilter(ACTION_USB_PERMISSION);
        final Context app = ctx.getApplicationContext();
        if (Build.VERSION.SDK_INT >= 33)
            app.registerReceiver(sAnswers, filter, Context.RECEIVER_NOT_EXPORTED);
        else
            app.registerReceiver(sAnswers, filter);
    }

    // File descriptor of the first radio of this kind that is free, or one of
    // the negative values above. ask: show the permission dialog if needed;
    // then call again, without asking, until the answer is there.
    public static synchronized int openUsbRadio(Context ctx, int kind, boolean ask) {
        try {
            final UsbManager m = usb(ctx);
            final Set<String> used = new HashSet<>();
            for (Radio r : sOpen.values())
                used.add(r.name);
            UsbDevice locked = null;
            boolean busy = false;
            for (UsbDevice d : m.getDeviceList().values()) {
                if (!isRadio(d, kind))
                    continue;
                if (used.contains(d.getDeviceName())) {
                    busy = true;
                    continue;
                }
                if (!m.hasPermission(d)) {
                    if (locked == null)
                        locked = d;
                    continue;
                }
                sAsked.remove(d.getDeviceName());
                final UsbDeviceConnection c = m.openDevice(d);
                if (c == null)
                    continue;
                final int fd = c.getFileDescriptor();
                sOpen.put(fd, new Radio(d.getDeviceName(), c));
                return fd;
            }
            if (locked == null)
                return busy ? BUSY : NONE;
            final String name = locked.getDeviceName();
            if (ask && !sAsked.contains(name)) {
                listenToAnswers(ctx);
                final Intent intent = new Intent(ACTION_USB_PERMISSION);
                intent.setPackage(ctx.getPackageName());
                // the system adds the device to the intent
                final int flags = Build.VERSION.SDK_INT >= 31 ? PendingIntent.FLAG_MUTABLE : 0;
                sAsked.add(name);
                m.requestPermission(locked, PendingIntent.getBroadcast(ctx, kind, intent, flags));
            }
            return sAsked.contains(name) ? ASKED : REFUSED;
        } catch (Exception e) {
            return NONE;
        }
    }

    public static synchronized void closeUsbRadio(int fd) {
        final Radio r = sOpen.remove(fd);
        if (r != null)
            r.connection.close();
    }

    // Detached file descriptor for a content:// URI, -1 on error
    public static int openContent(Context ctx, String uri, String mode) {
        try {
            final Uri u = Uri.parse(uri);
            try {
                final int flags = mode.startsWith("r")
                        ? Intent.FLAG_GRANT_READ_URI_PERMISSION
                        : Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_GRANT_WRITE_URI_PERMISSION;
                // keep the access across restarts when the picker allows it
                ctx.getContentResolver().takePersistableUriPermission(u, flags);
            } catch (Exception e) {
                // not persistable: fine for this session
            }
            final ParcelFileDescriptor pfd = ctx.getContentResolver().openFileDescriptor(u, mode);
            return pfd == null ? -1 : pfd.detachFd();
        } catch (Exception e) {
            return -1;
        }
    }

    // Name of the file behind a content:// URI, empty when unknown
    public static String contentName(Context ctx, String uri) {
        try (Cursor c = ctx.getContentResolver().query(Uri.parse(uri), new String[] { OpenableColumns.DISPLAY_NAME },
                                                       null, null, null)) {
            if (c != null && c.moveToFirst() && !c.isNull(0))
                return c.getString(0);
        } catch (Exception e) {
            // deleted, or not accessible any more
        }
        return "";
    }

    // New file in the folder SDR4ATV of the phone's Movies (.ts), Pictures (.png)
    // or Download, which the gallery and the file managers show. Returns its
    // content:// URI; empty before Android 10, or on error.
    public static String newPublicFile(Context ctx, String name) {
        if (Build.VERSION.SDK_INT < 29)
            return "";
        try {
            final String extension = name.substring(name.lastIndexOf('.') + 1);
            String type = MimeTypeMap.getSingleton().getMimeTypeFromExtension(extension);
            final Uri collection;
            final String folder;
            if (extension.equals("ts")) {
                collection = MediaStore.Video.Media.EXTERNAL_CONTENT_URI;
                folder = Environment.DIRECTORY_MOVIES;
                if (type == null || !type.startsWith("video/"))
                    type = "video/mp2ts";
            } else if (extension.equals("png")) {
                collection = MediaStore.Images.Media.EXTERNAL_CONTENT_URI;
                folder = Environment.DIRECTORY_PICTURES;
                type = "image/png";
            } else {
                collection = MediaStore.Downloads.EXTERNAL_CONTENT_URI;
                folder = Environment.DIRECTORY_DOWNLOADS;
                if (type == null)
                    type = "application/octet-stream";
            }
            final ContentValues v = new ContentValues();
            v.put(MediaStore.MediaColumns.DISPLAY_NAME, name);
            v.put(MediaStore.MediaColumns.MIME_TYPE, type);
            v.put(MediaStore.MediaColumns.RELATIVE_PATH, folder + "/SDR4ATV");
            final Uri u = ctx.getContentResolver().insert(collection, v);
            return u == null ? "" : u.toString();
        } catch (Exception e) {
            return "";
        }
    }

    // Received picture on the full screen: with the phone on its side
    public static void landscape(Context ctx, boolean on) {
        if (!(ctx instanceof Activity))
            return;
        final Activity a = (Activity) ctx;
        a.runOnUiThread(() -> a.setRequestedOrientation(on ? ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE
                                                           : ActivityInfo.SCREEN_ORIENTATION_UNSPECIFIED));
    }

    // Keeps the screen on while receiving or transmitting (the system would
    // otherwise suspend the app, and the camera, after the screen timeout)
    public static void keepScreenOn(Context ctx, final boolean on) {
        if (!(ctx instanceof Activity))
            return;
        final Activity a = (Activity) ctx;
        a.runOnUiThread(new Runnable() {
            @Override
            public void run() {
                if (on)
                    a.getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
                else
                    a.getWindow().clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
            }
        });
    }
}

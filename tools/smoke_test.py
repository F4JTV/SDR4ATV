#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Starts a built SDR4ATV and lets it receive what it transmits, without any radio.

    python3 tools/smoke_test.py build/sdr4atv [more arguments for the program]

The program opens its window, transmits the test pattern into an IQ file, then
receives that file: once in DVB-S2, once in analogue AM-ATV. A missing library,
QML module or codec shows up here. The settings of the user are left alone.
"""
import json
import os
import shutil
import subprocess
import sys
import tempfile

# name, transmit preset, receive preset, samples per second (MHz) of the IQ file
LOOPS = [
    ("DVB-S2, 333 kS/s", 4, 5, 2.331),
    ("AM-ATV, PAL", 19, 12, 16.0),
]


class Failure(Exception):
    pass


def run(command, folder, seconds, **variables):
    env = dict(os.environ, QT_QUICK_BACKEND="software", LC_ALL="C.UTF-8")
    if sys.platform != "win32":
        env.update(HOME=folder, XDG_CONFIG_HOME=folder, XDG_DATA_HOME=folder, QT_QPA_PLATFORM="offscreen")
    env.update({key: str(value) for key, value in variables.items()})
    try:
        done = subprocess.run(command, env=env, timeout=seconds, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
    except subprocess.TimeoutExpired as late:
        raise Failure("still running after %d s\n%s" % (seconds, tail(late.stderr))) from late
    text = done.stderr.decode("utf-8", "replace")
    if done.returncode != 0:
        raise Failure("exit code %d\n%s" % (done.returncode, tail(done.stderr)))
    return text


def tail(data):
    lines = (data or b"").decode("utf-8", "replace").splitlines()
    return "\n".join("    " + line[:300] for line in lines[-15:])


def size(path):
    return os.path.getsize(path) if os.path.exists(path) else 0


def window(command, folder):
    picture = os.path.join(folder, "window.png")
    run(command, folder, 60, SDR4ATV_SCREENSHOT=picture, SDR4ATV_SCREENSHOT_DELAY=3000)
    if size(picture) < 10000:
        raise Failure("no picture of the window")
    return "%d kB picture" % (size(picture) // 1000)


def loop(command, folder, send, receive, rate):
    samples = os.path.join(folder, "loop.cs8").replace("\\", "/")
    settings = "sourceType=3;outputMode=1;serviceName=SDR4ATV;iqFilePath=" + samples
    text = run(command, folder, 120, SDR4ATV_SET=settings, SDR4ATV_AMATEUR_PRESET=send, SDR4ATV_AUTOSTART=8)
    if size(samples) < rate * 2e6 * 3:
        raise Failure("only %d bytes of samples written\n%s" % (size(samples), tail(text.encode())))
    settings = "rxRadio=4;rxIqPath=%s;rxIqRateMHz=%g" % (samples, rate)
    text = run(command, folder, 120, SDR4ATV_SET=settings, SDR4ATV_RX_PRESET=receive, SDR4ATV_RX_AUTOSTART=1,
               SDR4ATV_RX_LOG=1, SDR4ATV_SCREENSHOT=os.path.join(folder, "received.png"), SDR4ATV_SCREENSHOT_DELAY=12000)
    os.remove(samples)
    # one line of figures a second
    logs = [json.loads(line[4:])["rx"] for line in text.splitlines() if line.startswith("LOG ")]
    pictures = max((log.get("pictures") or 0 for log in logs), default=0)
    if pictures < 25:
        last = {key: logs[-1].get(key) for key in ("state", "standard", "modulation", "mer")} if logs else "no figures"
        raise Failure("%d pictures received; %s" % (pictures, last))
    best = max(logs, key=lambda log: log.get("pictures") or 0)
    return "%d pictures, %s %s, %s" % (pictures, best.get("standard"), best.get("modulation"), best.get("audio"))


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    program = os.path.abspath(sys.argv[1]) if os.path.exists(sys.argv[1]) else sys.argv[1]
    command = [program] + sys.argv[2:]
    # On Windows the settings are in the registry: portable mode for the time of the test
    marker = os.path.join(os.path.dirname(program), "portable.txt") if sys.platform == "win32" else ""
    made = bool(marker) and not os.path.exists(marker)
    kept = []
    if made:
        kept = [os.path.join(os.path.dirname(program), name) for name in ("SDR4ATV.ini", "data")]
        kept = [path for path in kept if not os.path.exists(path)]
        open(marker, "w").close()
    failed = False
    folder = tempfile.mkdtemp(prefix="sdr4atv-test-")
    try:
        tests = [("window", lambda: window(command, folder))]
        for name, send, receive, rate in LOOPS:
            tests.append((name, lambda s=send, r=receive, m=rate: loop(command, folder, s, r, m)))
        for name, test in tests:
            try:
                print("PASS  %-18s %s" % (name, test()), flush=True)
            except Failure as why:
                failed = True
                print("FAIL  %-18s %s" % (name, why), flush=True)
    finally:
        shutil.rmtree(folder, ignore_errors=True)
        if made:
            os.remove(marker)
            for path in kept:
                shutil.rmtree(path, ignore_errors=True) if os.path.isdir(path) else os.path.exists(path) and os.remove(path)
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()

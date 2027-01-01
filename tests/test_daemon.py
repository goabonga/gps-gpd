#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 Chris <goabonga@pm.me>

"""Run gps-daemon without a receiver: python3 test_daemon.py BINARY.

The daemon is always told to look for the devices in a scratch directory,
never in /dev. A device is a pseudo-terminal whose master side the test
holds and writes NMEA sentences on; a symbolic link in the scratch directory
gives its other side the name of a serial device.
"""

import errno
import os
import signal
import socket
import stat
import struct
import subprocess
import sys
import tempfile
import time
import unittest

BINARY = os.path.abspath(sys.argv.pop(1)) if len(sys.argv) > 1 else "build/gps-daemon"
MAGIC = 0x47474431
VERSION = 1
SNAPSHOT_REQUEST, SNAPSHOT = 1, 2
SECTION_TIME, SECTION_DEVICE, SECTION_FIX = 1, 2, 3
NONE, PROBING, READING = 0, 1, 2
POSITION, ALTITUDE, SPEED, COURSE, TIME, QUALITY = 0x1, 0x2, 0x4, 0x8, 0x10, 0x20
GGA = b"$GPGGA,123519,4807.038,N,01131.000,E,1,08,0.9,545.4,M,46.9,M,,*47\r\n"
RMC = b"$GPRMC,123519,A,4807.038,N,01131.000,E,022.4,084.4,230394,003.1,W*6A\r\n"


def sentence(fields):
    checksum = 0
    for byte in fields.encode():
        checksum ^= byte
    return f"${fields}*{checksum:02X}\r\n".encode()


def run(*args):
    return subprocess.run([BINARY, *args], capture_output=True, text=True, timeout=10)


def exchange(path, frame_type=SNAPSHOT_REQUEST, payload=b""):
    """Send one frame and return the type and the payload of the answer."""
    with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as client:
        client.settimeout(5)
        client.connect(path)
        client.sendall(struct.pack(">IIII", MAGIC, VERSION, frame_type, len(payload)) + payload)
        data = b""
        while True:
            chunk = client.recv(65536)
            if not chunk:
                break
            data += chunk
    if len(data) < 16:
        return None, data
    magic, version, answer, length = struct.unpack(">IIII", data[:16])
    assert magic == MAGIC and version == VERSION and length == len(data) - 16
    return answer, data[16:]


def sections(payload):
    found, at = {}, 0
    while at < len(payload):
        tag, length = struct.unpack(">II", payload[at:at + 8])
        found[tag] = payload[at + 8:at + 8 + length]
        at += 8 + length
    return found


def device(found):
    """The state, the rate, the error and the path of the device section."""
    state, baud, error, length = struct.unpack(">IIII", found[SECTION_DEVICE][:16])
    path = found[SECTION_DEVICE][16:]
    assert len(path) == length
    return state, baud, error, path.decode()


def fix(found):
    names = ("has", "quality", "mode", "used", "view", "received", "signal",
             "latitude", "longitude", "altitude", "speed", "course", "time", "hdop", "vdop", "pdop")
    return dict(zip(names, struct.unpack(">IIIIIIIddddddddd", found[SECTION_FIX])))


class Options(unittest.TestCase):
    def test_version(self):
        result = run("--version")
        self.assertEqual(result.returncode, 0)
        self.assertRegex(result.stdout, r"^\d+\.\d+\.\d+\n$")

    def test_help(self):
        for option in ("--help", "-h"):
            result = run(option)
            self.assertEqual(result.returncode, 0)
            self.assertTrue(result.stdout.startswith("Usage: gps-daemon"))
            for name in ("--socket", "--device", "--baud", "--scan"):
                self.assertIn(name, result.stdout)

    def test_bad_arguments(self):
        for args in (["--unknown"], ["--socket"], ["--device"], ["--device", ""],
                     ["--scan"], ["--scan", ""], ["--baud"], ["--baud", "0"],
                     ["--baud", "9601"], ["--baud", "fast"], ["extra"]):
            result = run(*args)
            self.assertEqual(result.returncode, 2, args)
            self.assertIn("Usage: gps-daemon", result.stderr)
            self.assertEqual(result.stdout, "")

    def test_socket_that_cannot_be_created(self):
        result = run("--socket", "/nonexistent/dir/daemon.sock", "--scan", "/nonexistent")
        self.assertEqual(result.returncode, 1)
        self.assertIn("cannot listen on /nonexistent/dir/daemon.sock", result.stderr)


class Serving(unittest.TestCase):
    def setUp(self):
        self.folder = tempfile.TemporaryDirectory()
        self.path = os.path.join(self.folder.name, "daemon.sock")
        self.devices = os.path.join(self.folder.name, "dev")
        os.mkdir(self.devices)
        self.daemon = None
        self.masters = {}

    def tearDown(self):
        if self.daemon and self.daemon.poll() is None:
            self.daemon.kill()
            self.daemon.wait()
        if self.daemon:
            self.daemon.stderr.close()
        for master in self.masters.values():
            os.close(master)
        self.folder.cleanup()

    def start(self, *args, env=None):
        self.daemon = subprocess.Popen(
            [BINARY, "--scan", self.devices, *args],
            stderr=subprocess.PIPE, text=True, env=env)
        deadline = time.monotonic() + 10
        while not os.path.exists(self.path):
            self.assertIsNone(self.daemon.poll(), "the daemon stopped")
            self.assertLess(time.monotonic(), deadline, "no socket")
            time.sleep(0.02)

    def stop(self):
        self.daemon.send_signal(signal.SIGTERM)
        self.assertEqual(self.daemon.wait(timeout=10), 0)
        return self.daemon.stderr.read()

    def plug(self, name):
        """Plugs a device in under a name; returns its path."""
        master, other = os.openpty()
        path = os.path.join(self.devices, name)
        os.symlink(os.ttyname(other), path)
        os.close(other)
        self.masters[name] = master
        return path

    def unplug(self, name):
        os.close(self.masters.pop(name))
        os.unlink(os.path.join(self.devices, name))

    def snapshot(self):
        answer, payload = exchange(self.path)
        self.assertEqual(answer, SNAPSHOT)
        return sections(payload)

    def wait_for(self, wanted, say=None, name=None):
        """Asks the daemon until wanted(sections) holds, writing say on the
        device meanwhile as a receiver repeats itself."""
        deadline = time.monotonic() + 10
        while True:
            found = self.snapshot()
            if wanted(found):
                return found
            self.assertLess(time.monotonic(), deadline, f"never: {found}")
            if say:
                os.write(self.masters[name], say)
            time.sleep(0.05)

    def test_says_that_there_is_no_device(self):
        self.start("--socket", self.path)
        found = self.snapshot()
        (taken,) = struct.unpack(">d", found[SECTION_TIME])
        self.assertLess(abs(taken - time.time()), 60)
        self.assertEqual(device(found), (NONE, 0, 0, ""))
        self.assertNotIn(SECTION_FIX, found)
        self.assertEqual(self.stop(), "")

    def test_reads_a_receiver_plugged_in_after_the_start(self):
        self.start("--socket", self.path)
        self.assertEqual(device(self.snapshot())[0], NONE)
        path = self.plug("ttyUSB0")
        found = self.wait_for(lambda f: device(f)[0] == PROBING)
        self.assertEqual(device(found), (PROBING, 9600, 0, path))
        self.assertNotIn(SECTION_FIX, found)
        found = self.wait_for(lambda f: device(f)[0] == READING and
                              fix(f)["has"] & SPEED, GGA + RMC, "ttyUSB0")
        self.assertEqual(device(found), (READING, 9600, 0, path))
        got = fix(found)
        self.assertEqual(got["has"] & (POSITION | ALTITUDE | SPEED | COURSE | TIME),
                         POSITION | ALTITUDE | SPEED | COURSE | TIME)
        self.assertAlmostEqual(got["latitude"], 48.1173, places=6)
        self.assertAlmostEqual(got["longitude"], 11 + 31 / 60, places=6)
        self.assertAlmostEqual(got["altitude"], 545.4)
        self.assertAlmostEqual(got["speed"], 22.4 * 0.514444)
        self.assertAlmostEqual(got["course"], 84.4)
        self.assertEqual(got["time"], 764426119.0)
        self.assertEqual((got["quality"], got["used"]), (1, 8))
        self.assertIn(f"reading {path} at 9600 baud", self.stop())

    def test_reads_a_receiver_plugged_in_before_the_start(self):
        path = self.plug("ttyACM0")
        self.start("--socket", self.path)
        found = self.wait_for(lambda f: device(f)[0] == READING, GGA, "ttyACM0")
        self.assertEqual(device(found)[3], path)
        self.assertTrue(fix(found)["has"] & POSITION)
        self.stop()

    def test_lets_go_of_a_receiver_that_is_unplugged_and_finds_it_again(self):
        self.start("--socket", self.path)
        path = self.plug("ttyUSB0")
        self.wait_for(lambda f: device(f)[0] == READING, GGA, "ttyUSB0")
        self.unplug("ttyUSB0")
        found = self.wait_for(lambda f: device(f)[0] == NONE)
        self.assertEqual(device(found), (NONE, 0, 0, ""))
        self.assertNotIn(SECTION_FIX, found)
        other = self.plug("ttyUSB1")
        found = self.wait_for(lambda f: device(f)[0] == READING, RMC, "ttyUSB1")
        self.assertEqual(device(found)[3], other)
        log = self.stop()
        self.assertIn(f"lost {path}", log)
        self.assertIn(f"reading {other} at 9600 baud", log)

    def test_a_receiver_without_a_fix_is_read_all_the_same(self):
        self.start("--socket", self.path)
        self.plug("ttyUSB0")
        nothing = sentence("GPGGA,,,,,,0,00,99.99,,,,,,") + sentence("GPRMC,,V,,,,,,,,,,N")
        found = self.wait_for(lambda f: device(f)[0] == READING and
                              fix(f)["has"] & QUALITY, nothing, "ttyUSB0")
        got = fix(found)
        self.assertFalse(got["has"] & (POSITION | ALTITUDE | SPEED | COURSE | TIME))
        self.assertEqual(got["quality"], 0)
        # ...until it has one.
        found = self.wait_for(lambda f: fix(f)["has"] & POSITION, GGA, "ttyUSB0")
        self.assertEqual(fix(found)["quality"], 1)
        self.stop()

    def test_a_sentence_with_another_checksum_is_no_sentence(self):
        self.start("--socket", self.path)
        self.plug("ttyUSB0")
        self.wait_for(lambda f: device(f)[0] == PROBING)
        for _ in range(5):
            os.write(self.masters["ttyUSB0"], GGA.replace(b"*47", b"*48"))
            time.sleep(0.05)
            self.assertEqual(device(self.snapshot())[0], PROBING)
        self.stop()

    def test_reads_the_named_device_at_the_named_rate(self):
        # Under a name that is not looked for.
        path = self.plug("gps0")
        self.plug("ttyUSB0")
        self.start("--socket", self.path, "--device", path, "--baud", "4800")
        found = self.wait_for(lambda f: device(f)[0] == READING, GGA, "gps0")
        self.assertEqual(device(found), (READING, 4800, 0, path))
        self.assertIn(f"reading {path} at 4800 baud", self.stop())

    def test_says_why_a_device_cannot_be_opened(self):
        path = os.path.join(self.devices, "ttyUSB0")
        with open(path, "w"):
            pass
        self.start("--socket", self.path)
        found = self.wait_for(lambda f: device(f)[2] != 0)
        self.assertEqual(device(found), (NONE, 0, errno.ENOTTY, path))
        missing = os.path.join(self.devices, "missing")
        log = self.stop()
        self.assertEqual(log.count(f"cannot open {path}: "), 1)
        self.daemon.stderr.close()
        self.start("--socket", self.path, "--device", missing)
        found = self.wait_for(lambda f: device(f)[2] != 0)
        self.assertEqual(device(found), (NONE, 0, errno.ENOENT, missing))
        self.assertIn(f"cannot open {missing}: ", self.stop())

    def test_socket_is_for_the_group_and_goes_with_the_daemon(self):
        self.start("--socket", self.path)
        mode = os.stat(self.path)
        self.assertTrue(stat.S_ISSOCK(mode.st_mode))
        self.assertEqual(stat.S_IMODE(mode.st_mode), 0o660)
        self.stop()
        self.assertFalse(os.path.exists(self.path))

    def test_socket_of_the_environment(self):
        self.start(env={**os.environ, "GPS_GPD_SOCKET": self.path})
        self.assertEqual(self.snapshot().keys() >= {SECTION_TIME}, True)
        self.stop()

    def test_unknown_request_gets_no_answer(self):
        self.start("--socket", self.path)
        answer, payload = exchange(self.path, frame_type=99)
        self.assertIsNone(answer)
        self.assertEqual(payload, b"")
        # ...and the next client is served.
        self.assertIn(SECTION_TIME, self.snapshot())
        self.stop()


if __name__ == "__main__":
    unittest.main()

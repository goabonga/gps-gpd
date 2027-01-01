#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 Chris <goabonga@pm.me>

"""Drive the gps-gpd interface in a pseudo-terminal: python3 test_ui.py BINARY."""

import errno
import fcntl
import os
import pty
import re
import select
import struct
import subprocess
import sys
import tempfile
import termios
import time
import unittest

BINARY = os.path.abspath(sys.argv.pop(1)) if len(sys.argv) > 1 else "build/gps"
DAEMON = os.path.join(os.path.dirname(BINARY), "gps-daemon")
VERSION = subprocess.run([BINARY, "--version"], capture_output=True,
                         check=True).stdout.strip()


def sentence(fields):
    checksum = 0
    for byte in fields.encode():
        checksum ^= byte
    return f"${fields}*{checksum:02X}\r\n".encode()


# What a receiver in Paris writes every second, and one without a fix.
FIX = (sentence("GPGGA,123519,4851.396,N,00221.132,E,1,08,0.9,35.0,M,46.9,M,,") +
       sentence("GPRMC,123519,A,4851.396,N,00221.132,E,022.4,084.4,311226,003.1,W") +
       sentence("GPGSA,A,3,04,05,,09,12,,,24,,,,,2.5,1.3,2.1") +
       sentence("GPGSV,1,1,11,01,40,083,46"))
NO_FIX = (sentence("GPGGA,,,,,,0,00,99.99,,,,,,") + sentence("GPRMC,,V,,,,,,,,,,N") +
          sentence("GPGSV,1,1,03,01,40,083,"))


class UiTests(unittest.TestCase):
    def setUp(self):
        self.home = tempfile.TemporaryDirectory()
        self.addCleanup(self.home.cleanup)

    def daemon(self, *args):
        """Starts gps-daemon on the socket of the interface, looking for the
        devices in a scratch directory, never in /dev."""
        self.devices = os.path.join(self.home.name, "dev")
        os.makedirs(self.devices, exist_ok=True)
        path = os.path.join(self.home.name, "gps-daemon.sock")
        process = subprocess.Popen([DAEMON, "--socket", path, "--scan", self.devices, *args],
                                   stderr=subprocess.DEVNULL)
        self.addCleanup(process.wait)
        self.addCleanup(process.terminate)
        deadline = time.monotonic() + 10
        while not os.path.exists(path):
            self.assertLess(time.monotonic(), deadline, "no socket")
            time.sleep(0.02)
        return process

    def plug(self, name, said=FIX):
        """Plugs in a receiver that keeps writing said: a pseudo-terminal
        under the name of a serial device. Returns what unplugs it."""
        master, other = os.openpty()
        path = os.path.join(self.home.name, "dev", name)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        os.symlink(os.ttyname(other), path)
        os.close(other)
        # Another process writes: the interface is forked later, which a
        # thread of this one would make unsafe.
        writer = subprocess.Popen(
            [sys.executable, "-c",
             "import os, sys, time\n"
             "said = bytes.fromhex(sys.argv[2])\n"
             "while True:\n"
             "    os.write(int(sys.argv[1]), said)\n"
             "    time.sleep(0.05)\n",
             str(master), said.hex()],
            pass_fds=[master], stderr=subprocess.DEVNULL)

        def unplug():
            if writer.poll() is not None:
                return
            writer.kill()
            writer.wait()
            os.close(master)
            os.unlink(path)

        self.addCleanup(unplug)
        return unplug

    def configure(self, text):
        folder = os.path.join(self.home.name, "gps-gpd")
        os.makedirs(folder, exist_ok=True)
        with open(os.path.join(folder, "config.toml"), "w") as f:
            f.write(text)

    def spawn(self, rows=24, columns=80, locale="C.UTF-8", args=(), env=None):
        extra = env or {}
        pid, master = pty.fork()
        if pid == 0:
            fcntl.ioctl(0, termios.TIOCSWINSZ, struct.pack("HHHH", rows, columns, 0, 0))
            env = dict(os.environ, TERM="xterm-256color", LC_ALL=locale,
                       XDG_CONFIG_HOME=self.home.name)
            env.pop("NO_COLOR", None)
            env.pop("CTUI_ASCII", None)
            env.update(extra)
            # Never the socket of a daemon of the machine.
            socket = os.path.join(self.home.name, "gps-daemon.sock")
            os.execve(BINARY, [BINARY, "--socket", socket, "--interval", "0.1", *args], env)
        self.addCleanup(self.reap, pid, master)
        return pid, master

    def reap(self, pid, master):
        try:
            os.kill(pid, 9)
            os.waitpid(pid, 0)
        except (ChildProcessError, ProcessLookupError):
            pass
        os.close(master)

    def read_until(self, master, needle, timeout=10):
        data, end = b"", time.monotonic() + timeout
        while needle not in data:
            left = end - time.monotonic()
            if left <= 0:
                self.fail(f"{needle!r} not shown; got {data[-400:]!r}")
            ready, _, _ = select.select([master], [], [], left)
            if not ready:
                continue
            try:
                chunk = os.read(master, 4096)
            except OSError:
                break
            if not chunk:
                break
            data += chunk
        self.assertIn(needle, data)
        return data

    def drain(self, master, quiet=0.15):
        """Reads what the interface wrote until it stays quiet."""
        data = b""
        while select.select([master], [], [], quiet)[0]:
            try:
                data += os.read(master, 65536)
            except OSError:
                break
        return data

    def shown(self, master, needle, columns=100, timeout=10, rows=24):
        """Waits for needle on a screen drawn again in full, and returns that
        screen: a terminal is sent the changed cells only, which seldom hold
        a whole text."""
        self.widths = getattr(self, "widths", {})
        end = time.monotonic() + timeout
        data = b""
        while time.monotonic() < end:
            self.drain(master)
            width = self.widths[master] = self.widths.get(master, columns) + 1
            fcntl.ioctl(master, termios.TIOCSWINSZ, struct.pack("HHHH", rows, width, 0, 0))
            data = self.drain(master, 0.3)
            if needle in data:
                return data
        self.fail(f"{needle!r} not shown; got {data[-400:]!r}")

    def quit(self, pid, master):
        os.write(master, b"q")
        self.assertEqual(self.wait_exit(pid, master), 0)

    def wait_exit(self, pid, master, timeout=10):
        end = time.monotonic() + timeout
        while time.monotonic() < end:
            if select.select([master], [], [], 0.05)[0]:
                try:
                    os.read(master, 4096)
                except OSError:
                    pass
            done, status = os.waitpid(pid, os.WNOHANG)
            if done:
                return os.waitstatus_to_exitcode(status)
        self.fail("the interface did not exit")

    def test_shows_the_bars_and_quits_on_q(self):
        pid, master = self.spawn()
        self.read_until(master, b"gps-gpd")
        os.write(master, b"q")
        self.assertEqual(self.wait_exit(pid, master), 0)

    def test_quits_on_ctrl_q(self):
        pid, master = self.spawn()
        self.read_until(master, b"gps-gpd")
        os.write(master, b"\x11")
        self.assertEqual(self.wait_exit(pid, master), 0)

    def test_the_footer_starts_with_the_name_and_ends_with_the_version(self):
        pid, master = self.spawn()
        data = self.read_until(master, VERSION)
        footer = data[data.rindex(b"gps-gpd"):]
        text = re.sub(rb"\x1b\[[0-9;?]*[A-Za-z]|\x1b\(B", b"", footer).strip()
        self.assertTrue(text.endswith(VERSION), text)
        os.write(master, b"q")
        self.assertEqual(self.wait_exit(pid, master), 0)

    def test_the_header_starts_with_the_brand_icon(self):
        pid, master = self.spawn()
        data = self.read_until(master, b"gps-gpd")
        self.assertIn(" \uf05b ".encode(), data)
        self.assertNotIn(b"(+)", data)
        os.write(master, b"q")
        self.assertEqual(self.wait_exit(pid, master), 0)

    def test_the_brand_is_an_ascii_tag_outside_utf8(self):
        pid, master = self.spawn(locale="C")
        data = self.read_until(master, b"gps-gpd")
        self.assertIn(b" (+) ", data)
        self.assertNotIn("\uf05b".encode(), data)
        os.write(master, b"q")
        self.assertEqual(self.wait_exit(pid, master), 0)

    def test_ascii_draws_the_ascii_tag_in_a_utf8_locale(self):
        pid, master = self.spawn(args=["--ascii"])
        data = self.read_until(master, b"gps-gpd")
        self.assertIn(b" (+) ", data)
        self.assertNotIn("\uf05b".encode(), data)
        os.write(master, b"q")
        self.assertEqual(self.wait_exit(pid, master), 0)

    def colours(self, **spawn):
        pid, master = self.spawn(**spawn)
        data = self.read_until(master, b"gps-gpd")
        os.write(master, b"q")
        self.assertEqual(self.wait_exit(pid, master), 0)
        return re.findall(rb"\x1b\[(?:[0-9;]*;)?[34](?:8;5;[0-9]+|[0-7])(?:;[0-9;]*)?m", data)

    def test_no_color_and_the_variable_draw_without_colours(self):
        self.assertTrue(self.colours())
        self.assertFalse(self.colours(args=["--no-color"]))
        self.assertFalse(self.colours(env={"NO_COLOR": "1"}))

    def test_requires_a_terminal(self):
        result = subprocess.run([BINARY], stdin=subprocess.DEVNULL, capture_output=True)
        self.assertEqual(result.returncode, 1)
        self.assertIn(b"an interactive terminal is required", result.stderr)

    def open_help(self, key=b"\x1bOP"):
        pid, master = self.spawn()
        self.read_until(master, b"gps-gpd")
        os.write(master, key)
        self.read_until(master, b"shortcuts")
        return pid, master

    def still_running(self, pid, master, delay=0.3):
        end = time.monotonic() + delay
        while time.monotonic() < end:
            if select.select([master], [], [], 0.05)[0]:
                os.read(master, 4096)
            if os.waitpid(pid, os.WNOHANG)[0]:
                return False
        return True

    def close_and_quit(self, pid, master, closing):
        os.write(master, closing)
        time.sleep(0.2)  # past the escape delay
        os.write(master, b"q")
        self.assertEqual(self.wait_exit(pid, master), 0)

    def test_f1_opens_the_shortcuts_and_esc_closes_them(self):
        pid, master = self.open_help()
        self.close_and_quit(pid, master, b"\x1b")

    def test_question_mark_opens_the_shortcuts_and_f1_closes_them(self):
        pid, master = self.open_help(b"?")
        self.close_and_quit(pid, master, b"\x1bOP")

    def test_q_in_the_shortcuts_closes_them_only(self):
        pid, master = self.open_help()
        os.write(master, b"q")
        self.assertTrue(self.still_running(pid, master))
        os.write(master, b"q")
        self.assertEqual(self.wait_exit(pid, master), 0)

    def test_the_close_button_closes_the_shortcuts(self):
        helper = os.path.join(os.path.dirname(BINARY), "test_help")
        result = subprocess.run([helper, "--close", "24", "80"], capture_output=True, check=True)
        y, x = (int(n) + 1 for n in result.stdout.split())
        pid, master = self.open_help()
        click = f"\x1b[<0;{x};{y}M\x1b[<0;{x};{y}m".encode()
        self.close_and_quit(pid, master, click)

    def test_the_configuration_binds_the_shortcuts(self):
        self.configure('[keybindings]\nquit = "x"\nhelp = "h"\n')
        pid, master = self.spawn()
        self.read_until(master, b"gps-gpd")
        os.write(master, b"h")
        self.read_until(master, b"shortcuts")
        os.write(master, b"h")
        os.write(master, b"q")
        self.assertTrue(self.still_running(pid, master))
        os.write(master, b"x")
        self.assertEqual(self.wait_exit(pid, master), 0)

    def test_shows_what_the_receiver_gives(self):
        self.daemon()
        self.plug("ttyUSB0")
        pid, master = self.spawn(columns=200)
        data = self.shown(master, b"48.856600 N", columns=200)
        for text in (b"ttyUSB0, 9600 baud", b"3D, GPS", b"2.352200 E", b"35.0 m",
                     b"41.5 km/h", b"84.4 deg (E)", b"2026-12-31 12:35:19 UTC",
                     b"8 used, 11 in view", b"1, up to 46 dB-Hz", b"HDOP 1.3, VDOP 2.1, PDOP 2.5", b"3D fix"):
            self.assertIn(text, data)
        self.quit(pid, master)

    def test_says_when_the_daemon_does_not_answer(self):
        pid, master = self.spawn(columns=200)
        data = self.read_until(master, b"Is it running?")
        self.assertIn(b"gps-daemon does not answer on " +
                      os.path.join(self.home.name, "gps-daemon.sock").encode(), data)
        self.assertIn(b"systemctl start gps-daemon.service", data)
        self.quit(pid, master)

    def test_says_when_there_is_no_receiver(self):
        self.daemon()
        pid, master = self.spawn(columns=200)
        data = self.read_until(master, b"no receiver")
        self.assertIn(b"No GPS receiver: gps-daemon is looking for one.", data)
        self.quit(pid, master)

    def test_says_when_the_receiver_has_no_fix(self):
        self.daemon()
        self.plug("ttyACM0", NO_FIX)
        pid, master = self.spawn(columns=200)
        data = self.shown(master, b"has no fix yet.", columns=200)
        self.assertIn(b"ttyACM0 has no fix yet.", data)
        self.assertIn(b"0 used, 3 in view", data)
        self.assertRegex(data, rb"Received.*none")
        self.assertIn(b"no fix", data)
        self.assertNotIn(b"Latitude", data)
        self.quit(pid, master)

    def test_says_why_a_device_cannot_be_opened(self):
        self.daemon()
        with open(os.path.join(self.devices, "ttyUSB0"), "w"):
            pass
        pid, master = self.spawn(columns=200)
        data = self.shown(master, b"gps-daemon cannot open", columns=200)
        self.assertIn(b"ttyUSB0: " + os.strerror(errno.ENOTTY).encode(), data)
        self.quit(pid, master)

    def test_follows_a_receiver_plugged_in_and_out(self):
        self.daemon()
        pid, master = self.spawn(columns=200)
        self.read_until(master, b"No GPS receiver")
        unplug = self.plug("ttyUSB0")
        self.shown(master, b"48.856600 N", columns=200)
        unplug()
        data = self.shown(master, b"No GPS receiver", columns=200)
        self.assertNotIn(b"48.856600 N", data)
        self.plug("ttyUSB1")
        data = self.shown(master, b"48.856600 N", columns=200)
        self.assertIn(b"ttyUSB1, 9600 baud", data)
        self.quit(pid, master)

    def test_keeps_the_fix_when_the_daemon_stops(self):
        daemon = self.daemon()
        self.plug("ttyUSB0")
        pid, master = self.spawn(columns=200)
        self.shown(master, b"48.856600 N", columns=200)
        daemon.terminate()
        daemon.wait()
        data = self.shown(master, b"gps-daemon: ", columns=200)
        self.assertIn(b"48.856600 N", data)
        self.quit(pid, master)

    def test_shows_a_daemon_started_after_the_interface(self):
        pid, master = self.spawn(columns=200)
        self.read_until(master, b"gps-daemon does not answer")
        self.daemon()
        self.shown(master, b"No GPS receiver", columns=200)
        self.quit(pid, master)

    # The cell in the middle of the map beside the fix, on 24 rows: where
    # the position is when the map is zoomed in and follows it.
    CENTRE = b"21;12"

    def click(self, master, cell=CENTRE):
        os.write(master, b"\x1b[<0;" + cell + b"M\x1b[<0;" + cell + b"m")

    def position_is_in_the_middle(self, master):
        """Clicks the middle of the map: the marker there tells the position
        in a bubble, which another click hides."""
        self.click(master)
        try:
            self.shown(master, b" Position ", timeout=1)
        except AssertionError:
            return False
        self.click(master, b"3;3")
        return True

    def test_shows_a_map_that_follows_the_position(self):
        self.daemon()
        pid, master = self.spawn(columns=100)
        data = self.shown(master, b"no position")
        self.assertIn(b" Map ", data)
        self.plug("ttyUSB0")
        data = self.shown(master, b"following the position")
        self.assertNotIn(b"not following", data)
        self.assertIn(b"48.856600 N", data)
        self.quit(pid, master)

    def test_there_is_no_map_while_the_daemon_does_not_answer(self):
        pid, master = self.spawn(columns=100)
        data = self.shown(master, b"Is it running?")
        self.assertNotIn(b" Map ", data)
        self.quit(pid, master)

    def test_zooming_in_centres_the_map_on_the_position(self):
        self.daemon()
        self.plug("ttyUSB0")
        pid, master = self.spawn(columns=100)
        self.shown(master, b"following the position")
        # The whole world has Paris above its middle.
        self.assertFalse(self.position_is_in_the_middle(master))
        os.write(master, b"++")
        self.assertTrue(self.position_is_in_the_middle(master))
        os.write(master, b"=-_")
        self.assertTrue(self.position_is_in_the_middle(master))
        os.write(master, b"0")
        self.assertFalse(self.position_is_in_the_middle(master))
        self.shown(master, b"following the position")
        self.quit(pid, master)

    def test_the_wheel_zooms_the_map(self):
        self.daemon()
        self.plug("ttyUSB0")
        pid, master = self.spawn(columns=100)
        self.shown(master, b"following the position")
        os.write(master, b"\x1b[<64;5;5M\x1b[<64;5;5M")
        self.assertTrue(self.position_is_in_the_middle(master))
        os.write(master, b"\x1b[<65;5;5M\x1b[<65;5;5M")
        self.assertFalse(self.position_is_in_the_middle(master))
        # Beside the map the wheel does nothing.
        os.write(master, b"\x1b[<64;60;5M\x1b[<64;60;5M")
        self.assertFalse(self.position_is_in_the_middle(master))
        self.quit(pid, master)

    def test_moving_the_map_stops_following_and_f_follows_again(self):
        self.daemon()
        self.plug("ttyUSB0")
        pid, master = self.spawn(columns=100)
        self.shown(master, b"following the position")
        os.write(master, b"+++")
        for arrow in (b"\x1bOC", b"\x1bOD", b"\x1bOA", b"\x1bOB"):
            os.write(master, arrow * 3)
            self.shown(master, b"not following the position")
            if arrow == b"\x1bOC":
                self.assertFalse(self.position_is_in_the_middle(master))
            os.write(master, b"f")
            data = self.shown(master, b"following the position")
            self.assertNotIn(b"not following", data)
        self.assertTrue(self.position_is_in_the_middle(master))
        # f stops following too: the map stays where it is.
        os.write(master, b"f")
        self.shown(master, b"not following the position")
        self.assertTrue(self.position_is_in_the_middle(master))
        self.quit(pid, master)

    def test_a_narrow_terminal_shows_the_map_under_the_fix(self):
        self.daemon()
        self.plug("ttyUSB0")
        pid, master = self.spawn(rows=30, columns=60)
        data = self.shown(master, b"following the position", columns=60, rows=30)
        self.assertIn(b"48.856600 N", data)
        self.assertLess(data.index(b"48.856600 N"), data.index(b" Map "))
        self.quit(pid, master)

    def test_a_terminal_too_small_for_the_map_shows_the_fix(self):
        self.daemon()
        self.plug("ttyUSB0")
        pid, master = self.spawn(rows=20, columns=60)
        data = self.shown(master, b"48.856600 N", columns=60, rows=20)
        self.assertNotIn(b" Map ", data)
        # The keys of the map are harmless there.
        os.write(master, b"+-0f\x1bOC")
        self.shown(master, b"48.856600 N", columns=60, rows=20)
        self.quit(pid, master)

    def test_m_shows_the_map_alone(self):
        self.daemon()
        self.plug("ttyUSB0")
        for rows, columns in ((24, 100), (20, 60)):
            pid, master = self.spawn(rows=rows, columns=columns)
            self.shown(master, b"48.856600 N", columns=columns, rows=rows)
            os.write(master, b"m")
            data = self.shown(master, b"following the position", columns=columns, rows=rows)
            self.assertIn(b" Map ", data)
            self.assertNotIn(b"Latitude", data)
            self.assertIn(b"3D fix", data)
            # The map takes the keys and the wheel over the whole width.
            os.write(master, b"\x1b[<64;55;5M\x1bOC")
            self.shown(master, b"not following the position", columns=columns, rows=rows)
            os.write(master, b"fm")
            self.shown(master, b"48.856600 N", columns=columns, rows=rows)
            self.quit(pid, master)

    def test_the_keys_of_the_map_come_from_the_configuration(self):
        self.configure('[keybindings]\nzoom_in = "i"\nzoom_out = "o"\n'
                       'zoom_reset = "w"\nfollow = "c"\npan_left = "a"\n'
                       'pan_right = "d"\npan_up = "e"\npan_down = "s"\n')
        self.daemon()
        self.plug("ttyUSB0")
        pid, master = self.spawn(columns=100)
        self.shown(master, b"following the position")
        # The default keys do nothing any more.
        os.write(master, b"++\x1bOC")
        data = self.shown(master, b"following the position")
        self.assertNotIn(b"not following", data)
        self.assertFalse(self.position_is_in_the_middle(master))
        os.write(master, b"iii")
        self.assertTrue(self.position_is_in_the_middle(master))
        for key in (b"a", b"d", b"e", b"s"):
            os.write(master, key * 3)
            self.shown(master, b"not following the position")
            os.write(master, b"c")
            data = self.shown(master, b"following the position")
            self.assertNotIn(b"not following", data)
        os.write(master, b"o")
        self.assertTrue(self.position_is_in_the_middle(master))
        os.write(master, b"w")
        self.assertFalse(self.position_is_in_the_middle(master))
        self.quit(pid, master)

    def test_the_shortcuts_list_the_keys_of_the_map(self):
        self.configure('[keybindings]\nfollow = ["c", "F5"]\n')
        pid, master = self.spawn(rows=30, columns=100)
        self.read_until(master, b"gps-gpd")
        os.write(master, b"?")
        data = self.shown(master, b"Zoom the map in", rows=30)
        for text in (b"+ / =", b"- / _", b"Zoom the map out", b"Show the whole world again",
                     b"c / F5", b"Follow the position or not",
                     b"Show the map alone or not", b"Move the map west",
                     b"Move the map east", b"Move the map north", b"Move the map south"):
            self.assertIn(text, data)
        os.write(master, b"\x1b")
        self.quit(pid, master)

    def test_an_invalid_configuration_stops_before_the_interface(self):
        self.configure("[colours]\n")
        pid, master = self.spawn()
        self.read_until(master, b"colours: unknown configuration table")
        self.assertEqual(self.wait_exit(pid, master), 1)


if __name__ == "__main__":
    unittest.main()

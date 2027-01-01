# gps-gpd

[![ci](https://github.com/goabonga/gps-gpd/actions/workflows/ci.yml/badge.svg)](https://github.com/goabonga/gps-gpd/actions/workflows/ci.yml)
[![Release](https://img.shields.io/github/v/release/goabonga/gps-gpd)](https://github.com/goabonga/gps-gpd/releases)
[![License: MIT](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)

Terminal display of the position a GPS receiver gives, on a world map and in
figures, read by a daemon that finds the receiver among the serial devices.

## Requirements

- a C11 compiler (gcc or clang) and a C++11 compiler (g++ or clang++);
- [ctui](https://github.com/goabonga/ctui) >= 0.2.0, ncursesw, json-c and
  toml11, found with `pkg-config`;
- Python 3 for the daemon and interface tests.

`gps-daemon` needs a C11 compiler and Linux only.

## Usage

```bash
gps [--socket PATH] [--interval SECONDS] [--ascii] [--no-color]
gps --help
gps --version
gps --dump-config
gps --check-config
```

`gps` shows what the receiver read by `gps-daemon` gives: the device and the
rate of its line, the fix (in two or three dimensions, and its quality), the
latitude and the longitude in degrees, the altitude in metres, the speed in
kilometres per hour, the course in degrees and as a wind, the date and the
time in UTC, the satellites used and in view, those received with their best
signal, and the dilution of precision. A receiver seldom gives all of it:
what it does not give is not shown. `gps` asks the daemon again every second.

A world map shows where the receiver is. It can be zoomed in and out, with
the keys or the mouse wheel, and moved with the arrows. Zoomed in, it stays
centred on the position as the receiver moves; moving the map stops
following the position, until `f` follows it again. A click on the position
tells its coordinates. The map is the coastline that comes with ctui: it
needs no network, and stops at the scale of a country. A terminal too small
for the map shows the figures alone.

`m` shows the map alone, over the whole screen, and the figures again. The
world is then as wide as the screen, which cuts it near the poles: the up and
down arrows show the rest.

The satellites in view are those the receiver expects above it; those
received are the ones it hears. It needs four of them for a position, with
signals of some 30 dB-Hz or more: with fewer or weaker ones, move the antenna
outdoors or to a window, with a clear view of the sky, and leave it there for
several minutes.

Without a position, `gps` says why: the daemon does not answer, there is no
receiver, a device cannot be opened, a device is still listened to, or the
receiver has no fix yet. It keeps asking, so that a receiver plugged in later
or a daemon started later shows up by itself; when a running daemon stops
answering, what it last said stays shown.

| Option | Meaning |
| --- | --- |
| `--socket PATH` | ask the daemon listening on `PATH` instead of `$GPS_GPD_SOCKET`, or `/run/gps-gpd/gps-daemon.sock` when it is unset |
| `--interval SECONDS` | ask the daemon every `SECONDS`, from 0.1 to 3600 (1 by default) |
| `--ascii` | keep the interface to ASCII characters, for a font without the other ones |
| `--no-color` | run the interface without colours, as the `NO_COLOR` environment variable does |

These options go before `--help`, `--version`, `--dump-config` and
`--check-config`.

## The daemon

`gps-daemon` finds a GPS receiver among the serial devices of the machine,
reads the NMEA 0183 sentences it writes and serves what they say on a Unix
socket: the position, the altitude, the speed and the course over the ground,
the time, the quality of the fix, the satellites used, in view and received,
the best of their signals and the dilution of precision, as far as the
receiver gives them. It does not need gpsd, and must not share a receiver
with it.

```bash
gps-daemon [--socket PATH] [--device PATH] [--baud RATE] [--scan DIRECTORY]
gps-daemon --help
gps-daemon --version
```

| Option | Meaning |
| --- | --- |
| `--socket PATH` | listen on `PATH` instead of `$GPS_GPD_SOCKET`, or of `/run/gps-gpd/gps-daemon.sock` when the variable is not set |
| `--device PATH` | read the device `PATH` and no other, instead of looking for a receiver |
| `--baud RATE` | listen at `RATE` bits per second only: 4800, 9600, 19200, 38400, 57600, 115200, 230400, 460800 or 921600 |
| `--scan DIRECTORY` | look for the devices in `DIRECTORY` instead of `/dev` |

Without `--device`, the daemon looks for the devices of the USB receivers,
`ttyUSB*` and `ttyACM*`, in the order of their names. It opens each one read
only and listens to it for two seconds at 9600, 4800, 38400, 115200, 57600
then 19200 bits per second: the first device that writes a whole sentence
with the right checksum is the receiver, and a device that writes none is
left alone for 30 seconds. Listening sets the rate of the line of the device:
when another serial device must not be touched, or when the receiver is on
another kind of port (`/dev/ttyS0`, `/dev/ttyAMA0`, `/dev/rfcomm0`), name the
receiver with `--device`.

A receiver plugged in after the daemon started is found at once. One that is
unplugged, or that writes no sentence for five seconds, is let go and looked
for again; a named device is waited for in the same way. A receiver that has
no fix yet is read all the same: the daemon then serves what it says, without
a position.

The daemon must be allowed to read the device: on Arch Linux the serial
devices belong to the group `uucp`, on Debian and Ubuntu to `dialout`. It
says on the standard error which device it reads, loses or cannot open.

The socket is created with the permissions `0660` and removed when the daemon
stops on `SIGINT` or `SIGTERM`. The daemon exits with 0 when stopped, 1 when
it cannot listen on its socket and 2 for a bad command line.

### The service

`make install` also installs `gps-daemon.service` and the system user
`gps-gpd` it runs as, without any privilege but the group of the serial
devices, `uucp`. Create the user, then start the daemon now and at every
boot:

```bash
sudo systemd-sysusers
sudo systemctl enable --now gps-daemon.service
```

The socket belongs to the group `gps-gpd`: add the users who run `gps` to it,
then log in again.

```bash
sudo usermod -aG gps-gpd "$USER"
```

To name the receiver or its rate, change the command of the service with a
drop-in, `sudo systemctl edit gps-daemon.service`:

```ini
[Service]
ExecStart=
ExecStart=/usr/bin/gps-daemon --socket /run/gps-gpd/gps-daemon.sock --device /dev/ttyUSB0 --baud 4800
```

Where the serial devices belong to another group than `uucp`, give it to the
service in the same way:

```ini
[Service]
SupplementaryGroups=dialout
```

`journalctl -u gps-daemon.service` shows which device the daemon reads, loses
or cannot open.

## Keys

| Default keys | Action |
| --- | --- |
| `F1`, `?` | show the keyboard shortcuts |
| `Esc` | close the keyboard shortcuts |
| `q`, `Ctrl+Q` | quit |
| `+`, `=` | zoom the map in |
| `-`, `_` | zoom the map out |
| `0` | show the whole world again |
| `f` | follow the position, or stop following it |
| `m` | show the map alone, or the figures again |
| `Left`, `Right`, `Up`, `Down` | move the map west, east, north, south |

The keys can be changed in the [configuration](#configuration).

## Configuration

gps reads `$XDG_CONFIG_HOME/gps-gpd/config.toml` (by default
`~/.config/gps-gpd/config.toml`) when it exists. Values left out keep their
defaults; an invalid file stops gps with a message.

```bash
mkdir -p ~/.config/gps-gpd
gps --dump-config > ~/.config/gps-gpd/config.toml   # start from the defaults
gps --check-config                                  # validate the file
```

`[keybindings]` binds each action (`help`, `quit`, `zoom_in`, `zoom_out`,
`zoom_reset`, `follow`, `fullscreen`, `pan_left`, `pan_right`, `pan_up`, `pan_down`) to a
shortcut or to a list of up to four: a printable character (`q`, `?`), `Ctrl+A` to `Ctrl+Z`, `F1`
to `F24`, `Up`, `Down`, `Left`, `Right`, `Home`, `End`, `PageUp`, `PageDown`,
`Enter`, `Tab`, `Space`, `Backspace` or `Delete`. An empty list disables an
action, except `quit`; a key cannot be bound to two actions.

`[theme]` sets the colours (`foreground`, `background`, `bar`, `dark`, `soft`,
`inactive`, `text`, `green`, `red`, `yellow`, `info`, `green_bright`,
`yellow_bright`, `red_bright`, `accent`, `cyan`, `black`), each as an
xterm-256 index (`-1` is the terminal default), a colour name (`red`,
`bright_blue`, `default`) or `#RRGGBB`.

[examples/config.toml](examples/config.toml), installed as
`$(PREFIX)/share/doc/gps-gpd/config.toml`, lists every setting with its
default value.

## Build

```bash
make
./build/gps --version
./build/gps-daemon --version
```

`make` builds `gps` and `gps-daemon`.

`make install` installs the programs under `$(PREFIX)/bin` (default
`/usr/local`), the service under `$(PREFIX)/lib/systemd/system`, the system
user under `$(PREFIX)/lib/sysusers.d`, the manual pages under
`$(PREFIX)/share/man`, the example configuration under
`$(PREFIX)/share/doc/gps-gpd` and the licence under
`$(PREFIX)/share/licenses/gps-gpd`, honouring `DESTDIR`; `man ./doc/gps.1` and
`man ./doc/gps-daemon.8` read them from the sources.
`make uninstall` removes the files `make install` put there.

`make help` lists the targets and the build options.

## Tests

```bash
make test
```

The unit tests run with AddressSanitizer and UndefinedBehaviorSanitizer;
pass `SANITIZE=` to disable them on platforms that reject them.
The daemon tests need no receiver: they run `gps-daemon` on a scratch
directory where pseudo-terminals stand for the serial devices, and write the
sentences of a receiver on them. The interface tests drive `gps` in a
pseudo-terminal against a daemon run that way.
`make test` also stages `make install` and checks what it ships.

## Code quality

```bash
make format-check   # clang-format
make lint           # clang-tidy
make format         # apply clang-format
```

## Contributing

See [CONTRIBUTING.md](CONTRIBUTING.md).

## License

[MIT](LICENSE)

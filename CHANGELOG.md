# Changelog

All notable changes to this project are documented in this file.
The format is based on [Keep a Changelog](https://keepachangelog.com/).

## [0.2.0] - 2027-01-01

### Added

- define the frames and the encoding of the socket (`9a10463`)
- read the NMEA 0183 sentences of a receiver into a fix (`b3593ed`)
- carry the device and the fix of the receiver in a snapshot (`5f9bdeb`)
- serve the latest snapshot on a Unix socket (`9770ec4`)
- ask the daemon for its latest snapshot (`be98b0c`)
- find a receiver among the serial devices and read it (`40b43c5`)
- add gps-daemon finding the receiver and serving its fix (`3549a48`)
- **ui**: show the receiver and its fix as gps-daemon reports them (`c8206df`)
- **ui**: show the position of the receiver on a world map (`6e9d538`)
- count the satellites a receiver hears and their signal (`e72ebab`)
- **ui**: show how many satellites are received and their best signal (`798ff63`)
- **ui**: show the map alone over the whole screen with a key (`0204bd9`)

## [0.1.0] - 2027-01-01

### Added

- add the gps cli printing its version, built with make (`8542fbb`)
- **ui**: open the gps interface between the ctui tab and status bars (`027fc48`)
- **ui**: show the keyboard shortcuts on F1 in a closable dialog (`8e1b9ca`)
- **config**: read the keybindings and the theme from config.toml (`7107a1a`)
- **ui**: show a brand icon alone in the header (`76ae1cb`)
- **cli**: add the --ascii and --no-color options (`fb0f7d5`)

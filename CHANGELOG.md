# Changelog

## [Unreleased]

### Added

- The common base of the nodes, copied from NEXUSWAVE-FIRMWARE: settings that are kept, identity and status, signed updates by direct package or from GitHub (both off by default) and rollback, with tests on a simulated node (`docs/NODE_BASICS.md`). Nothing has been tried on hardware.
- Build workflow that packs the ESP32-P4 image unsigned (candidate chip; no network is brought up and it has not run on a board).

## [0.0.2] - First release

- README (eight languages): states the interlock state machine and the simulated power sequence, which drive nothing. The repository structure figure lists the folders the repository has now.
- A power sequence for the transmitter, with numbers only: cooling, supply and drive come on in that order and go off in the reverse order, each step after a configured delay.
- An inhibit that refuses new starts and stops a running transmitter in order; an open interlock, stale telemetry or an active alarm cuts the drive and the supply at once and latches a fault that only an authorised reset on a good chain clears, after the cooling has finished.
- A restart lockout after the drive has been on, so the next start waits the configured time.
- The sequence timings are read from `config/sequence.conf`; the parser refuses missing, unknown, repeated, non-numeric and inconsistent values.
- Host tests for the start and stop order and its exact times, refused starts, trips while starting and running, the inhibit, an interlock opening during a stop, the wrap-around of the time counter, the parser and the shipped file.
- Host tests of the exact time limits and the failure paths: every start and stop boundary to the millisecond, zero delays, each refusal on its own, each trip cause while starting and running, the latched fault and its reset conditions, the restart lockout (with and without the drive having come on), the inhibit paths, the wrap-around of the time counter at each limit, the number and structure checks of the sequence file, and the truth table of the interlocks and the simple enable control.
- The project manifest states its level of evidence (`evidence`: `none`, nothing has been shown to work on a bench or in use) and whether the repository depends on hardware (`hardware_bound`: `true`).

### Changed

- The banner has the same composition as in the sister ecosystem: the emblem on the left, the name, the group and the technologies.
- The name and e-mail of the author are now in the file headers and in an author section of the README in the eight languages.
- The shared validator requires `evidence` and `hardware_bound` in the project manifest.
- The workflows use the newer pinned versions of the actions they call.

## [0.0.1]

- Repository skeleton: manifest, documentation in eight languages, shared checks and CI.
- Transmitter telemetry, alarms and authorised control node: first minimal structure with its tests.

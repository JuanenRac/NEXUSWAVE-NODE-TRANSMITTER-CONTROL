# Changelog

## [Unreleased]

## [0.0.6] - FM frequency of the simulated transmitter and safer updates

- New order `transmitter.frequency.set`: the FM frequency of the simulated transmitter (87.5 to 108 MHz), refused with power control or the simulation off. No transmitter is driven.
- Project manifest: maturity `functional`, shown by the README files and the banner. Tried with automated tests and simulation, not on real hardware.

## [Unreleased]

- Shared project tool: `ctest` runs with `--no-tests=error`, so a test build that registers no test fails instead of passing.
- The changelog is no longer merged with `merge=union`, which left entries repeated or in the wrong section.
- Common base copied from NEXUSWAVE-FIRMWARE: with `update_github` on, a button of the web panel looks for a newer release on GitHub at once and says how it went, in eight languages. Host tests only.
- No update and no roll back starts while the node says that a restart would cut something.
- Web panel of the node: every password field has a button that shows what is typed and hides it again.

- Test: through the link itself, the reserve power timetable never acts while the server link is ticked, takes its step only after the delay without it, and gives the server back at once when it returns.

## [0.0.5] - Reserve power timetable of the node

- The power timetable of the node is now a reserve: the server rules while it is there, and the timetable acts only after the server has been gone for `power_fallback_delay_s` (300 s), by the criterion of `power_fallback` (the link with the broker by default). The panel says who decides the power. The chip drives the timetable also with no server at all. Simulation only, tried on a PC.
- Common base copied from NEXUSWAVE-FIRMWARE: confirmation for a function that puts a warning on air, and the two settings above.

- Own power timetable of the node, in simulation and off as delivered (`power_schedule`, `power_slots`, `power_utc_offset_min`): each step is taken once, within the maximum of the node, and waits with a fault, mute or an open interlock. The panel shows whether it is followed. Nothing switches RF on. Tried on a PC, not on a board.
- Common base copied from NEXUSWAVE-FIRMWARE: the settings of the web panel are grouped by area, with names in eight languages and lists for what is on or off.

## [0.0.4] - Secure web panel, broker link and package updates

- With the interlock open the node takes no power order above 0 W (`interlock_open`), a lower one included, whatever the server asks; a test covers it.
- New order `transmitter.power.set` (`{"power_w": n}`) with its answer. Off from the factory (`set power_control 1`), and the node's own `set max_power_w <watts>` wins over whatever is asked: without it no order is taken. Fault, open interlock and mute come first (only a lower power is taken). Only the simulated transmitter has a setpoint; with the simulation off the order is refused, and nothing switches RF on.
- Simulated readings: the frequency, the power setpoint and maximum of the node, and the interlock, mute and fault states; new modes `sim interlock` and `sim mute`. A critical alarm is latched until a mode is chosen again. The values follow the setpoint.
- The simulation can be switched on and off from the web panel by the signed-in administrator (`set panel_sim 0` closes it). The server takes `transmitter.status`.
- README (eight languages): the sections on what the repository does today and the number of automated tests are up to date.
- CI: a push starts the workflows only on `main`, so a pull request is no longer checked twice.
- SIMULATED transmitter readings (forward and reflected power, SWR, temperatures, supply voltage, drain current, consumption), off at every start and switched on from the serial port with `sim normal`, `swr`, `hot`, `supply` or `tx_off`. Limits in `config/readings.conf`; a reading out of them raises an alarm over MQTT. Shown in the web panel, marked as simulated, and published as `transmitter.status` when a period is set (the server does not take that type yet). Nothing is measured and no order switches RF on. Host tests; not run on a board.
- Common base copied from NEXUSWAVE-FIRMWARE: the web panel has a section with the readings and a new look in white, silver and blue.
- Common base copied from NEXUSWAVE-FIRMWARE: the MQTT link can publish the readings of a node, off by default (`mqtt readings <ms>` on the serial port). This node measures nothing on the chip yet, so it publishes no reading.

## [0.0.3] - Secure web panel, broker link and package updates

- Common base copied from NEXUSWAVE-FIRMWARE: a package sent to the node arrives through the web panel (HTTPS, signed in) and the plain HTTP port 80 is gone; the address of the broker (`mqtt_uri`) is changed on the serial port only.
- Common base copied from NEXUSWAVE-FIRMWARE: a web panel over HTTPS, off by default, with a password set on the serial port and no factory password (status, settings, pin map, restart, eight languages), and the pin map of the board with every pin marked as not confirmed. Compiled, not run on a board.
- MQTT link of the common base (copied from NEXUSWAVE-FIRMWARE): capabilities, heartbeat and health reports, and orders checked (topic, envelope, destination, time limit), carried out once and answered with `ack`, `nack`, `done` or `failed`. TLS and an account are required unless `mqtt plaintext 1` or `mqtt anonymous 1` (serial port). New setting `ntp_server`, empty by default. The ESP32 client has not run on a board.
- The chip has no path to a transmitter: `transmitter.start` and `transmitter.stop` are refused (`no_transmitter_adapter`), and nothing switches RF on. The node takes `identify` and `restart`.
- CodeQL workflow: newer pinned version of the CodeQL action.
- Common base of the nodes, copied from NEXUSWAVE-FIRMWARE: a node can add its own commands to the serial console.
### Changed

- Project manifest: `evidence` is now `simulator`, from `tests/test_transmitter.cpp` (the supervisor on simulated adapters with injected faults, `ctest`). The maturity does not change; nothing has run on hardware.
- The project manifest and the texts of the README files (eight languages) describe what the repository does today in place of calling it a skeleton.

- README (eight languages): the quick facts give the number of automated tests. The list of repositories includes NEXUSWAVE-IOS.
- README in eight languages brought up to date with what is on `main`, generated from NEXUSWAVE-DOCS.

- README (eight languages): describe the answers to the orders of the server; the firmware receives none. The repository structure figure is up to date.
### Added

- Supervision of a third-party transmitter (`core/transmitter_supervisor.hpp`), in simulation: states unknown, off, starting, on, stopping and fault; a start in two steps with a time limit, off by default; a stop always taken; time limits for the start, the stop and the link; no start order after a fault, a lost link or a restart of the node. Settings in `config/transmitter.conf`. The orders from the server are not connected to it yet.
- An adapter interface for the control path and simulated dry-contact, serial, SNMP and HTTP adapters with injected faults, using invented messages: no protocol of any manufacturer. Host tests only.
- Orders from the server (`core/commands.hpp`): ACK or NACK, then done or failed; expiry and repeated requests; starting needs a local permission that is off by default. Simulated sequence only, host tests.
- The common base of the nodes, copied from NEXUSWAVE-FIRMWARE: settings that are kept, identity and status, signed updates by direct package or from GitHub (both off by default) and rollback, with tests on a simulated node (`docs/NODE_BASICS.md`). Nothing has been tried on hardware.
- Build workflow that packs the ESP32-P4 images unsigned, one per chip revision family (not run on a board).
- Waveshare ESP32-P4-ETH: Ethernet through its IP101 PHY with DHCP or a fixed address, settings changed on the serial port, a self-test that needs the PHY to answer, and the two ways of updating wired in (both off by default). Steps to write the board in `docs/FLASHING.md`. Not tried on the board.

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

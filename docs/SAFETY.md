# Safety

Power is refused unless the external interlock chain is closed, telemetry is fresh and no alarm is active. A fault needs an authorised reset. The physical protection remains the authority.

## Power sequence (simulation, numbers only)

The sequence commands three flags: cooling, supply and drive. Nothing here drives a device or transmits.

- Start: cooling first; the supply after `cooling_lead_ms`; the drive after the supply has been on `supply_settle_ms`.
- Ordered stop (operator stop or inhibit): the drive goes off at once; the supply after `supply_hold_ms`; the cooling after `cooling_overrun_ms`, both counted from the stop.
- Trip (interlock chain open, telemetry stale or alarm active, while starting or running): the drive and the supply go off at once, the cooling runs on for `cooling_overrun_ms`, and the fault stays latched. It is cleared only by an authorised reset, on a good chain, once the cooling has stopped.
- If the chain opens during an ordered stop, the supply goes off at once instead of waiting for its hold time.
- Inhibit: no start is accepted while it is set; a running or starting transmitter is stopped in order, without a fault.
- Restart lockout: after the drive has been on, a new start is refused until `restart_lockout_ms` have passed since it went off.
- Times are milliseconds from a free-running counter and survive its wrap-around.

The timings live in `config/sequence.conf`, which has no hidden defaults. The values shipped are starting numbers for the simulation, not taken from any transmitter, and nothing has been tried on real equipment.

## Third-party transmitters (simulation)

The rules for a transmitter with its own sequencing (confirmed start, remote start off by default, time limits, never an automatic power-on) are in `docs/TRANSMITTER_INTERFACES.md`.

## Orders from the server

`core/commands.hpp` answers the orders `identify`, `restart`, `transmitter.start` and `transmitter.stop` of a `node.command` message with `ack` or `nack`, and then `done` or `failed`, as a `node.command.result` message. An expired order is refused; a repeated `request_id` is answered as before and not carried out again. Starting needs the order and the local permission for remote control, off unless set, and the same interlocks and inhibit as any start; stopping is always taken. It commands the simulated sequence only: the firmware does not receive orders yet.

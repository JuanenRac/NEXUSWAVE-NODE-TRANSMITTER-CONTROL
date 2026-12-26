# Transmitter interfaces

No interface of a real transmitter is defined yet. Each compatible model will need its own record and an adapter written from the manufacturer's documentation.

## Adapter

`core/transmitter_adapter.hpp` is all the node asks of a control path:

- `send(start | stop)`: true when the path took the order. It does not say that the transmitter acted, and false does not say that it did not.
- `read()`: off, on, fault or **unknown**, and whether the transmitter's own selector allows remote orders. Anything doubtful (no answer, damaged answer, refusal, contradictory contacts) is unknown, never off.

The calls must not block. A real adapter must report unknown once its last answer is old.

## Simulated adapters

`core/simulated_adapters.hpp` has one for each typical kind of path, all driving a made-up transmitter. The frames, object names and requests are invented for the tests: they are not SNMP, a serial protocol or a web interface of any product, and they open no port, socket or relay.

| Path | What is particular to it | Faults that can be injected |
|---|---|---|
| Dry contacts | Pulse outputs; separate "on" and "off" status contacts; no acknowledgement | Cut cable, welded contact, pulses that do not arrive |
| Serial | Text frames with a checksum | No reply, reply lost, damaged frame, refusal |
| SNMP | Get and set of numbered values | No reply, reply lost, value out of range, set refused |
| HTTP | Status codes and a short body | No reply, reply lost, server error or cut body, 401 |

The transmitter itself can be in local mode, report a fault or ignore orders.

## States and orders

`core/transmitter_supervisor.hpp` keeps one of: unknown, off, starting, on, stopping, fault.

- Start takes two steps: `request_start` gives a code, and `confirm_start` with that code, within `confirm_timeout_ms`, sends the order once. The code is used up by any answer. It prevents mistakes; it is not a credential, and who may order is decided by the caller.
- A start needs `remote_start = on`, authority, good interlocks, a transmitter that says now that it is off, and its selector on remote.
- `confirm_start` is the only place that sends a start. It is not retried, and nothing starts the transmitter again after a fault, a fault reset, a lost link, a return of the link or a restart of the node.
- Stop needs no confirmation and is sent in any state.
- Not reporting on within `start_timeout_ms` sends a stop and latches a fault. Not reporting off within `stop_timeout_ms` latches a fault. While stopping the stop is repeated, and while in fault it is repeated if the transmitter says it is on.
- While starting or on, a reported fault, a bad interlock chain or a link without a usable reading for `link_timeout_ms` sends a stop and latches a fault. This takes the station off the air when only the control link fails.
- A transmitter switched on or off by other means is shown as it is.
- A fault is left only by an authorised reset, with good interlocks and the transmitter saying it is off.

The settings are in `config/transmitter.conf`, without hidden defaults.

## Not done

- No real adapter, no electrical interface and no run on the board.
- The orders of a `node.command` message still act on the simulated power sequence only. Connecting them here needs a way to carry the confirmation step, which the message contract does not have.

## Simulated readings

The node has no adapter, so it has nothing to measure. To try the panel, the alarms and the MQTT messages, `sim normal` on the serial port switches on made-up readings: `swr`, `hot` and `supply` put one of them out of its limits, `tx_off` shows the transmitter off, `sim off` ends it, and a restart ends it too. The limits are in `config/readings.conf`, built into the image. Everything that leaves the node is marked: the panel shows a warning, the telemetry carries `simulated`, the alarm codes begin with `sim_` and their message with `Simulated:`. No frame or order of a transmitter is involved.

## Power setpoint and readings (simulation only)

No transmitter is driven: there is no protocol of any manufacturer here. The order `transmitter.power.set` (`{"power_w": 250}`) acts on the simulated transmitter so that the server, Studio and the panel can be tried. It never switches RF on. The order `transmitter.frequency.set` (`{"frequency_mhz": 98.5}`, 87.5 to 108) does the same for the FM frequency of the simulated transmitter, with power control on and the simulation on; it is kept until the node restarts.

| Answer | Meaning |
|---|---|
| `ack`, then `done` `simulated` | the setpoint of the simulation changed |
| `done` `limited_to_node_maximum` | the node applied its own `max_power_w` |
| `nack` `power_control_off` | `set power_control 1` is missing (off from the factory) |
| `nack` `no_node_maximum` | `set max_power_w <watts>` is missing |
| `nack` `no_transmitter_adapter` | the simulation is off: nothing to set |
| `nack` `fault`, `muted` | the node is held; only a lower power is taken |
| `nack` `interlock_open` | the interlock is open: only 0 W is taken, whatever the server asks |

To try it: `set power_control 1`, `set max_power_w 300`, restart the node, and switch the simulation on (`sim normal` or the panel). Readings reach the server with `mqtt readings 2000` on the serial port: forward and reflected power, SWR, temperatures, supply voltage, drain current, consumption, frequency, setpoint, maximum, interlock, mute and fault, all marked as simulated. A critical alarm stays latched until a simulation mode is chosen again.

## Power timetable in reserve (simulation only)

For a transmitter that has to keep changing its power by the hour when there is no server. **While the server is there, the server rules**; the timetable of the node acts only when the server has been gone for a set time. Off as delivered: `set power_schedule 1`, `set power_slots 07:00=300,23:00=100` (at most 12 steps) and, for local time, `set power_utc_offset_min 60`; also in the web panel, used from the next start. It needs `power_control`, `max_power_w`, the time of day (`ntp_server`) and, while there is no adapter, the simulation.

| Setting | Default | When the server counts as gone |
|---|---|---|
| `power_fallback` | `link` | `link`: the node is not connected to the broker. `silent`: no order of the server has arrived, connected or not |
| `power_fallback_delay_s` | `300` | only after this long (60 to 86400). It also runs from the start of the node |

- With `link`, a server that is down while its broker stays up is not noticed: use `silent` for that, knowing that a server that has nothing to say counts as gone too.
- When the server is heard again it rules at once; the node keeps the power it has until the server orders another.
- When the node takes over, it takes the step of that moment, never above `max_power_w`. Before the first step of a day the last one of the day before is valid. Summer time is not applied by itself.
- A step that would raise the power with a fault or mute, or give power with the interlock open, waits and is taken when it may.
- The panel says who decides the power now (the server, the server while the node waits, or the node) and what the timetable is doing.

# Reactive suspension bench prototype

This is a separate firmware build. It does not replace the existing firmware or
write its saved settings. In the Android app, choose **Open Prototype Controls**
on the dashboard. Connection, calibration and arming are on the prototype
dashboard; Drive Mode, inversion and servo tests are on Tuning. Disconnect before
returning to the legacy app. Prototype Garage remembers successfully connected
boards on the app device and supports local names, removal, and reconnection.
It is separate from the legacy Garage and its backups; it does not transfer
board settings. Other legacy screens are not connected to the prototype.

Build from the repository root:

```sh
pio run -d firmware/prototype -e prototype
```

The prototype assumes the MPU6050 arrow points right and the chip faces up. It
uses GPIO 21/22 for I2C and GPIO 25/26/17/18 for front-left, front-right,
rear-left, and rear-right servos. Servo commands are centered at 90 degrees,
with reactive motion up to 45 degrees either way. Ride height can move the
position anywhere within 0–180 degrees, using the existing 1000–2000
microsecond convention. Actual servo movement depends on the servo and linkage.

## Ride height and trim

Ride height runs from 0 to 100, with 50 as center; each step is 1.8 degrees.
Higher values raise the body. Each corner also has a leveling trim of -15 to
+15 degrees, adjusted in the app in 3-degree steps. A corner's height plus trim is limited to 90 degrees from center.
While every corner is within 45 degrees of center, motion is unchanged. Beyond
that, motion shrinks equally on all four corners and in both directions, and
stops when any corner reaches the limit. Changes are allowed while armed and
glide at 60 degrees per second. Arming starts at center and glides to the ride
height. Values are applied immediately but only kept after restart once saved
while disarmed. Each board stores its own values.

At startup, hold the chassis level and still for the approximately two-second
calibration. Servo signals remain off until a BLE client sends `arm` after
calibration succeeds. A sensor failure, a delayed sensor update while armed,
BLE disconnect, or a full command queue disarms the outputs. A failed
calibration can be restarted with `calibrate`. Disarming turns the PWM signals
off; it does not actively hold the servos in position.

The GPIO 2 onboard LED flashes slowly (about once per second) during startup,
calibration, servo tests, and while disarmed. It flashes quickly (about four
times per second) on an MPU6050 or calibration fault, and stays on steadily
only when the sensor is ready and the servos are armed. A halted startup also
uses the fast flash. The LED assumes an active-high onboard connection.

Use this firmware only on the bench with linkages disconnected. The prototype
does not detect binding, and the command limits are not proof of mechanical
clearance. Verify each horn's direction and use Invert as needed.
Servo inversion and explicitly saved Drive Mode use a separate prototype NVS
namespace. Calibration resets on restart. If settings storage cannot be read or
written, arming is disabled and the app reports a storage fault.
BLE connections are not authenticated; use it in a controlled area.

Drive Mode follows the six SuperScale 2000 dials, using the original app's motion
model for both front-to-back and side-to-side. The numbers are this app's own
and do not match SuperScale numbers. O is the ride height above. Auto has one
slider from 0 (Firm) to 100 (Loose) that sets S, D and M. Custom sets them
directly. R and B stay as set in both.

| Dial | Auto 0 | Auto 75 | Auto 100 | Range |
| --- | --- | --- | --- | --- |
| S – Speed (rad/s) | 2.0 | 7.6 | 9.5 | 0.5–15 |
| D – Damping (higher sways more) | 0.45 | 0.79 | 0.90 | 0.05–0.95 |
| M – Multiplier | 0.8 | 2.8 | 3.4 | 0.1–4 |
| R – Range (degrees) | – | – | – | 0–45, default 45 |
| B – Balance | – | – | – | 0–100, default 50 |

Speed also sets how quickly the horns follow. Range cuts motion off at that many
degrees either side of the ride height, without scaling smaller movements.
Balance 50 gives both ends the full range; above 50 reduces the front range and
below 50 reduces the rear.

The suspension reacts to the accelerometer only, so pushes, braking and
cornering move it as well as tilting. Tilt under 0.3 degrees is ignored. Changes
apply while armed and can move the horns. Save while disarmed to restore them
after restart; otherwise boards start at Auto 75. Drive Mode values saved by
earlier prototype firmware are not used.

The sensor is read 50 times per second. It rides on the body the servos move, so
high speed, damping or multiplier can make rocking grow instead of settle. Disarm
if that happens.
In prototype Tuning, Motion Diagnostics shows tilt and commanded servo angles.
It can record up to 120 status updates for copying; status updates arrive about
five times per second, so fast changes may be missed. Servo angles are commands,
not measured servo positions. Arm and Disarm are also available beside the Tuning title.

## BLE protocol

The advertised name is `RCDCC-Bench-` followed by a device-specific suffix.
The prototype has its own service, separate from the legacy app protocol.

| Purpose | UUID | Properties |
| --- | --- | --- |
| Service | `4fafc202-1fb5-459e-8fcc-c5c9c331914b` | |
| Command | `4fafc203-1fb5-459e-8fcc-c5c9c331914b` | Write |
| Status | `4fafc204-1fb5-459e-8fcc-c5c9c331914b` | Read, notify |

Negotiate an MTU of at least 247 before subscribing to status notifications.
Request 512: status messages with ride height fields are longer than 244 bytes.
Each UTF-8 JSON command needs an integer `id` between 0 and 2147483647. Send
commands one at a time and wait for status with the matching `id` and `result`;
a successful GATT write alone does not mean the command succeeded.

```json
{"id":1,"command":"calibrate"}
{"id":2,"command":"arm"}
{"id":3,"command":"disarm"}
{"id":4,"command":"invert","corner":0,"value":true}
{"id":5,"command":"drive","feel":75,"speed":760,"decay":21,"amount":280,"range":45,"balance":50}
{"id":7,"command":"save_drive"}
{"id":6,"command":"test","corner":0,"direction":"lower"}
{"id":8,"command":"height","value":60}
{"id":9,"command":"trim","corner":0,"value":-3}
{"id":10,"command":"save_ride"}
```

Corners 0–3 are front-left, front-right, rear-left, and rear-right. Invert is
only accepted while disarmed. Drive needs all six values: `feel` -1 (Custom) to
100; `speed` 50–1500, `decay` 5–95 and `amount` 10–400 in hundredths; `range`
0–45 degrees; and `balance` 0–100. `decay` is 100 minus the app's Damping.
`save_drive` saves the applied values and requires the servos to be disarmed.
`height` accepts 0–100 and `trim` accepts -15 to 15; `save_ride` requires the
servos to be disarmed. Test accepts `lower` or
`raise` while armed: it commands the selected horn up to 30 degrees from its
ride height position, holds the others at theirs for 1.5 seconds, then resumes
reactive control. The default
rotation directions assume increasing servo angle turns the horn clockwise when
viewed from the horn side; verify this with the actual servos.

Status reports `sensor` (`calibrating`, `ready`, or `fault`), calibration
`progress` out of 100 while disarmed, `armed`, `testing`, the Drive Mode values
(`model`: `[feel, speed, decay, amount, range, balance]`), whether they match the saved
ones (`modelSaved`), front-down and right-down tilt
(`front`, `right`), storage state (`storage`), saved inversion settings
(`inverted`, when storage is ready), ride height (`ride`), the four trims
(`trim`), whether they match the saved values (`rideSaved`), and the last command `id` and `result`. Asynchronous errors
use an `id` of -1. While armed it also
reports the four commanded `angles`. Values are estimates and commands, not
measurements of actual horn position.

The bench screen requires a native Android build and reports command failures.
It disconnects if status updates stop or the app is backgrounded. Disconnecting
requests that the firmware disarm; if the connection is unreliable, remove
servo power to stop movement.

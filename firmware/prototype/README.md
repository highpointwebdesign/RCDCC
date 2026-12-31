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
rear-left, and rear-right servos. Servo commands are centered at 90 degrees and
bounded to 45–135 degrees, using the existing 1000–2000 microsecond convention
for 0–180 degrees. Actual servo movement depends on the servo and linkage.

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
does not detect binding, and the 45–135 degree command range is not proof of
mechanical clearance. Verify each horn's direction and use Invert as needed.
Servo inversion and explicitly saved Drive Mode use a separate prototype NVS
namespace. Calibration resets on restart. If settings storage cannot be read or
written, arming is disabled and the app reports a storage fault.
BLE connections are not authenticated; use it in a controlled area.

The bench screen can adjust Drive Mode from 0 to 100. At 0 the suspension still
reacts; higher settings increase response speed and gain and reduce damping.
Changes apply while armed and can move the horns. Save the current setting while
disarmed to restore it after restart; otherwise the initial setting is 50. As a
bench-tuning experiment, front-to-back response at 75 uses
the previous 95 speed, damping, and gain. Front-to-back tuning reaches its
maximum around 79; side-to-side continues to change up to 100. The horns still
respond to tilt above 79.

## BLE protocol

The advertised name is `RCDCC-Bench-` followed by a device-specific suffix.
The prototype has its own service, separate from the legacy app protocol.

| Purpose | UUID | Properties |
| --- | --- | --- |
| Service | `4fafc202-1fb5-459e-8fcc-c5c9c331914b` | |
| Command | `4fafc203-1fb5-459e-8fcc-c5c9c331914b` | Write |
| Status | `4fafc204-1fb5-459e-8fcc-c5c9c331914b` | Read, notify |

Negotiate an MTU of at least 247 before subscribing to status notifications.
Each UTF-8 JSON command needs an integer `id` between 0 and 2147483647. Send
commands one at a time and wait for status with the matching `id` and `result`;
a successful GATT write alone does not mean the command succeeded.

```json
{"id":1,"command":"calibrate"}
{"id":2,"command":"arm"}
{"id":3,"command":"disarm"}
{"id":4,"command":"invert","corner":0,"value":true}
{"id":5,"command":"drive","value":50}
{"id":7,"command":"save_drive","value":50}
{"id":6,"command":"test","corner":0,"direction":"lower"}
```

Corners 0–3 are front-left, front-right, rear-left, and rear-right. Invert is
only accepted while disarmed. Drive accepts 0–100. `save_drive` requires the
servos to be disarmed and its value to match the currently applied Drive Mode.
Test accepts `lower` or
`raise` while armed: it commands the selected horn 30 degrees from center,
centers the others for 1.5 seconds, then resumes reactive control. The default
rotation directions assume increasing servo angle turns the horn clockwise when
viewed from the horn side; verify this with the actual servos.

Status reports `sensor` (`calibrating`, `ready`, or `fault`), calibration
`progress` out of 50 while disarmed, `armed`, `testing`, `drive`, the saved
setting (`savedDrive`, -1 if none, null on storage fault), front-down and right-down tilt
(`front`, `right`), storage state (`storage`), saved inversion settings
(`inverted`, when storage is ready), and the last command `id` and `result`. Asynchronous errors
use an `id` of -1. While armed it also
reports the four commanded `angles`. Values are estimates and commands, not
measurements of actual horn position.

The bench screen requires a native Android build and reports command failures.
It disconnects if status updates stop or the app is backgrounded. Disconnecting
requests that the firmware disarm; if the connection is unreliable, remove
servo power to stop movement.

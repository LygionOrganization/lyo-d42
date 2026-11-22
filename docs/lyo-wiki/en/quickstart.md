# Quick start and web control

Start development with [direct JSON communication](host.md): USB CDC needs Python + pyserial, and WS examples need no chassis SDK. Chassis CAN and Web peripheral CAN both use CAN 2.0A standard frames.


1. Raise the drive wheels and check battery polarity and motor wiring. USB power alone does not supply the motors.
2. Connect to Wi-Fi `Robot`, password `12345678`, unless saved network settings differ.
3. Open `http://192.168.4.1`. Use the top-right button to switch English and Chinese. Only one language is shown at a time.
4. Check ID42/ID41 feedback, temperatures, current validity and tilt. Start with a low speed and an explicit acceleration in m/s².
5. Hold the joystick, W/A/S/D or arrow keys to drive. Motion automatically enables the drivers. Release to stop; Space requests a hard stop. The old STOP button has been removed.
6. Verify directions, stopping and lost-connection behavior before a floor test.

The maximum wheel speed is0.50m/s. With Soft stop enabled, releasing the controls ramps down using the selected acceleration. With it off, the target stops directly. Faults, T800 and watchdog expiry always disable directly.

Auto hill hold allows normal driving. After stopping it holds wheel position at current register60. With auto hold off, stopping releases torque; firmware checks the disable register and retries failed releases. A pending release blocks new motion. Register60 does not mean60A.

Distance is meters, angle is degrees, positive rotation is counterclockwise. Start position tasks at rest. Long tasks split into segments of at most30000 motor steps and stop between segments; they are not ground-truth odometry.

Default heartbeat timeout is3s. The Settings page accepts100–60000ms while disabled. Position moves, soft stopping and hill hold also need updates. A frozen or disconnected page stops renewing the ESP32-S3 watchdog. Use one control source. Losing page focus stops driving.

Light brightness0 means off; nonzero brightness maps from the default10% PWM minimum to100%.

An explicit `min_duty` saved in `boot.mission` still takes precedence. Disable the chassis and send `{"T":809,"min_duty":0.1}` to set and save a 10% PWM minimum. Zero brightness remains fully off.

 The OLED uses cached battery voltage and updates only when disabled and traffic has been quiet for1s, no more than once per minute after the first idle refresh. Busy periods postpone updates. Chassis telemetry and the IMU view have gravity-only Roll/Pitch, with an intrinsic Z +90°, then rotated-X +180° mounting correction and no heading.

Raw stepper debugging is separate from chassis control; explicitly disable debug outputs before leaving it. See [host control](host.md) for applications.

## Firmware download tool

[Portable Windows downloader](assets/Lyo-D42-1.0.0-download-tool-windows.zip), no Python required. Fully extract it, launch Start_Download_Tool.bat, choose the port and start flashing explicitly. Normal updates preserve mission settings; factory reset erases all flash. Use the four matching images and never write firmware.bin at 0x0. Old NVS settings are not supported.

## ESP-NOW messages and commands

The ESP-NOW tab includes a separate Send JSON commands component. Add peers, select one or more recipients (including broadcast once added), and edit a JSON command. Examples fill the editor without sending. Recipients must enable reception and JSON control and authorize the sender MAC. This reuses T413: results confirm local submission and do not automatically return remote execution results. See the [JSON API](api.md).

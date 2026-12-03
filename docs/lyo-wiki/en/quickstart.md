# Test chassis movement with your phone

Prepare a compatible 5S battery, a phone or laptop, and a stand. The first test uses the chassis access point and a browser.

1. **Raise both drive wheels.** With power off, support the chassis. Keep cables clear of the wheels. Connect the battery and turn on the chassis. Both wheels should stay still.
2. **Join the chassis access point.** The factory SSID is `Robot` and the password is `12345678`. Use the saved credentials if they changed. If your phone reports no internet, stay on this network.
3. **Open the driving page.** Visit `http://192.168.4.1`. Select your language in the top-right corner. Wait for live status and confirm valid feedback for wheel IDs 42 and 41 before moving.
4. **Try one low-speed movement.** Choose about 0.03 m/s and 0.2 m/s². Briefly push the on-screen joystick, or press W or Up on a keyboard. Release and watch both wheels stop. Check that their speeds return to near zero.
5. **Check recovery.** Verify direction, stopping, and lost-connection behavior with the wheels raised before a floor test. If a wheel fails to stop as expected, disconnect drive power before troubleshooting.

The maximum wheel speed is0.50m/s. With Soft stop enabled, releasing the controls ramps down using the selected acceleration. With it off, the target stops directly. Faults, T800 and watchdog expiry always disable directly.

Auto hill hold allows normal driving. After stopping it holds wheel position at current register60. With auto hold off, stopping releases torque; firmware checks the disable register and retries failed releases. A pending release blocks new motion. Register60 does not mean60A.

Distance is meters, angle is degrees, positive rotation is counterclockwise. Start position tasks at rest. Long tasks split into segments of at most30000 motor steps and stop between segments; they are not ground-truth odometry.

Default heartbeat timeout is3s. The Settings page accepts100–60000ms while disabled. Position moves, soft stopping and hill hold also need updates. A frozen or disconnected page stops renewing the ESP32-S3 watchdog. Use one control source. Losing page focus stops driving.

Light brightness0 means off; nonzero brightness maps from the default10% PWM minimum to100%.

An explicit `min_duty` saved in `boot.mission` still takes precedence. Disable the chassis and send `{"T":809,"min_duty":0.1}` to set and save a 10% PWM minimum. Zero brightness remains fully off.

 The OLED uses cached battery voltage and updates only when disabled and traffic has been quiet for1s, no more than once per minute after the first idle refresh. Busy periods postpone updates. Chassis telemetry and the IMU view have gravity-only Roll/Pitch, with an intrinsic Z +90°, then rotated-X +180° mounting correction and no heading.

Raw stepper debugging is separate from chassis control; explicitly disable debug outputs before leaving it. See [host control](host.md) for applications.

## Firmware download tool

[Portable Windows downloader](assets/Lyo-D42-1.0.0-download-tool-windows.zip), no Python required. Fully extract it, launch `Start_Download_Tool.bat`, choose the port, and start flashing explicitly. Normal updates preserve mission settings. Factory reset erases all flash. Use the four matching images and follow the [image offsets](development.md#verify-firmware).

## ESP-NOW messages and commands

The ESP-NOW tab includes a separate Send JSON commands component. Add peers, select one or more recipients (including broadcast once added), and edit a JSON command. Examples fill the editor without sending. Recipients must enable reception and JSON control and authorize the sender MAC. This reuses T413: results confirm local submission and do not automatically return remote execution results. See the [JSON API](api.md).

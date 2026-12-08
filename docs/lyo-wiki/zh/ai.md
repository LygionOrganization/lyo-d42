# Use an AI coding tool for your first chassis program

[中文版](ai_cn.md)

<script>
  const guide = document.querySelector('article a[href*="ai_cn"]');
  if (guide) window.location.replace(guide.href + window.location.hash);
</script>

Download the [SDK or full source](host.md) and open the extracted directory in your coding tool. Start with the applicable `AGENTS.md` and Python SDK. In the full source, the SDK example is `sdk/python/examples/control.py`. In the standalone SDK, use `examples/control.py` from the directory containing `pyproject.toml`.

## Read status first

Wire the chassis using the [USB](usb-cdc.md) or [CAN](can.md) guide. Fill in the bracketed values before sending this prompt:

> I am running [Windows/Linux] and connecting to Lyo-D42 through [native USB CDC/SocketCAN] on [COM5, /dev/ttyACM0, or can0]. My CAN node is [1]. Read the applicable AGENTS.md and the Python SDK. Install the relevant dependency and run a read-only status query. Show the command, explain ready, enabled, and both wheel valid fields, and distinguish a hardware reply from a mock or a timeout.

## Add a short, opt-in movement

Continue when both wheel feedback flags are valid. Support the chassis, lift the drive wheels, and exit other driving controls.

> I have received valid wheel feedback on [connection and port]. Use the SDK's bounded drive helper. The program should read status by default. With --drive it should run at 0.03 m/s for one second with acceleration 0.2 m/s². Show how it requests a hard stop on completion or Ctrl+C, and how to check the wheels afterward. Explain what happens if the cable is unplugged.

If a command times out, copy the exact command, port or channel, and error output. Remove passwords. Ask the tool to use read-only checks to isolate device naming, drivers, wiring, and node ID.

## Build a local browser controller {#local-gui}

Use a local service that owns the [wired connection](host.md) and serves the browser on `localhost`.

> I can read Lyo-D42 status over [USB/CAN]. Make a small local web page that shows connection state and actual wheel speeds. Connect in read-only mode. Require explicit arm, then provide hold-to-drive at 0.03 m/s and 0.2 m/s², and a stop button. The server should renew the target only while fresh input arrives. Release, blur, page close, or input expiry should retire the input and attempt a hard stop. Clear old input on reconnect and require a new arm. Show where to switch transport, how to launch the service, and how to verify stopping on a raised chassis.

Verify startup at rest, then test a short hold and release. With the wheels raised, test closing the page, unplugging the cable, and reconnecting. If the cable is out, the saved firmware watchdog governs the stop. Verify the actual wheels, and label mocked tests separately from bench observations.

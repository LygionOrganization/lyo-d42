#!/usr/bin/env bash
set -euo pipefail

app=/opt/lyo-d42-teleop
service=lyo-d42-teleop.service
source_dir=$(cd -- "$(dirname -- "$0")" && pwd)

usage() {
    cat <<'EOF'
Raspberry Pi OS (64-bit)
  sudo bash setup.sh install              Install USB CDC and enable on boot
  sudo bash setup.sh install --can-hat    Also configure the Waveshare 2-CH CAN HAT+
  sudo bash setup.sh disable              Stop and disable on boot
  sudo bash setup.sh enable               Start and enable on boot

Open http://<Raspberry-Pi-IP>:8080 on a trusted LAN. For CAN, reboot once after
installing the HAT and use the chassis CAN switch position. The installer uses
the HAT's factory SPI/IRQ settings. USB CDC requires a data-capable USB cable.
EOF
}

bring_up_hat() {
    local dev channel flags details
    for dev in /sys/class/net/*; do
        case $(readlink -f "$dev/device") in
            */spi1.1|*/spi1.2) ;;
            *) continue ;;
        esac
        [[ $(cat "$dev/type") == 280 ]] || continue
        channel=${dev##*/}
        flags=$(cat "$dev/flags")
        details=$(ip -details link show dev "$channel")
        if (( flags & 1 )) && [[ $details =~ bitrate[[:space:]]+500000[[:space:]] ]]; then
            continue
        fi
        ip link set "$channel" down
        ip link set "$channel" type can bitrate 500000 restart-ms 100
        ip link set "$channel" up
    done
}

configure_hat() {
    local boot=/boot/firmware/config.txt
    [[ -f $boot ]] || boot=/boot/config.txt
    if [[ ! -f $boot ]]; then
        echo 'Raspberry Pi boot config was not found.' >&2
        exit 1
    fi
    python3 - "$boot" <<'PY'
import os
import shutil
import sys
import tempfile
from pathlib import Path

path = Path(sys.argv[1])
original = path.read_text()
required = (
    'dtparam=spi=on',
    'dtoverlay=i2c0',
    'dtoverlay=spi1-3cs',
    'dtoverlay=mcp2515,spi1-1,oscillator=16000000,interrupt=22',
    'dtoverlay=mcp2515,spi1-2,oscillator=16000000,interrupt=13',
)
section = '[all]'
present = set()
for raw in original.splitlines():
    line = raw.split('#', 1)[0].strip()
    if line.startswith('['):
        section = line
    if section not in ('[all]', '[pi5]'):
        continue
    if line in required:
        present.add(line)
    elif line.startswith(('dtoverlay=spi1-', 'dtoverlay=mcp2515,spi1-1', 'dtoverlay=mcp2515,spi1-2')):
        raise SystemExit(f'Conflicting SPI overlay in {path}: {line}')
missing = [line for line in required if line not in present]
if missing:
    backup = path.with_name('config.txt.before-lyo-d42-teleop')
    if not backup.exists():
        shutil.copyfile(path, backup)
    with tempfile.NamedTemporaryFile(mode='w', dir=path.parent, delete=False) as f:
        f.write(original.rstrip() + '\n\n[all]\n# Lyo-D42 2-CH CAN HAT+\n' + '\n'.join(missing) + '\n')
    shutil.copymode(path, f.name)
    os.replace(f.name, path)
    print('The HAT boot configuration changed. Reboot to load the CAN interfaces.')
PY
    touch "$app/can-hat"
}

case ${1:---help} in
    -h|--help) usage; exit 0 ;;
    install|enable|disable|can-up) ;;
    *) usage >&2; exit 2 ;;
esac
if (( EUID != 0 )); then
    echo 'Run this command with sudo.' >&2
    exit 1
fi

case $1 in
    enable) systemctl enable --now "$service"; exit ;;
    disable) systemctl disable --now "$service"; exit ;;
    can-up) [[ ! -e $app/can-hat ]] || bring_up_hat; exit ;;
esac

if (( $# > 2 )) || [[ ${2:-} != '' && ${2:-} != --can-hat ]]; then
    usage >&2
    exit 2
fi
if [[ $(dpkg --print-architecture) != arm64 ]]; then
    echo 'This installer targets 64-bit Raspberry Pi OS. Run server.py manually on other systems.' >&2
    exit 1
fi
sdk=$source_dir/../../sdk/python
if [[ ! -f $sdk/pyproject.toml ]]; then
    echo 'Run this installer from examples/teleop_example in the complete lyo-d42 repository.' >&2
    exit 1
fi

apt-get update
apt-get install -y python3-venv python3-opencv iproute2
install -d -m 755 "$app" "$app/web"
if ! id lyo-teleop >/dev/null 2>&1; then
    useradd --system --user-group --no-create-home --home-dir "$app" --shell /usr/sbin/nologin lyo-teleop
fi
# Some Raspberry Pi OS udev rules assign Espressif CDC ports to plugdev.
if getent group plugdev >/dev/null; then
    usermod -aG plugdev lyo-teleop
fi
python3 -m venv --system-site-packages "$app/.venv"
sdk_stage=$(mktemp -d)
trap 'rm -rf -- "$sdk_stage"' EXIT
cp "$sdk"/{pyproject.toml,README.md,LICENSE} "$sdk_stage/"
mkdir "$sdk_stage/lyo_d42"
cp "$sdk/lyo_d42/"*.py "$sdk_stage/lyo_d42/"
# A checkout can contain SDK fixes under the same package version.
"$app/.venv/bin/python" -m pip install --force-reinstall --no-deps "$sdk_stage"
"$app/.venv/bin/python" -m pip install -r "$source_dir/requirements.txt" 'lyo-d42[serial,can]'
"$app/.venv/bin/python" -c 'import aiohttp, aiortc, can, cv2, serial; from lyo_d42 import CanReplyTimeout'

if [[ ${2:-} == --can-hat ]]; then
    configure_hat
fi
if systemctl is-active --quiet "$service"; then
    systemctl stop "$service"
fi
install -m 644 "$source_dir"/{server.py,chassis.py,camera.py,ai_api.py,setup.sh} "$app/"
install -m 644 "$source_dir"/web/{index.html,app.js,style.css} "$app/web/"
cat > "/etc/systemd/system/$service" <<'EOF'
[Unit]
Description=Lyo-D42 LAN teleoperation
After=network.target

[Service]
Type=simple
User=lyo-teleop
SupplementaryGroups=dialout video
WorkingDirectory=/opt/lyo-d42-teleop
Environment=PYTHONDONTWRITEBYTECODE=1
ExecStartPre=+/bin/bash /opt/lyo-d42-teleop/setup.sh can-up
ExecStart=/opt/lyo-d42-teleop/.venv/bin/python /opt/lyo-d42-teleop/server.py
Restart=on-failure
RestartSec=2
NoNewPrivileges=yes

[Install]
WantedBy=multi-user.target
EOF
systemctl daemon-reload
systemctl enable --now "$service"
for address in $(hostname -I); do
    [[ $address != *:* ]] || address="[$address]"
    echo "http://$address:8080"
done

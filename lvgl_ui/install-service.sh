#!/bin/sh
# Install the LVGL UI (build/mfbia-ui) as the mfbia-ui systemd service.
# Replaces the Python UI service of the same name.
# Usage: sudo sh install-service.sh [/dev/fb1]
set -e

FB=${1:-/dev/fb1}
DIR=$(cd "$(dirname "$0")" && pwd)
UNIT=/etc/systemd/system/mfbia-ui.service

if [ "$(id -u)" -ne 0 ]; then
    echo "Run with sudo" >&2
    exit 1
fi
if [ ! -x "$DIR/build/mfbia-ui" ]; then
    echo "Build it first: cmake -B build && cmake --build build -j4" >&2
    exit 1
fi

# Reuse the Python UI's calibration (same file format) if there is one
if [ ! -e "$DIR/calibration.json" ] && [ -e "$DIR/../calibration.json" ]; then
    cp "$DIR/../calibration.json" "$DIR/calibration.json"
    echo "Copied calibration.json from the Python UI"
fi

cat > "$UNIT" <<EOF
[Unit]
Description=MFBIA touch UI on SPI LCD (LVGL)
After=systemd-udev-settle.service local-fs.target dbus.service NetworkManager.service mfbia-core.service
Wants=NetworkManager.service mfbia-core.service

[Service]
Type=simple
User=root
WorkingDirectory=$DIR
# The SPI LCD and touch drivers can appear a few seconds after boot
ExecStartPre=/bin/sh -c 'for i in \$\$(seq 30); do [ -e $FB ] && grep -q ADS7846 /proc/bus/input/devices && exit 0; sleep 1; done; exit 1'
ExecStart=$DIR/build/mfbia-ui --fb $FB --cal $DIR/calibration.json
Restart=on-failure
RestartSec=3

[Install]
WantedBy=multi-user.target
EOF

systemctl daemon-reload
systemctl enable mfbia-ui.service
systemctl restart mfbia-ui.service
echo "Installed $UNIT"
systemctl --no-pager status mfbia-ui.service || true

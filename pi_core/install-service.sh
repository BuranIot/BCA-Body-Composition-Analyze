#!/bin/sh
# Install mfbia-core (this folder) as a systemd service, started before the UI.
# Usage: sudo sh install-service.sh
set -e

DIR=$(cd "$(dirname "$0")" && pwd)
UNIT=/etc/systemd/system/mfbia-core.service

if [ "$(id -u)" -ne 0 ]; then
    echo "Run with sudo" >&2
    exit 1
fi
python3 -c "import serial" 2>/dev/null || apt-get install -y python3-serial

cat > "$UNIT" <<EOT
[Unit]
Description=MFBIA backend (STM32 UART, calibration, SQLite)
After=local-fs.target

[Service]
Type=simple
User=root
WorkingDirectory=$DIR
ExecStart=/usr/bin/python3 $DIR/mfbia_core.py --db $DIR/mfbia.db --export-dir $DIR
Restart=on-failure
RestartSec=2

[Install]
WantedBy=multi-user.target
EOT

systemctl daemon-reload
systemctl enable --now mfbia-core
systemctl --no-pager status mfbia-core | head -5

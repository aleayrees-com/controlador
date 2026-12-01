#!/usr/bin/env bash
set -euo pipefail

device_id="$1"
listen_port="$2"
public_key_file="$3"
if [[ ! "$device_id" =~ ^[a-f0-9]{32}$ ]]; then
  printf 'Invalid device ID %s; expected 32 lowercase hex digits\n' "$device_id" >&2
  exit 1
fi
if [[ ! "$listen_port" =~ ^[0-9]{4,5}$ ]] || (( listen_port < 1024 || listen_port > 65535 )); then
  printf 'Invalid port %s; expected 1024..65535\n' "$listen_port" >&2
  exit 1
fi
if [[ ! -f "$public_key_file" ]]; then
  printf 'Missing public key %s; expected an existing file\n' "$public_key_file" >&2
  exit 1
fi
install -d -m 755 /opt/pads-worship-portal
install -m 644 portal.py /opt/pads-worship-portal/portal.py
python3 - "$device_id" "$listen_port" <<'PY'
import json
import pathlib
import sys

path = pathlib.Path('/opt/pads-worship-portal/devices.json')
devices = json.loads(path.read_text()) if path.exists() else {}
if any(port == int(sys.argv[2]) and key != sys.argv[1] for key, port in devices.items()):
    raise ValueError(f'port {sys.argv[2]} is already assigned; expected a free port')
devices[sys.argv[1]] = int(sys.argv[2])
path.write_text(json.dumps(devices, indent=2) + '\n')
PY
chmod 644 /opt/pads-worship-portal/devices.json

if ! id padsrelay >/dev/null 2>&1; then
  useradd --system --create-home --home-dir /var/lib/padsrelay --shell /usr/sbin/nologin padsrelay
fi
install -d -o padsrelay -g padsrelay -m 700 /var/lib/padsrelay/.ssh
entry="restrict,port-forwarding,permitlisten=\"127.0.0.1:${listen_port}\" $(cat "$public_key_file")"
touch /var/lib/padsrelay/.ssh/authorized_keys
if ! grep -Fqx "$entry" /var/lib/padsrelay/.ssh/authorized_keys; then
  printf '%s\n' "$entry" >> /var/lib/padsrelay/.ssh/authorized_keys
fi
chown padsrelay:padsrelay /var/lib/padsrelay/.ssh/authorized_keys
chmod 600 /var/lib/padsrelay/.ssh/authorized_keys

cat > /etc/ssh/sshd_config.d/99-padsrelay.conf <<EOF
Match User padsrelay
    AuthenticationMethods publickey
    PasswordAuthentication no
    KbdInteractiveAuthentication no
    AllowTcpForwarding remote
    PermitListen 127.0.0.1:*
    PermitTTY no
    X11Forwarding no
    AllowAgentForwarding no
EOF
if ! sshd -t; then
  rm -f /etc/ssh/sshd_config.d/99-padsrelay.conf
  exit 1
fi
systemctl reload ssh

cat > /etc/systemd/system/pads-worship-portal.service <<'EOF'
[Unit]
Description=Pads Worship multi-device portal
After=network-online.target docker.service
Wants=network-online.target

[Service]
User=nobody
Group=nogroup
ExecStart=/usr/bin/python3 /opt/pads-worship-portal/portal.py /opt/pads-worship-portal/devices.json 172.16.1.1
Restart=always
RestartSec=3
NoNewPrivileges=true
PrivateTmp=true
ProtectSystem=strict
ProtectHome=true

[Install]
WantedBy=multi-user.target
EOF
systemctl daemon-reload
systemctl enable pads-worship-portal
systemctl restart pads-worship-portal

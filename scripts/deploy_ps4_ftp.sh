#!/usr/bin/env bash
# Linux/macOS 1-Click PS4 11.02 GoldHEN FTP Deployment Script
set -euo pipefail

PS4_IP="${1:-192.168.1.50}"
FTP_PORT="${2:-2121}"

echo "=== Deploying to PS4 11.02 at ${PS4_IP}:${FTP_PORT} ==="
curl -T config/kbm_pc_raw.ini "ftp://${PS4_IP}:${FTP_PORT}/data/GoldHEN/kbm_pc_raw.ini"
curl -T config/kbm_ps4_override.ini "ftp://${PS4_IP}:${FTP_PORT}/data/GoldHEN/kbm_ps4.ini"
curl -T config/plugins.ini "ftp://${PS4_IP}:${FTP_PORT}/data/GoldHEN/plugins.ini"

if [[ -f "kbm_pc_raw.prx" ]]; then
  curl -T kbm_pc_raw.prx "ftp://${PS4_IP}:${FTP_PORT}/data/GoldHEN/plugins/kbm_pc_raw.prx"
  echo "Success! Launch your game and use Ctrl + PageUp / PageDown to tune sensitivity."
else
  echo "Note: kbm_pc_raw.prx not found yet. Build with 'make' or GitHub Actions first."
fi

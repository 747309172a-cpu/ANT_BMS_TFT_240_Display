#!/usr/bin/env bash
set -euo pipefail
project_dir="$(cd "$(dirname "$0")/.." && pwd)"
cli="${ARDUINO_CLI:-arduino-cli}"
args=()
if [[ -n "${ARDUINO_CONFIG_FILE:-}" ]]; then
  args+=(--config-file "$ARDUINO_CONFIG_FILE")
fi
"$cli" "${args[@]}" compile \
  --fqbn "esp32:esp32:esp32c3:CDCOnBoot=cdc,FlashSize=4M,PartitionScheme=no_ota" \
  --warnings all \
  --output-dir "$project_dir/build" \
  "$project_dir/firmware/ANT_BMS_TFT_240_Display"

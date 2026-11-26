#!/usr/bin/env bash
set -euo pipefail
cli="${ARDUINO_CLI:-arduino-cli}"
args=()
if [[ -n "${ARDUINO_CONFIG_FILE:-}" ]]; then
  args+=(--config-file "$ARDUINO_CONFIG_FILE")
fi
index_url="https://espressif.github.io/arduino-esp32/package_esp32_index.json"
"$cli" "${args[@]}" core update-index --additional-urls "$index_url"
"$cli" "${args[@]}" core install esp32:esp32@3.0.7 --additional-urls "$index_url"
"$cli" "${args[@]}" lib update-index
"$cli" "${args[@]}" lib install NimBLE-Arduino@2.5.2

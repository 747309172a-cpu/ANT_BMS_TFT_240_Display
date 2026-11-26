#!/usr/bin/env bash
set -euo pipefail
project_dir="$(cd "$(dirname "$0")/.." && pwd)"
"$(dirname "$0")/compile.sh"
cli="${ARDUINO_CLI:-arduino-cli}"
args=()
if [[ -n "${ARDUINO_CONFIG_FILE:-}" ]]; then
  args+=(--config-file "$ARDUINO_CONFIG_FILE")
fi
"$cli" "${args[@]}" compile \
  --fqbn "esp32:esp32:esp32c3:CDCOnBoot=cdc,FlashSize=4M,PartitionScheme=no_ota" \
  --warnings all --output-dir "$project_dir/build/tft_fake_data_demo" \
  "$project_dir/tools/tft_fake_data_demo"
mkdir -p "$project_dir/release"
cp "$project_dir/build/ANT_BMS_TFT_240_Display.ino.merged.bin" \
  "$project_dir/release/ANT_BMS_TFT_240_Display_ESP32C3_240x240_ST7789_4MB_USB.bin"
cp "$project_dir/build/tft_fake_data_demo/tft_fake_data_demo.ino.merged.bin" \
  "$project_dir/release/ANT_BMS_TFT_Fake_Data_Demo_ESP32C3_4MB.bin"
(cd "$project_dir/release" && \
  sha256sum ANT_BMS_TFT_240_Display_ESP32C3_240x240_ST7789_4MB_USB.bin \
    ANT_BMS_TFT_Fake_Data_Demo_ESP32C3_4MB.bin > SHA256SUMS.txt && \
  sha256sum -c SHA256SUMS.txt)

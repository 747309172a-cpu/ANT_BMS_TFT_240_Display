#!/usr/bin/env bash
set -euo pipefail
project_dir="$(cd "$(dirname "$0")/.." && pwd)"
test_dir="$(mktemp -d "${TMPDIR:-/tmp}/ant-tft-tests.XXXXXX")"
trap 'rm -rf "$test_dir"' EXIT
src_dir="$project_dir/firmware/ANT_BMS_TFT_240_Display/src"
args=(-std=c++17 -Wall -Wextra -Werror -I"$src_dir")
sources=("$project_dir/tests/test_core.cpp" "$src_dir/ant_protocol.cpp")
g++ "${args[@]}" "$project_dir/tests/test_bms_target.cpp" -o "$test_dir/test_bms_target"
"$test_dir/test_bms_target"
if [[ $# -gt 0 ]]; then
  reference_dir="$1"
  args+=(-DANT_REFERENCE -I"$reference_dir/firmware/tests_host/stubs" -I"$reference_dir/firmware/src")
  sources+=("$reference_dir/firmware/src/protocol/ant_protocol.cpp")
fi
g++ "${args[@]}" "${sources[@]}" -o "$test_dir/test_core"
"$test_dir/test_core"
g++ -std=c++17 -Wall -Wextra -Werror -I"$src_dir" \
  "$project_dir/tests/test_tft_display_logic.cpp" -o "$test_dir/test_tft_display_logic"
"$test_dir/test_tft_display_logic"
g++ -std=c++17 -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -g \
  -I"$project_dir/tests/display_stubs" -I"$src_dir" \
  "$project_dir/tests/test_tft_renderer.cpp" "$src_dir/tft_display.cpp" \
  -o "$test_dir/test_tft_renderer"
"$test_dir/test_tft_renderer"

g++ -std=c++17 -Wall -Wextra -Werror \
  -I"$project_dir/tests/log_stubs" -I"$src_dir" \
  "$project_dir/tests/test_usb_log.cpp" -o "$test_dir/test_usb_log"
"$test_dir/test_usb_log"

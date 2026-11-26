#!/usr/bin/env bash
set -euo pipefail
project_dir="$(cd "$(dirname "$0")/.." && pwd)"
preview_dir="$(mktemp -d "${TMPDIR:-/tmp}/ant-preview.XXXXXX")"
trap 'rm -rf "$preview_dir"' EXIT
src_dir="$project_dir/firmware/ANT_BMS_TFT_240_Display/src"
g++ -std=c++17 -O2 -Wall -Wextra -Werror \
  -I"$project_dir/tests/display_stubs" -I"$src_dir" \
  "$project_dir/tests/test_tft_renderer.cpp" "$src_dir/tft_display.cpp" \
  -o "$preview_dir/renderer"
"$preview_dir/renderer" "$preview_dir/positive.ppm" "$preview_dir/negative.ppm"
python3 - "$preview_dir" "$project_dir/docs" <<'PY'
import sys
from pathlib import Path
from PIL import Image
source, output = map(Path, sys.argv[1:])
output.mkdir(exist_ok=True)
for kind in ('positive', 'negative'):
    image = Image.open(source / f'{kind}.ppm')
    image.save(output / f'tft_signed_power_{kind}.png')
    if kind == 'positive':
        resampling = getattr(Image, 'Resampling', Image)
        image.resize((720, 720), resampling.NEAREST).save(output / 'display_preview.png')
        image.save(output / 'tft_fake_demo_reference_layout.png')
print('Preview images generated from the firmware renderer.')
PY

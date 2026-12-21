#!/usr/bin/env bash
# Roda todos os testes. Requer g++ e python3. O protótipo Vulkan só roda se houver
# glslangValidator, headers do Vulkan e um driver (ou lavapipe).
set -euo pipefail
# Sanitizers sao opcionais: em ambientes limitados, ASan/UBSan + -g podem
# tornar a compilacao desproporcionalmente lenta.
CXXFLAGS="${FANATIC_TEST_CXXFLAGS:--std=c++17 -O0 -Wall -Wextra}"
read -r -a CXXFLAGS_ARR <<< "$CXXFLAGS"
cd "$(dirname "$0")/../.."
PYTHONPATH="$PWD/scripts/addons:$PWD/tests/fanatic${PYTHONPATH:+:$PYTHONPATH}" python3 tests/fanatic/test_python.py
g++ "${CXXFLAGS_ARR[@]}" -Isource/fanatic/core source/fanatic/core/FN_version.cc tests/fanatic/test_version.cc -o /tmp/fn_tv && /tmp/fn_tv
g++ "${CXXFLAGS_ARR[@]}" -Isource/fanatic/renderer source/fanatic/renderer/FR_*.cc tests/fanatic/test_renderer.cc -o /tmp/fn_tr && /tmp/fn_tr
if command -v glslangValidator >/dev/null && [ -f /usr/include/vulkan/vulkan.h ]; then
  ICD=/usr/share/vulkan/icd.d/lvp_icd.json
  [ -f "$ICD" ] && export VK_ICD_FILENAMES="${VK_ICD_FILENAMES:-$ICD}"
  (cd source/fanatic/renderer/prototype_vulkan && ./run_prototype.sh /tmp/fn_proto.ppm && rm -f tri.*.spv fr_vk_proto)
else
  echo "(protótipo Vulkan pulado: faltam glslangValidator/headers)"
fi
python3 tests/fanatic/test_runtime_data.py
g++ "${CXXFLAGS_ARR[@]}" -pthread -Isource/fanatic/runtime source/fanatic/runtime/FRT_*.cc tests/fanatic/test_runtime.cc -o /tmp/fn_trt && /tmp/fn_trt
g++ "${CXXFLAGS_ARR[@]}" -pthread -Isource/fanatic/runtime -Isource/fanatic/ui source/fanatic/runtime/FRT_*.cc source/fanatic/ui/FUI_*.cc tests/fanatic/test_ui.cc -o /tmp/fn_tui && /tmp/fn_tui
g++ "${CXXFLAGS_ARR[@]}" -pthread -Isource/fanatic/runtime -Isource/fanatic/ui source/fanatic/runtime/FRT_*.cc source/fanatic/ui/FUI_*.cc tests/fanatic/test_pause_settings.cc -o /tmp/fn_tps && /tmp/fn_tps
python3 tests/fanatic/test_asset_pipeline.py
python3 tests/fanatic/test_bake_analysis.py
python3 tests/fanatic/test_module7.py
python3 tests/fanatic/test_module8.py
python3 tests/fanatic/test_apply_script.py
g++ "${CXXFLAGS_ARR[@]}" -Isource/fanatic/assets source/fanatic/assets/FA_Assets.cc tests/fanatic/test_assets.cc -o /tmp/fn_tas && /tmp/fn_tas
g++ "${CXXFLAGS_ARR[@]}" -pthread -Isource/fanatic/runtime -Isource/fanatic/ui -Isource/fanatic/save source/fanatic/runtime/FRT_*.cc source/fanatic/ui/FUI_*.cc source/fanatic/save/FS_*.cc tests/fanatic/test_save.cc -o /tmp/fn_tsv && /tmp/fn_tsv
# Testes que exigem bpy real são opt-in; o fake bpy não substitui o Blender.
if [ "${FANATIC_RUN_BLENDER_TESTS:-0}" = "1" ]; then
  BLENDER_PYTHON="${BLENDER_PYTHON:-python3.11}"
  command -v "$BLENDER_PYTHON" >/dev/null 2>&1 || {
    echo "ERRO: interpretador '$BLENDER_PYTHON' não encontrado" >&2
    exit 1
  }
  for t in test_bpy_bake test_bpy_bake_full test_bpy_ops; do
    "$BLENDER_PYTHON" "tests/fanatic/$t.py"
  done
else
  echo "(testes dependentes de bpy real pulados; defina FANATIC_RUN_BLENDER_TESTS=1)"
fi

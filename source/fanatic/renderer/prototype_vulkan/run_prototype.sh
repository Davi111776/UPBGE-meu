#!/usr/bin/env bash
# Compila e roda o protótipo Vulkan headless.
# Requisitos: g++, headers do Vulkan (libvulkan-dev), glslangValidator, e um driver Vulkan.
# Sem GPU: instale mesa-vulkan-drivers (lavapipe) e use
#   VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/lvp_icd.json ./run_prototype.sh
set -euo pipefail
cd "$(dirname "$0")"
glslangValidator -V tri.vert -o tri.vert.spv >/dev/null
glslangValidator -V tri.frag -o tri.frag.spv >/dev/null
g++ -std=c++17 -Wall -Wextra -Wno-missing-field-initializers -O1 fr_vk_proto.cpp -o fr_vk_proto -lvulkan
./fr_vk_proto tri.vert.spv tri.frag.spv "${1:-proto_output.ppm}"

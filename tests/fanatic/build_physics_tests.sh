#!/usr/bin/env bash
# Compila e roda os testes de fisica fora do UPBGE.
# Variaveis: BULLET_SRC (extern/bullet2/src do UPBGE), JOLT_DIR e JOLT_LIB (libJolt.a compilada).
# Sem backends, roda so os testes de tecido/corpo mole (nao dependem de motor).
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
cd "$ROOT"
P=source/fanatic/physics
CORE="$P/FP_World.cc $P/FP_Rope.cc $P/FP_Forces.cc $P/FP_Character.cc $P/FP_Soft.cc $P/FP_Quality.cc $P/FP_Debug.cc"
g++ -std=c++17 -O2 -I$P $P/FP_Soft.cc $P/FP_Forces.cc $P/FP_World.cc tests/fanatic/test_soft.cc -o /tmp/fp_soft && /tmp/fp_soft
g++ -std=c++17 -O2 -I$P $CORE tests/fanatic/test_physics_misc.cc -o /tmp/fp_misc && /tmp/fp_misc
echo "(testes com Jolt/Bullet: ver docs/MODULE3_PHYSICS.md, secao 'Como testar')"

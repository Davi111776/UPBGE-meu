#!/usr/bin/env bash
# Baixa o Jolt Physics (MIT) na versao usada nos testes (tag v5.7.0) para extern/jolt.
# Uso: tools/fetch_jolt.sh [pasta_do_upbge]   (padrao: pasta atual)
set -euo pipefail
ROOT="${1:-.}"
git clone --depth 1 --branch v5.7.0 https://github.com/jrouwe/JoltPhysics.git "$ROOT/extern/jolt"
rm -rf "$ROOT/extern/jolt/.git"
echo "Jolt v5.7.0 em $ROOT/extern/jolt (licenca MIT: extern/jolt/LICENSE)"

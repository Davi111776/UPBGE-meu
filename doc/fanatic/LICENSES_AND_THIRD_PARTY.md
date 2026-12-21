# Licenças e avisos de terceiros (Módulo 1)

Isto é um levantamento técnico, **não** é parecer jurídico.

## Código próprio deste ZIP
- `addons/fanatic_studio` e `source/fanatic`: marcados `GPL-2.0-or-later` por
  integrarem/serem carregados pelo UPBGE (GPL). Autor: Davi O.

## Base (UPBGE/Blender) — lido em `COPYING` e `doc/license/`
- Blender/UPBGE: **GPL**. Distribuir um build que contenha código do UPBGE obriga a
  oferecer o código-fonte correspondente sob GPL.
- Audaspace (`extern/audaspace`): Apache 2.0.
- Bullet (`extern/bullet2`, upstream 3.07): zlib.
- Há outras bibliotecas em `extern/` com licenças próprias (ver `extern/README`
  e `doc/license/SPDX-license-identifiers.txt`).

## Pontos que dependem de análise futura
1. Um runtime Fanatic **novo** (sem código do UPBGE) pode, em tese, ter outra
   licença; um runtime que reutilize código do UPBGE herda a GPL.
2. Jolt Physics (MIT) e Vulkan/VMA são permissivos, mas cada versão deve ser
   registrada e auditada no módulo que a usar.
3. Os submódulos `bge_netlogic`, `bge_bricknodes`, `bge_easyonline` e
   `bge_thelightmapper` vêm de repositórios externos, cada um com licença própria,
   e **não** estavam no ZIP.

## Módulo 2
- Código próprio (`renderer/`, `prototype_vulkan/`): GPL-2.0-or-later.
- Protótipo Vulkan usa os cabeçalhos do Vulkan (Khronos, Apache-2.0/MIT) e o loader do sistema; os shaders foram compilados com glslang (BSD) e testados no lavapipe (Mesa, MIT). Nada disso é redistribuído no ZIP.
- Se Vulkan for adotado: VMA (MIT) já está em `extern/`.

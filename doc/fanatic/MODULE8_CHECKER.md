# Módulo 8 — Scene Checker e estatísticas (versão enxuta)

Escopo escolhido pelo Davi: **só Scene Checker + estatísticas em tempo real.** Otimização com um clique e Profiler ficam para
addons futuros; streaming, visibility manager, otimizações de runtime, etc. não foram feitos.

Código: `scripts/addons/fanatic_studio/scene_checker_core.py` (regras, sem bpy) e `scene_checker.py` (Blender).
Painel: 3D View > barra lateral > Fanatic > **Scene Checker**.

## O que faz
- **Estatísticas ao vivo** (timer adaptativo de 2–10 s, nunca mais que ~4% do tempo): objetos, malhas, vértices, triângulos,
  materiais, texturas, luzes (e com sombra), partículas, draw calls estimadas e memória estimada.
- **Verificar cena** (botão): problemas em **Erro / Aviso / Info**, com o item afetado e botão **Selecionar**. Grava o texto
  `Fanatic Scene Report`. **Não altera nada na cena.**
- **Perfil de hardware:** Android, PC fraco, PC intermediário, PC potente (limites em `BUDGETS`).

| Código | Severidade | Verifica |
|---|---|---|
| CAMERA_MISSING / CAMERA_CLIP / CAMERA_RATIO / CAMERA_NO_GAME | Erro/Erro/Aviso/Info | câmera ativa ausente, clip inválido, far/near enorme |
| MESH_DENSE / SCENE_TRIS | Aviso | triângulos por objeto e na cena |
| NO_LOD | Info | malhas > 5000 tris sem LOD (`_LOD` no nome ou propriedade `fanatic_lod`) |
| DRAW_CALLS | Aviso | estimativa = objetos visíveis × slots de material (sem instancing) |
| DUP_MESH | Info | mesma geometria em datablocks diferentes |
| DUP_MATERIAL | Aviso | materiais com nós/valores/imagens idênticos |
| TEX_BIG / TEX_MEM / TEX_NPOT | Aviso/Aviso/Info | texturas grandes, memória, não-potência de 2 (Android) |
| LIGHTS / SHADOWS / PARTICLES | Aviso | quantidade acima da meta do perfil |
| COLLIDER | Aviso | colisor de malha em objeto dinâmico ou convexo/malha com > 2000 tris |
| FILE_MISSING | Erro | imagens, áudios e bibliotecas ausentes |
| AUDIO_BIG | Aviso | áudio > 5 MB |

## Limites honestos
- Os limites dos perfis são **valores iniciais, não medidos** em hardware. Ajuste em `scene_checker_core.BUDGETS` quando o
  Profiler existir. Draw calls e memória são **estimativas** (memória de textura sem compressão GPU, malha ≈ 32 B/vértice).
- Triângulos usam a malha base; "Usar modificadores" conta após modificadores (mais lento).
- Não verifica compatibilidade de materiais/recursos com o runtime (depende do renderer, ainda sem GPU real) nem uso de
  partículas/luzes **do Fanatic Renderer**: olha os objetos do Blender.
- Sem correções automáticas (o plano pedia só "quando segura, com confirmação"): fica para o addon de otimização.

## Testes
`tests/fanatic/test_module8.py`: 15 verificações das regras (sem Blender). **A coleta, o timer e o painel não foram
executados no Blender/UPBGE real** — só compilados. Pode haver erros de API (ex.: `loop_total`, `ob.game.*`) que só
aparecem lá; o código tem fallbacks e o timer captura exceções e imprime no console.

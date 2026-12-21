# Registro de progresso
Legenda: ✅ concluído e testado · 🟡 parcial · ⬜ pendente · ⛔ bloqueado

## Módulo 1 — Fundação (refeito sobre UPBGE 0.36.1)
| Item | Estado | Observação |
|---|---|---|
| Inspeção do UPBGE 0.36.1 e arquitetura | ✅ | `ARCHITECTURE.md` |
| Arquivo de projeto + versão | ✅ | JSON atômico, esquema versionado, testes |
| Painéis/menu/atalho/Game Camera/validação (addon) | 🟡 | Só com `bpy` falso; **não rodado no Blender 3.6 real** |
| Núcleo C++ `bf_fanatic_core` | 🟡 | Testes C++ independentes passaram; configuração CMake isolada dos módulos passou, mas o build completo dos módulos excedeu o tempo disponível. |
| `tools/fanatic/apply_to_upbge.py` | 🟡 | Corrigido caminho do pacote; agora recusa sobrescrita sem `--force` e cria backup com `--force`; teste automatizado em árvore UPBGE simulada. Ainda falta validar numa cópia completa do UPBGE. |
| Compilar o UPBGE | ⛔ | Sem `lib/` e sem compilador |

## Módulo 2 — Fanatic Renderer
Ver tabela em `MODULE2_RENDERER.md`. Resumo: lógica independente de GPU ✅ testada (201 verificações em C++ com sanitizers); protótipo Vulkan ✅ em Vulkan por software; **nada desenha em GPU real, janela ou Android** ⬜; testes em hardware seu ⬜.

## Módulo 3 — Fanatic Physics
Ver `MODULE3_PHYSICS.md` (tabela item a item). Resumo: backend Jolt recomendado após protótipo com Bullet; rigid bodies, juntas, cordas, tecido, soft body, personagem, flutuação e vento ✅ testados; colisor de malha, veículos, desenho no editor, integração com o motor do UPBGE e testes no seu hardware ⬜.

## Módulo 4 — Fanatic Runtime
Ver `MODULE4_RUNTIME.md`. Lógica de câmeras, cenas, triggers, loading, input, áudio e cutscenes ✅ testada (83 verificações); som real, desenho da loading screen, UI no editor e ligação ao loop do UPBGE ⬜.

## Módulo 5 — Fanatic UI
Ver `MODULE5_UI.md`. Widgets, bindings, HUD, menus, settings, navegação e MainMenu padrão ✅ testados (49 verificações); desenho na tela e editor visual ⬜.

## Módulo 6 — Asset Manager e pipeline
Ver `MODULE6_ASSETS.md`. Asset Manager, Texture Optimizer (redução + plano de formatos), One-Click Bake com backup/restauração ✅ testados no Blender real (bpy 5.0.1); miniaturas de modelos (`model_thumbs.py`, sem render do Blender, formatos `.obj .stl .ply .gltf .glb`) 🟡 sem teste no Blender real; compressão GPU real e exportador ⬜; não testado na UPBGE 0.36.1.

## Módulo 7 — Animações no runtime (escopo simplificado pelo Davi)
Ver `MODULE7_ANIMATION.md`. Lógica e script do jogo ✅ testados fora do Blender (29 verificações); painel, timer, actions geradas, registro do Component e `playAction` ⬜ **não testados no UPBGE real**. Compatibility Checker, Solid Game Preview, compositor e C++ ficaram fora de propósito.

## Módulo 8 — Scene Checker e estatísticas (escopo enxuto)
Ver `MODULE8_CHECKER.md`. Regras ✅ testadas fora do Blender (15 verificações); coleta, timer e painel ⬜ **não testados no Blender/UPBGE real**. One-Click Optimization, Profiler, streaming e otimizações de runtime ficaram fora de propósito.

## Módulo 9 — Save System e sistemas de jogo
Ver `MODULE9_SAVE.md`. Save manual/automático, formato com CRC, gravação segura com backup, migração, slots, estados, checkpoints, preferências e telas de slots ✅ testados (144 verificações, ASan/UBSan; demo de console executada); UPBGE real, CMake, Windows, desenho da UI, painel do editor para autosave e localização ⬜.

## Auditoria e correções em 2026-12-20
- Corrigidos caminhos do `test_python.py`, simulador `bpy` e teste de física.
- Corrigido o instalador: raiz do repositório correta, sem exclusão silenciosa; `--force` faz backup antes de substituir.
- O `source/CMakeLists.txt` agora liga as bibliotecas Fanatic ao alvo `ge_ketsji` quando disponível. Isso disponibiliza as bibliotecas no link, mas **não implementa chamadas/adaptadores no loop do jogo**.
- `tests/fanatic/run_all.sh` usa flags leves por padrão; sanitizers são configuráveis por `FANATIC_TEST_CXXFLAGS`; testes que exigem Blender real são opt-in com `FANATIC_RUN_BLENDER_TESTS=1` e `BLENDER_PYTHON`.
- Testes individuais executados: Python do módulo 1 (12), Renderer C++ (201), Runtime C++ (83), UI C++ (49), Assets C++ (26), Save C++ (144), Física básica (37), Animation logic (29), Scene Checker (15), pipeline/bake analysis e instalador seguro: passaram. Protótipo Vulkan pulado por falta de glslangValidator/headers.
- Não foi possível concluir o build CMake dos módulos dentro do tempo disponível; UPBGE completo, integração em jogo e Blender 3.6.2 real ainda não foram validados.

Módulo 10: ⬜ não iniciado.

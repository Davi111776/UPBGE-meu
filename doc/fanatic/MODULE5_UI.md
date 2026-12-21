# Módulo 5 — Fanatic UI, HUD e Menu System

Código: `source/fanatic/ui` (alvo `bf_fanatic_ui`, depende só do runtime). Testes: `tests/fanatic/test_ui.cc`
(49 verificações, ASan/UBSan). MainMenu padrão: `scripts/addons/fanatic_studio/runtime_data.py` + operador de criar projeto.

## Estado
| Item | Estado | Observação |
|---|---|---|
| Widgets: Panel, Text, Image, Button, ProgressBar, Crosshair, Toggle, Slider | ✅ | |
| Ancoragem, pivô, margens, escala por resolução, área segura, escala do usuário | ✅ | referência 1280x720, `set_reference` |
| Bindings por evento (barra, texto formatado, visibilidade, cor abaixo de limite, duas vias) | ✅ | só atualiza quando a variável MUDA |
| Animações (alpha, escala, deslocamento, fill) e estados Normal/Hover/Pressed/Focused/Disabled | ✅ | "reduzir movimento" aplica instantâneo |
| Mouse, touch (ponteiro), teclado e gamepad (navegação espacial, slider por direcional) | ✅ | ações `UIUp/Down/Left/Right/Accept/Cancel` |
| HUD padrão (mira, vida, stamina, munição, moedas, pontos, prompt de interação) + notificações | ✅ | |
| MainMenu, Pause, Settings, Controls, Credits, Loading como telas editáveis | ✅ | pilha de menus, "voltar", Cancel |
| Settings: áudio, UI, mouse, acessibilidade, qualidade, resolução; salvar/carregar | ✅ | resolução/qualidade só **notificam** `on_graphics_changed` |
| Reconfiguração de controles pela UI | ✅ | usa `InputManager::begin_rebind` |
| Layout em texto (`screen_to_text`/`load_screen_text`) com validação | ✅ | base do editor |
| Cena `MainMenu` + `fanatic_runtime.json` em projeto novo | ✅ lógica Python | **não testado no Blender real** (usa `bpy.data.scenes.new`) |
| **Desenhar** a UI na tela (fontes, imagens, GPU) | ⬜ | `build_draw_list()` gera comandos; falta o consumidor no renderer |
| Editor visual de HUD (arrastar widgets) dentro da Fanatic Studio | ⬜ | só o formato de texto e as telas prontas |
| Ligação ao loop real do UPBGE / janela / cursor | ⬜ | a plataforma chama `pointer_*` e `process_input` |
| Texto: medição/quebra de linha, fontes, localização | ⬜ | |

## Exemplo mínimo (HUD + menu ligados ao jogo)
```cpp
UIManager ui; ui.set_screen_size(w, h);
build_hud(ui); build_main_menu(ui, "MEU JOGO"); build_pause_menu(ui);
build_loading_screen(ui, rt.scenes.loading_config);
UIRuntimeGlue glue(ui, rt);                 // eventos scene:/game:, pausa, loading, HUD x cutscene
ui.vars.set("Stamina", 62);                 // a barra atualiza sozinha
// por quadro: rt.tick(...); glue.update(dt); auto cmds = ui.build_draw_list();
```
Teclas padrão da UI: setas/WASD, Enter/Espaço, Esc; gamepad estilo SDL (A=0, B=1, D-Pad 11–14).
Evite ligar a ação `Pause` do runtime à mesma tecla que `UICancel` sem necessidade: a glue ignora o Cancel no
quadro em que a pausa abre, mas Esc fecha a pausa nos quadros seguintes (comportamento esperado).

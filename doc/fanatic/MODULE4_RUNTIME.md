# Módulo 4 — Fanatic Runtime, cenas, input, áudio e transições

Código: `source/fanatic/runtime` (alvo CMake `bf_fanatic_runtime`, só C++17 + threads).
Dados do editor: `scripts/addons/fanatic_studio/runtime_data.py`. Testes: `tests/fanatic/test_runtime.cc`
(83 verificações, ASan/UBSan) e `test_runtime_data.py`.

## O que está pronto (✅ testado) e o que não está
| Item | Estado | Observação |
|---|---|---|
| Runtime separado do editor | ✅ | Não inclui nada de `editors/` nem `windowmanager/`; `Runtime` é a fachada |
| Game / Editor / Preview Camera independentes | ✅ | `resolve_play_view()` **nunca** devolve a vista do editor; sem câmera → aviso e `start()` falha |
| Múltiplas câmeras, troca por código, FOV/clip/aspect | ✅ | validação de valores |
| Transições suaves e animação de câmera por keyframes | ✅ | interromper uma transição parte do quadro atual |
| Trigger Volumes (caixa/esfera) Enter/Stay/Exit | ✅ | filtro por tag, condição C++, callback, `once`, cooldown; sem Enter repetido |
| Troca de cena + spawn de destino | ✅ | `SpawnPoint`, `default_spawn`, hook `on_spawn` |
| Loading screen: dados/estado, progresso, fade, tempo mínimo | ✅ | `LoadingScreenState` (imagem, texto, dica, barra/spinner) |
| **Desenhar** a loading screen | ⬜ | Módulo 5 (UI). O runtime só expõe o estado |
| Carregamento assíncrono (thread) e pré-carga | ✅ | falha de tarefa mantém a cena atual |
| Troca simples sem tela (`small_area`/`use_loading=false`) | ✅ | |
| Input: ações, teclado/mouse/gamepad, rebind, salvar/carregar | ✅ | |
| Touch: joystick virtual, botões, swipe, multitouch | ✅ lógica | **não** testado em Android real; a plataforma precisa chamar `touch_*` |
| Áudio: grupos, 2D/3D, atenuação, pan, prioridade, limite de vozes, eventos | ✅ lógica | |
| **Som real** (decodificar/tocar), streaming de verdade | ⬜ | só `NullAudioBackend`; backend real (ex.: miniaudio) ainda não escrito |
| Cutscenes por trigger/código: câmera, anim, som, evento, pausa, skip, devolver controle | ✅ | sem editor cinematográfico (como pedido) |
| Ferramentas de áudio no editor, UI para criar triggers/spawns no Blender | ⬜ | só o formato `fanatic_runtime.json` + validação |
| Integração com o loop do UPBGE / Fanatic Renderer / Physics | ⬜ | `tick()` recebe posições dos atores; ligar ao motor é a próxima etapa |
| Compilado dentro do UPBGE (CMake) | ⬜ | compilado só com `g++` fora do UPBGE |

## Uso mínimo
```cpp
Runtime rt;
rt.cameras.add_camera("Jogo", view); rt.cameras.set_game_camera("Jogo");
std::string aviso; if (!rt.start(&aviso)) { /* sem Game Camera */ }
rt.scenes.register_scene(vila); rt.scenes.load_initial("Vila");
rt.triggers.add(porta);                 // target_scene, spawn_point, cutscene, sound, event_name
rt.tick(dt, {{"p","player",pos}}, listener);
```
Limites conhecidos: `TriggerDesc::condition` deve ser sem efeitos colaterais; os callbacks rodam no fim do
`update`; o barramento de eventos tem trava contra laços (10000 eventos por quadro).

# Fanatic Studio — Módulos 1 a 9 (código-fonte, base UPBGE 0.36.1)

Fundação da Fanatic Studio sobre o UPBGE, conforme o Plano Mestre (18/12/2026).
Autor: Davi O. · Versão: 0.3.0 (código; a numeração dos arquivos de versão ainda marca 0.2.0)

## O que foi implementado
- `docs/ARCHITECTURE.md`: inspeção real do UPBGE enviado, camadas propostas,
  comparação de estratégias (A/B/C), riscos.
- `addons/fanatic_studio`: addon do editor (Python). Aba **Fanatic** na barra
  lateral do 3D View, painel na aba Scene, menu **Fanatic** no cabeçalho do 3D View,
  atalho Ctrl+Shift+Alt+F (validar). Funções: criar `fanatic_project.json`, definir a
  Game Camera da cena, validação básica.
- `source/fanatic/core`: biblioteca C++ mínima (`bf_fanatic_core`) com a versão.
  `editor/ runtime/ renderer/ physics/` só têm README com o contrato planejado.
- `tools/apply_to_upbge.py`: copia o addon e o código nativo para uma árvore do UPBGE
  e adiciona `WITH_FANATIC` ao CMake (idempotente, tem `--dry-run`).
- `tests/`: 12 testes Python + 1 teste C++.
- `example_project/make_example.py`: gera um projeto de exemplo dentro do Blender.

## Como usar
1. **Só o addon (sem compilar nada):** copie `addons/fanatic_studio` para a pasta de
   addons do seu Blender/UPBGE e ative "Fanatic Studio". Salve o `.blend` e use
   Fanatic > Create Project File.
2. **Sobre o código do UPBGE:** `python tools/apply_to_upbge.py CAMINHO/upbge-master`
   e depois siga o build normal do UPBGE (exige as bibliotecas `lib/*` e um
   compilador C++, que **não** vêm no ZIP).
3. **Testes:** `python tests/test_python.py` e
   `g++ -std=c++17 -Isource/fanatic/core source/fanatic/core/FN_version.cc tests/test_version.cc -o t && ./t`

## Dependências
Blender/UPBGE (GPL). Para o código nativo: CMake e compilador C++17. Nenhuma
biblioteca de terceiros foi adicionada neste módulo.

## Limitações conhecidas (leia)
- **Não foi executado dentro do Blender/UPBGE real.** A interface foi testada só com
  um `bpy` falso (registro/desregistro e lógica); ela pode ter erros que só aparecem
  no Blender de verdade.
- O CMake do núcleo não foi executado (sem `cmake` no ambiente); o C++ foi compilado
  direto com `g++`.
- O UPBGE enviado não pôde ser compilado aqui (`lib/*` vazio).
- O projeto de exemplo `.blend` não foi gerado; só o script que o gera.
- Atalho, painéis e Game Camera ainda **não afetam** Play/exportação: isso é o
  Módulo 4. Hoje a Game Camera é só um dado do projeto.

## Próximos passos
Decidir D1/D2 (`docs/DECISIONS.md`), testar o addon no seu Blender e, com sua
autorização, iniciar o Módulo 2 com o protótipo comparativo de API gráfica.

Licenças e avisos: `docs/LICENSES_AND_THIRD_PARTY.md`. Progresso: `docs/PROGRESS.md`.


## Módulo 2 (Fanatic Renderer)
`source/fanatic/renderer` (lógica independente de GPU) e `prototype_vulkan/`. Leia `docs/MODULE2_RENDERER.md` primeiro: ele diz o que existe e o que NÃO existe (nada desenha em GPU real ainda). Testes: `bash tests/run_all.sh`.


## Módulo 3 (Fanatic Physics)
`source/fanatic/physics` (interface `IPhysicsWorld`, backends Jolt e Bullet, cordas, tecido, soft body, personagem, vento, flutuação). Leia `docs/MODULE3_PHYSICS.md`.

## Árvore completa
O arquivo `FanaticStudio_UPBGE_0.36.1_Modulos_1-3.zip` é o código do UPBGE 0.36.1 **com estes módulos já aplicados** (`scripts/addons/fanatic_studio`, `source/fanatic`, `FANATIC_*` no CMake, docs em `doc/fanatic`, testes em `tests/fanatic`).

## Módulo 4 (Fanatic Runtime)
`source/fanatic/runtime` (câmeras, cenas, triggers, loading, input, áudio, cutscenes) e `fanatic_runtime.json` no addon. Leia `doc/fanatic/MODULE4_RUNTIME.md` (diz o que NÃO existe: som real, desenho da loading screen, ligação ao loop do UPBGE). Testes: `bash tests/fanatic/run_all.sh`.

## Módulo 5 (Fanatic UI)
`source/fanatic/ui` (HUD, menus, bindings, settings, glue com o runtime) e cena `MainMenu` padrão. Leia `doc/fanatic/MODULE5_UI.md` (diz o que NÃO existe: desenho na tela, editor visual).

## Módulo 6 (Asset Manager e pipeline)
Addon: `asset_pipeline.py`, `bake_analysis.py`, `material_bake.py`, `assets_ui.py`; C++: `source/fanatic/assets`. Leia `doc/fanatic/MODULE6_ASSETS.md` (o que foi testado no Blender real e o que NÃO existe: compressão GPU real, preview de modelos, exportador).

## Módulo 7 (Animações no runtime — versão simples)
Toda animação feita no editor (objeto, armature, Shape Keys, modificadores, constraints, nós de material, luz, câmera) vai sozinha para o runtime e é editável no painel Fanatic > Animações (Runtime). Leia `doc/fanatic/MODULE7_ANIMATION.md` (diz o que NÃO foi testado no UPBGE real).

## Miniaturas de modelos (Asset Manager)
`model_thumbs.py`: miniaturas de `.obj .stl .ply .gltf .glb` sem usar render do Blender. Ver o fim de `MODULE7_ANIMATION.md`.

## Módulo 8 (Scene Checker e estatísticas — versão enxuta)
Estatísticas ao vivo e verificação da cena por perfil de hardware (Android / PC fraco / médio / potente), sem alterar nada. Otimização com um clique e Profiler ficaram para addons futuros. Leia `doc/fanatic/MODULE8_CHECKER.md` (o que NÃO foi testado no Blender real).

## Módulo 9 (Save System e sistemas de jogo)
`source/fanatic/save`: formato `.fsav` com CRC, gravação segura (tmp + verificação + backup), slots manuais e automáticos em rodízio, migração de versão, política de autosave (intervalo, eventos, condições, momento seguro), máquina de estados, checkpoints, preferências e telas de slots na Fanatic UI. Demo de console em `doc/fanatic/example_project/save_demo.cc`. Leia `doc/fanatic/MODULE9_SAVE.md` (diz o que NÃO foi testado: UPBGE real, CMake, Windows, desenho da UI). Testes: `bash tests/fanatic/run_all.sh`.

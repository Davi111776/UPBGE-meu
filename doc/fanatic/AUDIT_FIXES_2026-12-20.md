# Fanatic Studio — correções da auditoria (2026-12-20)

## Alterações aplicadas

1. `tests/fanatic/test_python.py`
   - Corrigido cálculo da raiz do repositório (antes apontava para `tests/`).
   - Corrigido `sys.path` para `scripts/addons`.
2. `tests/fanatic/_fake_bpy.py`
   - Adicionadas propriedades, `UIList`, handlers/timers e previews mínimos usados pelo registro dos Add-ons.
   - O fake continua sendo apenas um stub de teste; não substitui o Blender real.
3. `tests/fanatic/build_physics_tests.sh`
   - Corrigido diretório raiz e caminhos dos casos de teste.
4. `tests/fanatic/run_all.sh`
   - Flags C++ leves por padrão (`-O0 -Wall -Wextra`) para reduzir custo em runners limitados.
   - `FANATIC_TEST_CXXFLAGS` permite trocar as flags; ASan/UBSan podem ser ativados explicitamente.
   - Testes que exigem `bpy` real só rodam com `FANATIC_RUN_BLENDER_TESTS=1`; o interpretador é selecionável por `BLENDER_PYTHON`.
   - Incluído teste de regressão do instalador.
5. `tools/fanatic/apply_to_upbge.py`
   - Corrigida a raiz do repositório e o caminho de origem do Add-on.
   - Não apaga mais diretórios existentes silenciosamente.
   - Destinos diferentes são recusados por padrão. `--force` cria cópia de backup timestampada antes de substituir.
   - Documentação de uso atualizada.
6. CMake
   - `source/CMakeLists.txt` liga as bibliotecas Fanatic ao alvo `ge_ketsji` quando `WITH_FANATIC`, `WITH_GAMEENGINE` e o alvo estão disponíveis.
   - O instalador injeta o mesmo bloco.
   - Isso torna as bibliotecas dependências de link do Ketsji; não cria ainda adaptadores nem chamadas aos sistemas no loop de jogo.
7. Documentação
   - Corrigidos caminhos dos scripts de teste e registrado o estado real da auditoria.

## Verificações executadas

- Testes Python do módulo 1: 12 passaram.
- Renderer C++: 201 verificações passaram.
- Runtime C++: 83 verificações passaram.
- UI C++: 49 verificações passaram.
- Asset Manager C++: 26 verificações passaram.
- Save System C++: 144 verificações passaram.
- Física básica CPU: 37 verificações passaram; 8 verificações adicionais passaram.
- Animação (lógica): 29 verificações passaram. O escopo simplificado foi mantido conforme decisão do projeto.
- Scene Checker: 15 verificações passaram.
- Pipeline de assets e análise de Bake: passaram.
- Instalador: teste automatizado de recusa de sobrescrita, backup e aplicação passou.
- `py_compile`: passou.
- Configuração CMake isolada dos módulos e verificação sintática do vínculo ao alvo `ge_ketsji`: passaram.

## Limitações ainda abertas

- O build CMake completo das bibliotecas Fanatic excedeu o tempo disponível nesta máquina de auditoria; não declarar build completo aprovado.
- O UPBGE completo não foi compilado nesta auditoria.
- O Add-on ainda precisa ser executado dentro do UPBGE 0.36.1 / Blender 3.6 real.
- Os módulos nativos estão ligados como bibliotecas ao alvo Ketsji, mas ainda faltam pontos de integração funcionais no loop do jogo, no renderer e nos sistemas de UI/áudio/física.
- O protótipo Vulkan não foi reexecutado nesta auditoria porque `glslangValidator` e os headers Vulkan não estavam disponíveis.
- Jolt/Bullet completos ainda precisam de uma execução de teste integrada com seus backends compilados.
- Nenhum teste Windows ou Android foi realizado.

## Como executar

```bash
bash tests/fanatic/run_all.sh
bash tests/fanatic/build_physics_tests.sh
python3 tests/fanatic/test_apply_script.py
```

Para sanitizers:

```bash
FANATIC_TEST_CXXFLAGS='-std=c++17 -O0 -g -fsanitize=address,undefined -Wall -Wextra' bash tests/fanatic/run_all.sh
```

Para testes que precisam de Blender real, configure `BLENDER_PYTHON` para o Python embutido da versão Blender/UPBGE em uso e defina `FANATIC_RUN_BLENDER_TESTS=1`.

## Segurança ao aplicar no UPBGE

Faça uma cópia de segurança da árvore UPBGE antes da aplicação. O instalador recusa diretórios Fanatic diferentes por padrão. Use `--force` somente depois de revisar a cópia de segurança que ele cria.

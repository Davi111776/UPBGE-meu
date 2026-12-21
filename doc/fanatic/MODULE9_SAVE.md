# Módulo 9 — Save System e sistemas de jogo

Código: `source/fanatic/save/` (C++17, sem dependências de terceiros). Testes: `tests/fanatic/test_save.cc` (144 verificações, com ASan/UBSan).
Demo: `doc/fanatic/example_project/save_demo.cc` (jogo de console; instruções de compilação no topo do arquivo).

## Arquivos
| Arquivo | Conteúdo |
|---|---|
| `FS_Value` | `Value`: dado dinâmico (null/bool/int64/número/texto/lista/objeto) + JSON. É o que o jogo monta para salvar. |
| `FS_Save` | Formato `.fsav`, CRC32, gravação segura, `SaveManager` (slots, migração), `AutoSave` (política). |
| `FS_Game` | `GameStateMachine`, `CheckpointManager`, `PrefsStore` (preferências do jogador). |
| `FS_Glue` | `GameSystems`: liga tudo ao `Runtime` (cenas, eventos, cutscenes) e à `UIManager` (telas de slots). |

## Formato do arquivo
Texto: linha 1 `FSAVE <formato> <crc32> <tamanho>`; depois metadados (JSON) e dados (JSON), uma linha cada.
O CRC e o tamanho detectam **truncamento e corrupção acidental**. **Não há criptografia nem assinatura**: o jogador pode editar o save à mão
(se o CRC for recalculado). Anti-trapaça não é objetivo deste módulo.

## Segurança dos dados (o que o código garante)
1. Grava em `slot.fsav.tmp`, força `fsync`, **relê e compara** antes de tocar no save atual.
2. Se o save atual é válido, ele vira `slot.fsav.bak`; só então o `.tmp` substitui o principal (`rename`). Falha na troca desfaz.
3. Um principal **inválido nunca sobrescreve um `.bak` bom**.
4. Carregar: principal inválido ou ausente → usa o `.bak` e avisa (`from_backup`). Save de versão **mais nova** **não** cai para o backup (o jogador precisa ser avisado).
5. `load()` nunca altera arquivos; migração roda em cópia e só vale se **todos** os passos funcionarem.
6. Ids de slot só aceitam `[A-Za-z0-9_-]{1,64}` (sem `../`).
Limite: a troca por `rename` é atômica em disco local (POSIX e NTFS). Em rede/nuvem/FAT o sistema operacional pode não garantir; o `.bak` cobre esse caso.

## Versões e migração
- `kFormatVersion`: contêiner (linha 1). Mais novo que o suportado → `TooNew`.
- `SaveManager::data_version`: versão **dos dados do seu jogo**. Registre `add_migration(v, fn)` (v → v+1). Faltou passo ou falhou → `MigrationFailed`, sem alterar nada.
- Aumente `data_version` sempre que mudar o significado/estrutura dos dados salvos.

## Save manual
`save_manual(n, nome)`, `save_slot(id)`, `load_slot(id)`, `continue_latest()`, `saves.list_slots()`, `saves.remove(id)`.
Metadados: nome, cena, checkpoint, data (UTC), tempo de jogo, progresso (0–1 = checkpoints alcançados/total, ou o que `fill_meta` definir), `extra` livre.
Salvar manualmente é **recusado** durante transição de cena, cutscene e carregamento (pausa é permitida).
`load_slot`: valida tudo (inclusive se a cena existe) **antes** de alterar o jogo; troca de cena se preciso e chama `apply` com a cena já ativa.

## Autosave (`gs.autosave.config`)
`enabled`, `timed` + `interval_s` (o relógio só anda quando seria seguro salvar), `on_checkpoint`, `on_area_change`, `events` (nomes do barramento),
`min_gap_s`, `max_per_hour`, `retry_window_s`. Slots automáticos em rodízio (`autosave_slots`, padrão 3; vazio/inválido primeiro, depois o mais antigo;
nunca destrói um slot de versão mais nova).
Segurança: `is_safe` (padrão do glue: runtime rodando, sem transição/cutscene/carregamento e estado `save_safe` se a máquina de estados estiver em uso)
+ `add_condition("boss", [&]{ return !em_boss; })` para suas regras. Momento inseguro → fica **pendente** e salva quando liberar; descarta após `retry_window_s`.
Falha de gravação não gera repetição em loop.

## Outros sistemas
- **Estados**: `GameStateMachine` (+ `add_default_states()`: MainMenu, Loading, Playing, Paused, Cutscene, GameOver), `change/push/pop`, transições restritas com `allow()`.
- **Checkpoints**: `add`, `activate` (emite `checkpoint:<id>` com a posição no barramento do Runtime e dispara autosave), restaurados no load (ids que deixaram de existir são ignorados).
- **Preferências**: `PrefsStore` (arquivo próprio, mesma gravação segura). Vídeo/áudio/acessibilidade continuam no `SettingsStore` do Módulo 5 (já atômico).
- **Eventos**: continuam no barramento do Runtime (Módulo 4); o Save System publica `checkpoint:<id>` e `save:loaded` e escuta `autosave.config.events`.
- **Localização/tradução**: avaliada e **não** feita (o plano diz que não bloqueia a v1). Os textos da UI do Save System são em português fixo no código.

## UI
`gs.add_menu_buttons()` cria as telas `SaveSlots` (só slots manuais) e `LoadSlots` (automáticos + manuais), grade de botões com rótulo
(nome · progresso · tempo · data UTC; "vazio", "[danificado]", "[versão mais nova do jogo]", "(recuperado)"), botão **Continuar**/**Carregar** no `MainMenu`
e **Salvar**/**Carregar** no `Pause`. Eventos `save:do:<slot>`, `save:load:<slot>`, `save:delete:<slot>`, `save:continue` são tratados em `ui.emit` (encadeado).
Chame `attach()` **depois** de configurar `ui.emit` e `scenes.on_scene_activated`.

## Responsabilidade do desenvolvedor
- O que entra em `collect`/`apply` é seu: o Save System não sabe o que é "inventário". Valide os dados em `apply` e devolva `false` + erro se forem inválidos.
- Não salve ponteiros, handles de GPU ou estado de threads; salve identificadores e valores.
- Mudou a estrutura? Aumente `data_version` e escreva a migração. Teste carregar saves antigos antes de lançar.
- Textos exibidos de saves de terceiros (nome do slot) vêm do arquivo: trate como entrada não confiável.
- Tudo é **single-thread**: chame do thread do jogo. Não há gravação assíncrona (saves grandes podem causar um engasgo).

## O que NÃO existe / não foi testado
- **Não compilado/testado dentro do UPBGE/Blender real**; o CMake do `save/` **não foi executado** (sem `cmake`): só `g++` direto. Hoje o código C++ não é chamado pelo loop do UPBGE (mesma situação dos Módulos 4–5).
- Sem desenho real da UI (a UI gera lista de desenho; nenhum backend desenha), sem confirmação de "sobrescrever?", sem botão de excluir por padrão, sem miniatura de screenshot (campo `extra` pronto para isso).
- Sem addon Python/painel do editor para configurar o autosave: configure em C++ (`gs.autosave.config`).
- Sem nuvem, criptografia, assinatura, compressão ou gravação assíncrona.
- Testado só em Linux; os caminhos `_commit`/`gmtime_s` (Windows) compilam por inspeção, **não foram compilados**.
- Datas são UTC (sem fuso local).

# Fanatic Studio — Arquitetura (Módulos 1 e 2, base UPBGE 0.36.1)

**[medido]** = lido/contado no código enviado. **[proposta]** = decisão minha, sujeita à sua aprovação.

## 1. Base inspecionada [medido]
| Item | Valor |
|---|---|
| Base | UPBGE **0.36.1** (`UPBGE_VERSION 36`, patch 1) sobre **Blender 3.6.2** (`BLENDER_VERSION 306`, patch 2), ciclo release |
| Tamanho | 14.934 arquivos, ~250 MB descompactado |
| Bibliotecas pré-compiladas (`lib/`) | **Não existem no ZIP** (nem pasta vazia) |
| Pasta `scripts/addons` | **Não existe** no ZIP; o script de aplicação a cria |
| Game engine (`source/gameengine`) | 464 arquivos C++/headers, ~112,5 mil linhas, 13 subsistemas |
| Física | Bullet (`extern/bullet2`, zlib). O `README.blender` diz "upstream 3.07", mas a constante `BT_BULLET_VERSION` no código é **289** (API 2.89); com 2 patches locais (inércia, colisão) |
| Áudio | Audaspace (`extern/audaspace`, Apache 2.0) |
| Em `extern/` | `vulkan_memory_allocator`, `tinygltf`, `recastnavigation`, `renderdoc`, `json`, `Eigen3`, `draco`… (sem `volk`, sem Jolt) |
| GPU module do Blender 3.6 | tem pasta `gpu/vulkan` (69 arquivos), backend experimental do Blender; **não** foi avaliado |

### Subsistemas do game engine (linhas) [medido]
Ketsji 34.910 · GameLogic 24.123 · VideoTexture 11.473 · Physics 9.183 · Rasterizer 8.685 · Converter 8.394 · Expressions 7.136 · GamePlayer 2.298 · SceneGraph 2.108 · Device 1.497 · Launcher 1.493 · Common 783 · BlenderRoutines 434.

### Acoplamento do jogo com GPU/EEVEE do Blender [medido]
Em `source/gameengine`: 19 arquivos incluem `GPU_*`/`DRW_*`/`eevee_*`; 231 chamadas `GPU_*()`, 39 `DRW_*()`, 2 `EEVEE_*()` e 113 chamadas `gl*()` diretas (contagem por expressão regular; é uma estimativa, não uma análise de dependências). Conclusão: o jogo hoje **desenha pelo Blender**. Para um runtime independente, essas chamadas precisam passar por uma interface própria (ver `IRenderDevice`).

## 2. Camadas [proposta]
Editor (UPBGE/Blender + addon `fanatic_studio`) → Engine Core (interfaces) → Renderer / Physics / Audio / Input / Assets → Runtime independente (Windows/Android). Regras: o Core e o Runtime não incluem cabeçalhos de `source/blender/editors` nem `windowmanager`; backends gráficos/físicos ficam atrás de interfaces; ferramentas de edição entregam só o resultado ao runtime.

## 3. Estratégia [proposta] — opção C (híbrida)
| Opção | Resumo | Observação |
|---|---|---|
| A. Fork compilado do UPBGE | Modifica o C++ do editor/engine | Exige compilador, `lib/` e builds longos |
| B. Só addon Python | Sem compilar o Blender | Limitado à API Python |
| **C. Híbrida (adotada até agora)** | Editor = addon; núcleo nativo (`source/fanatic`) compilado à parte; fork só se necessário | Já funciona para os Módulos 1 e 2 |

## 4. Dados do projeto
`scene.fanatic` (dentro do `.blend`): Game Camera, perfil de qualidade, nome. `fanatic_project.json` (ao lado do `.blend`): identidade, versão, plataformas, `schema_version` com ponto único de migração, gravação atômica.

## 5. Riscos
1. **Compilar o UPBGE 0.36.1**: faltam `lib/` e compilador; seu PC não tem compilador instalado (build em nuvem é a saída realista).
2. **Renderer próprio** é o maior risco do plano; ver `MODULE2_RENDERER.md`.
3. **Android**: nada validado em aparelho real.
4. **GPL**: código do UPBGE reutilizado herda GPL (ver `LICENSES_AND_THIRD_PARTY.md`).
5. **Python do Blender 3.6** é 3.10; o addon usa só recursos comuns, mas **não foi executado** em Blender real.

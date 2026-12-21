# Módulo 6 — Asset Manager e Pipeline de Recursos

Código: addon `scripts/addons/fanatic_studio` (`asset_pipeline.py`, `bake_analysis.py`, `material_bake.py`, `assets_ui.py`)
e `source/fanatic/assets` (alvo `bf_fanatic_assets`, C++17 puro, lado exportação/runtime).

## Testes feitos
- C++ `test_assets.cc`: 26 verificações (ASan/UBSan). Python puro: `test_asset_pipeline.py`, `test_bake_analysis.py`.
- **Blender real (bpy 5.0.1, Cycles CPU, headless):** `test_bpy_bake.py`, `test_bpy_bake_full.py`, `test_bpy_ops.py` — bake com
  Base Color, Roughness, Metallic, Normal, Emission, Alpha e AO; 2 objetos compartilhando material; UV automática;
  salvar em `fanatic_baked/`; restaurar; operadores de scan/otimização/bake via `bpy.ops`.
- **NÃO testado na UPBGE 0.36.1 (base Blender 3.6).** O código tenta nomes de sockets/atributos de 3.x e 4.x+, mas só foi
  executado em 5.0.1. A interface (painéis/lista) não foi aberta numa janela real.

## Estado
| Item | Estado | Observação |
|---|---|---|
| Lista de assets com busca por texto/pasta e filtro por tipo, "só não usados" | ✅ | pasta = categoria |
| Duplicados (tamanho + SHA-256), arquivos ausentes, referências quebradas, não usados | ✅ | relatório em texto `Fanatic Assets Report` |
| Manifesto `fanatic_assets.manifest` lido pelo C++ (`AssetRegistry`) | ✅ | dependências/raízes por cena: só no C++ por ora |
| Mesclar duplicados (`merge_duplicates`) | ✅ C++ | no editor, só **avisa** (não apaga arquivos) |
| Pré-visualização de texturas | ✅ | miniatura do arquivo |
| Pré-visualização de materiais | ✅ | `template_preview` do material ativo |
| Pré-visualização de **modelos** | ✅ | miniaturas `.obj .stl .ply .gltf .glb` (software, sem render do Blender); outros formatos com ícone |
| "Coleções" de assets definidas pelo usuário | ⬜ | só pastas |
| Texture Optimizer: reduzir resolução (256/512/1K/2K ou pelo perfil), perfis, regras por nome | ✅ | média por área; normal renormalizada; alpha sem franja escura |
| Originais preservados; cópias em `fanatic_optimized/<perfil>_<plataforma>_<alvo>/` + `optimization.json` | ✅ | o .blend não é alterado |
| Estimativa de memória/armazenamento por formato (com mipmaps) | ✅ | |
| **Compressão real** BC/ASTC/ETC2 | ⬜ | só **planejada** (formato escolhido por papel da textura); falta integrar um encoder |
| Preview/comparação antes/depois | ⚠️ | relatório com tamanhos e memória; **sem** comparação visual de pixels |
| One-Click Bake (6 canais + AO opcional), vários objetos/materiais, UV automática | ✅ | 256/512/1K/2K à escolha |
| Backup/restauração: original fica no .blend (fake user), slot troca para o baked | ✅ | restaurar por objeto; opção de apagar baked |
| Avisos de nós não suportados (Fresnel, Camera, Geometry, vidro, volume, animados...) | ✅ | sem prometer fidelidade perfeita |
| Pipeline de exportação "otimizar ao exportar quando autorizado" | ⬜ | o exportador ainda não existe; o plano e o manifesto já estão prontos |

## Como o bake funciona
Cada canal ligado a nós é assado via Emission temporário (cor exata, sem iluminação) — Base Color, Roughness, Metallic,
Alpha; Normal usa o bake NORMAL (espaço tangente) e AO o bake AO. Canais **não** ligados viram constantes no material novo
(copiados do original). Limites conhecidos: emissão acima de 1.0 é limitada pelo PNG de 8 bits; AO vira multiplicação na cor
base; só materiais com Principled BSDF ligado direto à saída são elegíveis; UV sobreposta ou fora de 0–1 dá resultado ruim
(há aviso); materiais compartilhados por vários objetos geram um baked por objeto.

## Formatos de GPU (pesquisa — a confirmar antes de integrar)
Plano atual: Desktop BC1 (cor sem alpha), BC3/BC7 (com alpha), BC4 (mapas de 1 canal), BC5 (normal); Android ASTC 4x4/6x6
(qualidade/equilibrado) ou ETC2/EAC (desempenho). Encoders candidatos (licenças a conferir antes de usar): astcenc (ASTC),
etcpak (ETC2/BC), bc7enc. Nada disso está no projeto ainda.

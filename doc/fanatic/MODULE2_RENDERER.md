# Fanatic Renderer — Módulo 2

## 1. Estado real (leia primeiro)
| Item do plano | Estado | O que existe |
|---|---|---|
| Arquitetura do renderer independente do Blender | 🟡 | `source/fanatic/renderer`: C++17 sem dependências e sem includes do Blender; `IRenderDevice` + `NullDevice` |
| API gráfica | 🟡 **não decidida** | Comparação abaixo + protótipo Vulkan 1.0 headless **rodando em Vulkan por software (CPU)** |
| Backend que desenha em GPU real / na janela / no Android | ⬜ | Nada. O protótipo não usa janela nem implementa `IRenderDevice` |
| Materiais PBR | 🟡 | Estrutura + validação + chave de pipeline (testados). **Sem shaders PBR** |
| Iluminação híbrida | 🟡 | Seleção de luzes dinâmicas por prioridade/distância/orçamento e de casters de sombra (testada); luz `Static` nunca entra no orçamento dinâmico. **Sem lightmaps, sem shader de luz, sem sombra desenhada** |
| Efeitos (Bloom, GodRays, Fog, SSR, AO, DoF, Outline, Volumétrico…) | 🟡 | Perfis, liga/desliga individual, grafo de passes com dependências (testados) e referência CPU do fog. **Nenhum efeito é desenhado** |
| Água interativa | 🟡 | Campo de alturas (onda 2D amortecida) + ondas ambientes + correnteza, testado numericamente. **Sem malha/shader** |
| Partículas | 🟡 | Simulação CPU (taxa, burst, cone, gravidade, vento/zonas, play/pause/stop/restart, local/global, limites por emissor e por cena), testada. **Sem desenho** |
| Otimização | 🟡 | Frustum culling, LOD por distância (com bias por perfil), batching/instancing, ordenação de transparentes, métricas de tempo de quadro. **Sem occlusion culling nem impostors** |
| Testes em hardware representativo (seu PC, Galaxy A15) | ⬜ | **Não feitos.** Só ambiente de desenvolvimento |

## 2. Protótipo Vulkan (o que provou e o que não provou)
`prototype_vulkan/`: instância/dispositivo Vulkan 1.0, render pass, pipeline, **desenho instanciado** (2 draw calls, 17 instâncias, dados por instância em segundo buffer), readback e 8 conferências de pixel — **todas passaram**, e `proto_output.png` é a imagem gerada. Rodou no **llvmpipe (Vulkan em CPU)**, não em GPU. Não prova: desempenho, janela/swapchain, Android, texturas/descritores, comportamento do driver da sua placa.

## 3. Escolha da API (comparação pedida pelo plano)
| Opção | Vantagens | Desvantagens |
|---|---|---|
| Vulkan 1.0 direto + VMA | Moderna, mesma API em Windows e Android, controle fino; já provada no protótipo | Verbosa; exige GPU/driver compatível (Android 7.0+ e depende do aparelho; PCs antigos podem não ter) |
| OpenGL 3.3 / OpenGL ES 3.0 | Simples, muito compatível | API legada; um backend para PC e outro para Android; menos controle |
| Direct3D 11/12 | Ótimo no Windows | Só Windows (não resolve Android) |
| bgfx / sokol_gfx / Diligent (camada pronta) | Menos código de backend | Dependência externa, menos controle; licença e manutenção a avaliar |
| WebGPU nativo (wgpu/Dawn) | Abstração moderna | Dependência grande; maturidade para este uso a avaliar |

**Recomendação provisória:** Vulkan 1.0 como backend principal atrás de `IRenderDevice`, com OpenGL ES 3.0/GL 3.3 como segundo backend **se** a sua placa de vídeo ou o Galaxy A15 exigirem. Fixar só depois de saber o modelo da GPU do PC e rodar o protótipo nele e no celular.

## 4. Técnicas candidatas
- **Água**: implementada em CPU (campo de alturas). Alternativas: textura de ondulação em GPU, Gerstner/senoides só em shader, FFT (pesado demais para o seu hardware). Proposta híbrida: CPU para consultas de jogo (boia, interação) + deslocamento em shader a partir de textura.
- **Partículas**: CPU (implementada) vs GPU (compute exige mais da API) vs híbrido; decidir após medir no alvo.
- **Lightmaps/bake**: depende do Módulo 6 (asset/bake); sem decisão aqui.

## 5. Números do ambiente de desenvolvimento (não representativos)
Xeon 2,1 GHz de nuvem, 1 núcleo, `-O2`: água 64×64 ≈ 0,018 ms/quadro, 128×128 ≈ 0,047 ms; 10 000 partículas ≈ 0,03 ms; culling+batching de 10 000 objetos ≈ 0,22 ms (1 754 visíveis, 1 754 → 420 draw calls). Servem só para comparar versões **na mesma máquina**; não dizem nada sobre o seu PC ou celular. (`tests/bench_renderer.cc`)

## 6. Perfis de qualidade
Low/Medium/High/Custom em `FR_Quality.cc`. **Valores iniciais não calibrados**, a ajustar com medições no Módulo 8.

## 7. Como testar
`bash tests/fanatic/run_all.sh` (Python, C++; protótipo Vulkan se houver glslangValidator e headers). Para ASan/UBSan, defina `FANATIC_TEST_CXXFLAGS="-std=c++17 -O0 -g -fsanitize=address,undefined"`.

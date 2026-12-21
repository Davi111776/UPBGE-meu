# Fanatic Physics — Módulo 3

## 1. Backend: protótipo e recomendação (ainda não é decisão final)
Os dois backends foram compilados e rodaram **a mesma bateria de 81 verificações** (queda livre, repouso e sono, restituição, atrito em rampa, pilha, camadas/máscaras, eventos de contato, plataforma cinemática, pêndulo e dobradiça com limite, raycast, forças/impulsos, regras de entrada inválida, determinismo, corda e ponte, flutuação e vento, personagem que empurra uma bola): **Jolt 5.7.0 (tag v5.7.0, MIT): 0 falhas; Bullet do UPBGE (API 2.89, zlib): 0 falhas.**

Comparativo (mesmas cenas, 1 thread, máquina de nuvem; **só vale para comparar entre si**, `docs/bench_physics_output.txt`):
| Cena | Jolt | Bullet |
|---|---|---|
| 1728 corpos (caixas/esferas) em pilha, ms por quadro | ~6,5 | ~13,3 |
| 512 corpos | dormem todos em poucos segundos | ~500 seguem ativos aos 6 s |
| Pilha de 10 caixas, 15 s | deriva 2,7 cm | deriva 1,9 m (quase cai) |
| 20 cordas x 16 segmentos | 0,28 ms | 0,37 ms |
| Alongamento máximo das cordas | 3% | 1% |

Ressalvas: o Bullet testado é o do UPBGE (2.89, antigo), e a semântica de sono é diferente (limiar angular no Bullet); o Jolt é bem mais novo e ativo. Licenças: Jolt MIT, Bullet zlib, ambas permissivas (você já preferiu bibliotecas sem GPL).
**Recomendação provisória: Jolt como backend principal, Bullet mantido como alternativa** (é o que o UPBGE já usa e não custa nada manter, pois ambos ficam atrás de `IPhysicsWorld`). Aguardando sua aprovação.

## 2. Estado de cada item do plano
| Item | Estado |
|---|---|
| Rigid bodies estático/dinâmico/cinemático; massa, gravidade, atrito, restituição, forças | ✅ testado nos 2 backends |
| Caixa, esfera, cápsula | ✅ |
| **Colisor de malha** | ⬜ não implementado |
| Jogador empurrando bola | ✅ (CharacterController, nos 2 backends) |
| Eventos de contato (início/fim) e camadas/máscaras | ✅ (camadas: 16 bits) |
| Juntas (esférica, dobradiça com limites), cordas, correntes, ponte | ✅ comprimento/massa/segmentos; **sem rigidez de dobra nem limite de ângulo entre elos**; carga/segmento acima de ~10x fica instável |
| Tecido (vento, colisão com esfera/caixa/chão, elasticidade, pinos que se movem) | ✅ CPU, 16x16 testado; sem auto-colisão e sem rasgo |
| Soft body (deformação e recuperação, pressão/volume) | ✅ CPU (42 partículas testado) |
| Character Controller | ✅ básico; **sem degraus, sem "colar" no chão, sem herdar plataformas** |
| Veículos | ⬜ não feito |
| Buoyancy | ✅ testado com água plana; **não** testado junto com a `WaterSurface` do Módulo 2 |
| Vento (corpos, tecido) | ✅; ligação com as partículas do Módulo 2 **não** testada |
| Sono de corpos parados, perfis Desktop/Mobile/Low, estatísticas (corpos ativos, ms) | ✅ (perfis: valores iniciais **não calibrados**) |
| Atualização seletiva de objetos distantes (`SelectiveSimulation`) | 🟡 escrita, **sem teste** |
| Linhas dos colisores para visualização | 🟡 geradas e testadas (caixa/esfera); **nada desenha no editor ainda** |
| Eventos/API C++ | ✅ `IPhysicsWorld` |
| Integração com o motor de jogo do UPBGE (substituir o uso do Bullet por esta camada) | ⬜ Módulo 4 |
| Testes em hardware seu (PC, Galaxy A15) | ⬜ |

## 3. Como testar
`bash tests/fanatic/build_physics_tests.sh` roda tecido/corpo mole e perfis/vento sem dependências. A bateria completa nos dois backends exige as bibliotecas compiladas: veja `tests/test_physics.cc` (compile com `-DFANATIC_PHYSICS_JOLT -DFANATIC_PHYSICS_BULLET`, os `.cc` de `source/fanatic/physics`, `libJolt.a` e o Bullet de `extern/bullet2/src`). Baixe o Jolt com `tools/fanatic/fetch_jolt.sh`.
O CMake de `physics/` (opções `WITH_FANATIC_PHYSICS_BULLET`/`_JOLT`) **não foi executado dentro do build do UPBGE**.

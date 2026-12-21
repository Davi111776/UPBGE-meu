# Decisões

## D1 — Versão-base do editor: RESOLVIDA
Base = **UPBGE 0.36.1 (Blender 3.6.2)**, enviada por você. O addon declara Blender 3.6+ (`bl_info`), **sem teste em Blender real**.

## D2 — Como compilar (aberta)
`lib/` não vem no ZIP e seu PC não tem compilador. Recomendação: build em nuvem (ex.: GitHub Actions) quando for preciso compilar o UPBGE; até lá, o addon e o núcleo `source/fanatic` não exigem isso.

## D3 — API gráfica (aberta, precisa de você)
Preciso saber **o modelo da placa de vídeo do PC** e se o driver aceita Vulkan (veja `dxdiag` ou o Gerenciador de Tarefas > Desempenho > GPU). Sem isso, a recomendação em `MODULE2_RENDERER.md` (Vulkan + GL como reserva) fica provisória.

## D4 — Demais decisões do plano (abertas)
Jolt vs Bullet (Módulo 3), partículas CPU/GPU, água, lightmaps/bake, conexão do Mobile Player, formato final de projeto, IDE C++, limites por perfil.

## D5 — Backend de física (aguardando você)
Recomendação: Jolt principal, Bullet alternativo (ver `MODULE3_PHYSICS.md`). Diga "aprovado" ou "manter Bullet".

# Módulo 7 — Animações no runtime (versão simples)

Escopo escolhido pelo Davi (substitui o texto do Plano Mestre para este módulo): **toda animação feita no
editor vai sozinha para o runtime e continua editável; animações de modificadores, Shape Keys etc. também.**
Nada de editor de animação novo, Compatibility Checker, Solid Game Preview ou compositor: ficam de fora.

Código: `scripts/addons/fanatic_studio/` — `runtime_anim_core.py` (lógica pura), `runtime_anim.py` (Blender),
`runtime_anim_game.py` (script que roda no jogo). Painel: 3D View > barra lateral > Fanatic > **Animações (Runtime)**.

## Como funciona
1. Um timer leve (2,5 s), o Save e o botão **Sincronizar** varrem a cena. Qualquer action nova ou alterada entra na lista.
2. Cada clip tem opções editáveis: no runtime sim/não, tocar ao iniciar, modo (uma vez / loop / ping-pong), velocidade,
   intervalo de frames próprio, blend in. As opções ficam no .blend e sobrevivem a novas sincronizações.
3. A animação em si é a action normal do .blend (não há cópia): editou no Dope Sheet/Graph Editor, o runtime já usa.
   O botão **Editar animação** seleciona o objeto do clip.
4. O addon grava `fanatic_animations.json` (ao lado do .blend) e um Text com o mesmo nome, copia o script do jogo para
   o Text `fanatic_anim.py` e mantém o objeto `FN_AnimationRuntime` com o Python Component `fanatic_anim.AnimRuntime`.
5. No Play, o Component toca os clips marcados com `playAction`. API para scripts do jogo: `bge.logic.fanatic_anim`
   (`play`, `stop`, `set_speed`, `is_playing`, `play_object`).

## O que entra (confirmado lendo `BL_Action.cpp` do UPBGE 0.36.1)
| Fonte | Tocado? | Observação |
|---|---|---|
| Action de objeto (transform) e de armature (pose) | ✅ | |
| Shape Keys (action da Key) | ✅ | só Relative |
| Modificadores | ✅ | **uma action por modificador** (ver abaixo); só os geométricos recalculam a malha |
| Constraints e propriedades custom | ✅ | mesma regra do modificador |
| Nós de material (action do node tree) | ✅ | |
| Luz e câmera (action dos dados) | ✅ | |
| Propriedades do material (fora dos nós), Drivers, NLA | ⚠️ | **não** tocados/garantidos: o painel avisa |

**Por que há actions `FN_…`:** o UPBGE só olha o *primeiro* canal da action para decidir se ela é de um modificador/constraint/
propriedade. Uma action misturando transform e modificadores, ou dois modificadores, não funcionaria. O addon cria, para cada
modificador/constraint/propriedade, uma action `FN_<original>__<tipo>_<nome>` (com fake user) copiada da original e a mantém
atualizada a cada sync. **Edite sempre a action original**; as `FN_` são regravadas (e removidas quando não há mais origem).

## Testes feitos
`tests/fanatic/test_module7.py` (29 verificações, sem Blender): classificação de canais, preservação das opções editadas,
layers, manifesto, intervalo próprio, script do jogo com `bge` falso, miniaturas (OBJ, GLB, cache, arquivo ruim).

## NÃO testado (seja cético até rodar no seu UPBGE)
- Nada disto foi aberto no Blender/UPBGE real: painel, timer, geração das actions `FN_`, registro automático do Component
  (`logic.python_component_register`) e o `playAction` de cada tipo. Se o Component não for registrado sozinho, o painel
  mostra um erro: adicione `fanatic_anim.AnimRuntime` ao objeto `FN_AnimationRuntime` (aba Logic).
- Instâncias criadas com `addObject` não tocam sozinhas: chame `logic.fanatic_anim.play_object(obj)`.
- Não há controle por C++ (o plano pedia); este módulo é só Python + manifesto. O manifesto é simples de ler no C++ depois.

# Miniaturas de modelos (Asset Manager)
`model_thumbs.py`: gera PNG em `fanatic_thumbs/` por rasterização em software (numpy), **sem render do Blender**.
Formatos: `.obj .stl .ply .gltf .glb`. Outros (`.fbx .dae .blend …`) ficam com ícone. Aparecem na lista de assets e em
tamanho maior no detalhe; são geradas ao escanear (até 6 s) ou pelo botão **Gerar miniaturas**. Cache invalida quando o
arquivo muda. Sem materiais/texturas: é uma silhueta sombreada (flat shading).

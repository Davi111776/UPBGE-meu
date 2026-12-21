# Fanatic: Eevee para jogos mesclado (UPBGE 0.36.1)

Mescla do fanatic_overlay.zip (passos 1-7 + Eevee) na árvore BGE_FINAL.

## Eevee
1. Perfis Baixa/Média/Alta + contador de FPS: Pausa > Configurações (prefs em saves_<blend>/prefs.json).
2. Orçamento de luzes/sombras: Baixa 4 luzes/1 sombra, Média 8/2; Sun sempre priorizado; LightPriority (Int) na luz.
3. Filtros 2D na câmera (Game Properties Float): Outline (Média/Alta), GodRays (Média/Alta), Flare (só Alta).

## Alterações além do overlay
- source/CMakeLists.txt: removido target_link_libraries cross-diretório (quebraria o configure, CMP0079).
- source/gameengine/Ketsji/CMakeLists.txt: INC e LIB dos módulos Fanatic ligados aqui.
- source/fanatic/ui/FUI_Presets.h/.cc: flag pause_menus_; só fecha submenus abertos pela pausa (corrige regressão no test_ui).
- tests/fanatic/test_pause_settings.cc (novo) e run_all.sh.

## Verificado (Linux, fora do build completo)
run_all.sh verde; testes de física; sintaxe de KX_FanaticGraphics.cpp (headers reais Fanatic/DNA/moto, stubs da engine); sintaxe do FP_BulletWorld.cc.
## NÃO verificado
Compilação MSVC/Blender completo, execução em jogo, compilação dos shaders em GPU.
Precisa do build-windows.yml do pacote fanatic_runtime_passo1.zip.

#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Aplica a Fanatic Studio (Módulos 1 e 2) sobre uma árvore de código do UPBGE 0.36.x.

Uso:
    python tools/fanatic/apply_to_upbge.py CAMINHO/upbge-0.36.1 [--dry-run] [--force]

O que faz (e só isto):
 1. Copia scripts/addons/fanatic_studio  -> <upbge>/scripts/addons/fanatic_studio
    (a pasta scripts/addons não existe no ZIP do 0.36.1; é criada)
 2. Copia source/fanatic         -> <upbge>/source/fanatic
 3. Insere em <upbge>/CMakeLists.txt a opção WITH_FANATIC (logo após WITH_GAMEENGINE)
 4. Insere em <upbge>/source/CMakeLists.txt o add_subdirectory(fanatic)

É idempotente (rodar duas vezes não duplica nada) e não altera nenhum outro
arquivo do UPBGE. Para desfazer: apague as duas pastas copiadas e remova os
trechos marcados com "# FANATIC".
"""
import argparse
import filecmp
import os
import shutil
import sys
from datetime import datetime

HERE = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

OPTION_MARK = "# FANATIC: opção"
OPTION_BLOCK = (
    f'{OPTION_MARK}\n'
    'option(WITH_FANATIC "Build Fanatic Studio native modules" ON)\n'
)
SUBDIR_MARK = "# FANATIC: módulos nativos"
SUBDIR_BLOCK = (
    f'\n{SUBDIR_MARK}\n'
    'if(WITH_FANATIC)\n'
    '  add_subdirectory(fanatic)\n'
    'endif()\n'
    '\n# FANATIC: ligação das bibliotecas ao alvo do Game Engine.\n'
    'if(WITH_FANATIC AND WITH_GAMEENGINE AND TARGET ge_ketsji)\n'
    '  target_link_libraries(ge_ketsji PRIVATE\n'
    '    bf_fanatic_core bf_fanatic_renderer bf_fanatic_physics\n'
    '    bf_fanatic_runtime bf_fanatic_ui bf_fanatic_assets\n'
    '    bf_fanatic_save bf_fanatic_save_glue)\n'
    'endif()\n'
)
ANCHOR = 'option(WITH_GAMEENGINE    "Enable Game Engine" ON)'


def log(msg):
    print(msg)


def same_tree(src, dst):
    if not os.path.isdir(dst):
        return False
    comparison = filecmp.dircmp(src, dst, ignore=["__pycache__", "*.pyc"])
    if comparison.left_only or comparison.right_only or comparison.diff_files or comparison.funny_files:
        return False
    return all(same_tree(os.path.join(src, name), os.path.join(dst, name))
               for name in comparison.common_dirs)


def copy_tree(src, dst, dry, force=False):
    log(f"  copiar {os.path.relpath(src, HERE)} -> {dst}")
    if os.path.exists(dst):
        if same_tree(src, dst):
            log("    destino já está atualizado; preservando")
            return
        if not force:
            raise RuntimeError(
                f"destino já existe e contém alterações: {dst}. "
                "Use --force para criar backup e substituir."
            )
        stamp = datetime.now().strftime("%Y%m%d-%H%M%S")
        backup = f"{dst}.fanatic-backup-{stamp}"
        log(f"    backup de segurança: {backup}")
        if not dry:
            shutil.copytree(dst, backup, ignore=shutil.ignore_patterns("__pycache__", "*.pyc"))
    if dry:
        return
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    if os.path.exists(dst):
        shutil.rmtree(dst)
    shutil.copytree(src, dst, ignore=shutil.ignore_patterns("__pycache__", "*.pyc"))


def patch_file(path, mark, edit, dry):
    with open(path, "r", encoding="utf-8", newline="") as fh:
        text = fh.read()
    if mark in text:
        log(f"  {os.path.relpath(path)}: já aplicado, nada a fazer")
        return True
    new = edit(text)
    if new is None:
        return False
    log(f"  {os.path.relpath(path)}: inserindo bloco '{mark}'")
    if not dry:
        with open(path, "w", encoding="utf-8", newline="") as fh:
            fh.write(new)
    return True


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("upbge_root")
    ap.add_argument("--dry-run", action="store_true")
    ap.add_argument("--force", action="store_true",
                    help="substitui destinos diferentes somente após criar backup")
    args = ap.parse_args()
    root = os.path.abspath(args.upbge_root)

    top_cmake = os.path.join(root, "CMakeLists.txt")
    src_cmake = os.path.join(root, "source", "CMakeLists.txt")
    for p in (top_cmake, src_cmake, os.path.join(root, "scripts", "startup")):
        if not os.path.exists(p):
            sys.exit(f"ERRO: '{p}' não existe. Isto não parece a raiz do UPBGE.")

    log(f"Aplicando Fanatic Studio em {root}" + (" (dry-run)" if args.dry_run else ""))
    try:
        copy_tree(os.path.join(HERE, "scripts", "addons", "fanatic_studio"),
                  os.path.join(root, "scripts", "addons", "fanatic_studio"),
                  args.dry_run, args.force)
        copy_tree(os.path.join(HERE, "source", "fanatic"),
                  os.path.join(root, "source", "fanatic"),
                  args.dry_run, args.force)
    except RuntimeError as exc:
        sys.exit(f"ERRO: {exc}")

    def edit_top(text):
        nl = "\r\n" if "\r\n" in text else "\n"
        idx = text.find(ANCHOR)
        if idx < 0:
            log(f"ERRO: âncora '{ANCHOR}' não encontrada em CMakeLists.txt; "
                "o UPBGE pode ter mudado. Adicione a opção manualmente.")
            return None
        end = text.find("\n", idx) + 1
        return text[:end] + OPTION_BLOCK.replace("\n", nl) + text[end:]

    def edit_src(text):
        nl = "\r\n" if "\r\n" in text else "\n"
        return text.rstrip("\r\n") + nl + SUBDIR_BLOCK.replace("\n", nl)

    ok = patch_file(top_cmake, OPTION_MARK, edit_top, args.dry_run)
    ok = patch_file(src_cmake, SUBDIR_MARK, edit_src, args.dry_run) and ok
    if not ok:
        sys.exit(1)
    log("Concluído.")


if __name__ == "__main__":
    main()

"""Testa a instalação segura do pacote Fanatic em uma árvore UPBGE temporária."""
import os
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SCRIPT = ROOT / "tools" / "fanatic" / "apply_to_upbge.py"


def make_upbge(root: Path):
    (root / "source").mkdir(parents=True)
    (root / "scripts" / "startup").mkdir(parents=True)
    (root / "scripts" / "addons" / "fanatic_studio").mkdir(parents=True)
    (root / "CMakeLists.txt").write_text(
        'option(WITH_GAMEENGINE    "Enable Game Engine" ON)\n', encoding="utf-8")
    (root / "source" / "CMakeLists.txt").write_text("# source\n", encoding="utf-8")
    (root / "scripts" / "addons" / "fanatic_studio" / "user.txt").write_text(
        "keep me", encoding="utf-8")


with tempfile.TemporaryDirectory() as temp:
    target = Path(temp) / "upbge"
    make_upbge(target)

    # Dry-run must not mutate user files.
    dry = subprocess.run([sys.executable, str(SCRIPT), str(target), "--dry-run"],
                         capture_output=True, text=True)
    assert dry.returncode != 0 and "--force" in dry.stdout + dry.stderr
    assert (target / "scripts" / "addons" / "fanatic_studio" / "user.txt").exists()

    # Normal mode must refuse destructive replacement.
    safe = subprocess.run([sys.executable, str(SCRIPT), str(target)],
                          capture_output=True, text=True)
    assert safe.returncode != 0 and "Use --force" in safe.stdout + safe.stderr
    assert (target / "scripts" / "addons" / "fanatic_studio" / "user.txt").exists()

    # Explicit force creates a timestamped backup before replacement.
    forced = subprocess.run([sys.executable, str(SCRIPT), str(target), "--force"],
                            capture_output=True, text=True)
    assert forced.returncode == 0, forced.stdout + forced.stderr
    backups = list((target / "scripts" / "addons").glob("fanatic_studio.fanatic-backup-*"))
    assert len(backups) == 1
    assert (backups[0] / "user.txt").read_text(encoding="utf-8") == "keep me"
    assert (target / "scripts" / "addons" / "fanatic_studio" / "__init__.py").exists()
    assert "# FANATIC: opção" in (target / "CMakeLists.txt").read_text(encoding="utf-8")
    assert "# FANATIC: módulos nativos" in (target / "source" / "CMakeLists.txt").read_text(encoding="utf-8")

print("apply_to_upbge: instalação segura, backup e CMake ok")

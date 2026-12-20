"""cook.py reports bad inputs with one diagnostic line instead of a traceback."""
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

script, original, tool = map(Path, sys.argv[1:])


def run(source, target, cooker_tool):
    return subprocess.run([sys.executable, script, source, target, cooker_tool],
                          check=False, capture_output=True, text=True, timeout=35)


def expect_diagnostic(result, fragment):
    assert result.returncode == 1, (result.returncode, result.stdout, result.stderr)
    assert "Traceback" not in result.stderr, result.stderr
    lines = result.stderr.strip().splitlines()
    assert len(lines) == 1 and lines[0].startswith("cook.py: ") and fragment in lines[0], result.stderr


with tempfile.TemporaryDirectory(prefix="ember-cook-errors-") as root:
    root = Path(root)
    missing = run(root / "absent", root / "out-missing", tool)
    expect_diagnostic(missing, "ember.catalog")

    bad = root / "bad-header"
    shutil.copytree(original, bad)
    (bad / "ember.catalog").write_text("not a catalog\n")
    expect_diagnostic(run(bad, root / "out-bad", tool), "Unsupported catalog header")

    expect_diagnostic(run(original, root / "out-tool", root / "absent-tool"), "absent-tool")

    good = run(original, root / "out-good", tool)
    assert good.returncode == 0 and good.stderr == "", (good.returncode, good.stderr)

print("cook error diagnostics ok")

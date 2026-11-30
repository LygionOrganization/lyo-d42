"""Locate the installed Visual C++ toolchain for Windows host tests."""
import os
from pathlib import Path
from shutil import which
import subprocess


def find_vcvars64():
    vswhere = which("vswhere.exe")
    program_files = os.environ.get("ProgramFiles(x86)") or os.environ.get("ProgramFiles")
    if not vswhere and program_files:
        installed = Path(program_files) / "Microsoft Visual Studio/Installer/vswhere.exe"
        if installed.is_file():
            vswhere = str(installed)
    if not vswhere:
        raise SystemExit("vswhere.exe was not found. Install Visual Studio with Desktop development with C++.")

    result = subprocess.run(
        [vswhere, "-latest", "-products", "*", "-requires", "Microsoft.VisualStudio.Component.VC.Tools.x86.x64",
         "-find", r"VC\Auxiliary\Build\vcvars64.bat", "-utf8"],
        check=True, capture_output=True, encoding="utf-8",
    )
    path = result.stdout.strip()
    if not path or not Path(path).is_file():
        raise SystemExit("The Visual C++ x64 build tools were not found. Install the MSVC x64/x86 component.")
    return Path(path)

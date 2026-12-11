"""TurkScore Windows zip: packs the local build (build.install) the way the releases ship it.

    python -I -X utf8 makam/paket/paketle.py 0.5.1 <output folder>

The zip holds one TurkScore folder:
    TurkScore.exe                 the launcher (makam/paket/baslatici), starts App\\TurkScore\\bin\\TurkScore.exe
    TurkScore.bat                 the same, if the launcher is blocked
    Masaustune-kisayol-ekle.bat   a desktop shortcut made on the user's own computer
    OKUBENI.txt
    App\\TurkScore\\...           the program (build.install\\App\\TurkScore) without bin\\bona,
                                  the speech package that ships on its own (bona-x.y releases)
    Data\\                        empty: settings are made at the first start
MuseScore's PortableApps leftovers (help.html, Other, App\\AppInfo, App\\readme.txt) and the personal
settings in build.install\\Data stay out. No .lnk: a shortcut keeps the absolute path of the folder it
was made in (on another computer it did not open, here it opened an older TurkScore).
"""

import shutil
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
SRC = HERE.parent.parent
INSTALL = SRC / "build.install" / "App" / "TurkScore"
EXCLUDE_DIRS = {INSTALL / "bin" / "bona"}


def main() -> int:
    if len(sys.argv) != 3:
        print(__doc__)
        return 2
    version, out = sys.argv[1], Path(sys.argv[2]).resolve()

    exe = INSTALL / "bin" / "TurkScore.exe"
    launcher = HERE / "baslatici" / "TurkScore.exe"
    for needed in (exe, launcher):
        if not needed.exists():
            print(f"bulunamadı: {needed}")
            return 1

    readme = (HERE / "OKUBENI.txt").read_text(encoding="utf-8-sig")
    if f"TurkScore {version} " not in readme.splitlines()[0]:
        print(f"OKUBENI.txt başlığı {version} değil: {readme.splitlines()[0]}")
        return 1

    root = out / "TurkScore"
    if root.exists():
        shutil.rmtree(root)
    (root / "Data").mkdir(parents=True)

    def ignore(folder, names):
        return [n for n in names if Path(folder) / n in EXCLUDE_DIRS]

    shutil.copytree(INSTALL, root / "App" / "TurkScore", ignore=ignore)
    shutil.copy2(launcher, root / "TurkScore.exe")
    for name in ("TurkScore.bat", "Masaustune-kisayol-ekle.bat", "OKUBENI.txt"):
        shutil.copy2(HERE / name, root / name)

    zip_path = out / f"TurkScore-{version}-Windows.zip"
    if zip_path.exists():
        zip_path.unlink()
    subprocess.run([r"C:\Windows\System32\tar.exe", "-a", "-cf", zip_path.name, "TurkScore"], cwd=out, check=True)
    print(f"{zip_path} ({zip_path.stat().st_size / 1e6:.0f} MB)")
    return 0


if __name__ == "__main__":
    sys.exit(main())

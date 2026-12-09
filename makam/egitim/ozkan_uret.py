# SPDX-License-Identifier: GPL-3.0-only
"""TurkScore: copies the İsmail Hakkı Özkan seyir transcriptions into share/ozkan-seyirleri
for the "İsmail Hakkı Özkan Seyirleri" tab of the Learn page (LearnPageModel::ozkanLessons).

Source: the beste2mscx texts and scores in <besteler>/ozkan-seyirleri (default:
%USERPROFILE%/Desktop/MakamNota/besteler/ozkan-seyirleri). Each NN-<slug>-<k>.txt/.mscx pair
is copied; the card text file gets title (makam name), altbaslik (form · usul), notlar
(source credit), link (the TDV İslâm Ansiklopedisi article, islamansiklopedisi.org.tr/<slug>) and
renk (a pastel card colour, one per makam).

The cards follow the makam order of the archive's distribution map (number of works per makam,
nota_arsiv.html, 2026-12-09): makams in its first 15 go to the first section, the rest to the second.

    python makam/egitim/ozkan_uret.py [besteler/ozkan-seyirleri]
"""
import colorsys
import io
import os
import re
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.normpath(os.path.join(HERE, "..", "..", "share", "ozkan-seyirleri"))
SRC = sys.argv[1] if len(sys.argv) > 1 else os.path.join(
    os.environ.get("USERPROFILE", ""), "Desktop", "MakamNota", "besteler", "ozkan-seyirleri")

# slug -> rank in the distribution map (1 = most works)
MAP_RANK = {
    "nihavend--musiki": 1, "hicaz--musiki": 2, "rast": 3, "huzzam": 4, "ussak": 5, "kurdili-hicazkar": 6,
    "huseyni": 7, "muhayyer-kurdi": 8, "mahur": 9, "segah": 10, "hicazkar": 11, "saba": 13, "suzinak": 14,
    "muhayyer": 16, "kurdi": 17, "evic": 21, "nikriz": 22, "sultaniyegah": 23, "suzidil": 24, "sehnaz": 26,
    "sedaraban": 27, "sevkefza": 28, "neva": 30, "ferahnak": 31, "isfahan--musiki": 32, "neveser": 33,
    "gerdaniye": 35, "nisaburek": 36, "ferahfeza": 37, "yegah": 38, "hisar-buselik": 39, "tahir": 40,
    "dugah": 41, "mustear": 42, "evc-ara": 43, "zavil": 44, "tahir-buselik": 45, "dilkes-haveran": 47,
    "cargah": 48, "gulizar": 53, "muhayyer-sunbule": 54, "saba-zemzeme": 57, "nuhuft": 58, "hisar--musiki": 59,
    "sevkutarab": 60, "pencgah": 64, "sazkar": 65, "rahatulervah": 66, "suzidilara": 68, "pesendide": 80,
    "muhayyer-buselik": 83, "rahatfeza": 150,
}
TOP = 15
SECTIONS = ("1-En çok kullanılan 15 makam", "2-Diğer makamlar")
NAME = re.compile(r"\d+-(.+)-\d+$")


def pastel(i):
    r, g, b = colorsys.hls_to_rgb((i * 0.618034) % 1.0, 0.86, 0.6)
    return "#%02x%02x%02x" % (round(r * 255), round(g * 255), round(b * 255))


def tags_of(path):
    tags = {}
    for line in io.open(path, encoding="utf-8-sig"):
        m = re.match(r"#\s*(\w+):\s*(.*)$", line.strip())
        if m:
            tags[m.group(1)] = m.group(2).strip()
        elif line.startswith("m"):
            break
    return tags


def main():
    names = sorted(f[:-4] for f in os.listdir(SRC)
                   if re.match(r"\d+-.+-\d+\.txt$", f) and os.path.exists(os.path.join(SRC, f[:-4] + ".mscx")))
    if os.path.isdir(OUT):
        for f in os.listdir(OUT):
            full = os.path.join(OUT, f)
            if os.path.isdir(full):
                shutil.rmtree(full)
            elif f.endswith((".txt", ".mscx")) and f != "CMakeLists.txt":
                os.remove(full)
    for sec in SECTIONS:
        os.makedirs(os.path.join(OUT, sec), exist_ok=True)

    slugs = [NAME.match(n).group(1) for n in names]
    order = sorted(set(slugs), key=lambda sl: (MAP_RANK.get(sl, 999), sl))
    pairs = sorted(zip(names, slugs), key=lambda p: (order.index(p[1]), int(p[0].rsplit("-", 1)[1])))
    seen = {}
    for pos, (name, slug) in enumerate(pairs, 1):
        t = tags_of(os.path.join(SRC, name + ".txt"))
        makam = t.get("makam") or slug
        seen[slug] = seen.get(slug, 0) + 1
        title = makam + (" %d" % seen[slug] if slugs.count(slug) > 1 else "")
        sub = " · ".join(x for x in ("Seyir", t.get("usul", "")) if x)
        sec = SECTIONS[0] if MAP_RANK.get(slug, 999) <= TOP else SECTIONS[1]
        out = os.path.join(OUT, sec, "%02d-%s" % (pos, name))
        with io.open(out + ".txt", "w", encoding="utf-8", newline="\n") as f:
            f.write("# title: %s\n" % title)
            f.write("# altbaslik: %s\n" % sub)
            f.write("# notlar: İsmail Hakkı Özkan'ın seyir örneği; TDV İslâm Ansiklopedisi, \"%s\" maddesinden "
                    "aktarılmıştır. Makamın anlatımı için ansiklopedi maddesini açın.\n" % makam)
            f.write("# link: https://islamansiklopedisi.org.tr/%s\n" % slug)
            f.write("# renk: %s\n" % pastel(order.index(slug)))
        shutil.copyfile(os.path.join(SRC, name + ".mscx"), out + ".mscx")
    print("%d seyir -> %s" % (len(names), OUT))


if __name__ == "__main__":
    main()

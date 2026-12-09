# SPDX-License-Identifier: GPL-3.0-only
"""TurkScore: copies the İsmail Hakkı Özkan seyir transcriptions into share/ozkan-seyirleri
for the "Özkan Seyirleri" tab of the Learn page (LearnPageModel::ozkanLessons).

Source: the beste2mscx texts and scores in <besteler>/ozkan-seyirleri (default:
%USERPROFILE%/Desktop/MakamNota/besteler/ozkan-seyirleri). Each NN-<slug>-<k>.txt/.mscx pair
is copied; the card text file gets title (makam name), altbaslik (form · usul), notlar
(source credit) and link (the TDV İslâm Ansiklopedisi article, islamansiklopedisi.org.tr/<slug>).

    python makam/egitim/ozkan_uret.py [besteler/ozkan-seyirleri]
"""
import io
import os
import re
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.normpath(os.path.join(HERE, "..", "..", "share", "ozkan-seyirleri"))
SRC = sys.argv[1] if len(sys.argv) > 1 else os.path.join(
    os.environ.get("USERPROFILE", ""), "Desktop", "MakamNota", "besteler", "ozkan-seyirleri")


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
            if f.endswith((".txt", ".mscx")):
                os.remove(os.path.join(OUT, f))
    else:
        os.makedirs(OUT)

    slugs = [re.match(r"\d+-(.+)-\d+$", n).group(1) for n in names]
    seen = {}
    for name, slug in zip(names, slugs):
        t = tags_of(os.path.join(SRC, name + ".txt"))
        makam = t.get("makam") or slug
        seen[slug] = seen.get(slug, 0) + 1
        title = makam + (" %d" % seen[slug] if slugs.count(slug) > 1 else "")
        sub = " · ".join(x for x in ("Seyir", t.get("usul", "")) if x)
        with io.open(os.path.join(OUT, name + ".txt"), "w", encoding="utf-8", newline="\n") as f:
            f.write("# title: %s\n" % title)
            f.write("# altbaslik: %s\n" % sub)
            f.write("# notlar: İsmail Hakkı Özkan'ın seyir örneği; TDV İslâm Ansiklopedisi, \"%s\" maddesinden "
                    "aktarılmıştır. Makamın anlatımı için ansiklopedi maddesini açın.\n" % makam)
            f.write("# link: https://islamansiklopedisi.org.tr/%s\n" % slug)
        shutil.copyfile(os.path.join(SRC, name + ".mscx"), os.path.join(OUT, name + ".mscx"))
    print("%d seyir -> %s" % (len(names), OUT))


if __name__ == "__main__":
    main()

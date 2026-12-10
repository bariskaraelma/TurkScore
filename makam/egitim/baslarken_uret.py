"""Başlarken kartlarını üretir (Başlangıç > Öğrenin > Başlarken sekmesi).

Kullanım: python -I -X utf8 makam/egitim/baslarken_uret.py

Her kart share/baslarken/<bölüm>/<kart>.txt + .mscx olur: .txt kartın yazılarını (# title,
# altbaslik, # notlar) ve kısa bir alıştırmanın notalarını taşır, .mscx ondan beste2mscx.py ile
yapılır ve başlığın altına adımların yazılı olduğu bir metin çerçevesi eklenir. Notada adımlar
okunur, alttaki ölçülerde denenir; Kaydet yer sorar, kart dosyası değişmez.

Akort motoru makamı ilk çerçeve metninden (başlık) bulur: her kartın başlığında makam adı olsun
ya da adımlarda hiçbir makam adı geçmesin. Kartı değiştirmek için aşağıdaki KARTLAR'ı düzenleyin,
betiği çalıştırın, programı yeniden derleyin (kurulum klasörünü günceller).
"""
import io
import os
import re
import sys
import textwrap
from xml.sax.saxutils import escape

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", "..", "share", "baslarken"))
sys.path.insert(0, HERE)
import beste2mscx  # noqa: E402

EMPTY_44 = "Es:96"
EMPTY_88 = "Es:96"

# bölüm, dosya, başlık, makam, donanım, altyazı, notlar, ölçüler, adımlar
KARTLAR = [
    ("1-İlk adımlar", "01-yeni-eser", "Rast: Yeni eser açmak", "Rast", "B-1 F4",
     "Başlarken · Yeni eser, makam, usul, ahenk",
     "Boş sayfa açmak, başlığa makamı yazmak, donanımı, usulü ve ahengi seçmek.",
     ["[usul=Sofyan, tempo=160] : " + EMPTY_44] + [": " + EMPTY_44] * 3,
     ["Başlangıç > Notalar'daki düğmeler: Yeni (tek dizek), Çalgı + usul (altında usul dizeği), "
      "Yalnız usul.",
      "Başlığa makamın adını yazın (ör. \"Rast Peşrev\"). TurkScore perdelerin akordunu "
      "başlıktaki makamdan alır.",
      "İlk ölçüyü seçin, soldaki Makam aracından donanımı tıklayın. Usul aracından usulü tıklayın: "
      "usul dizeği düm ve tek ile kendiliğinden dolar.",
      "Ahengi alttaki durum çubuğundan seçin (varsayılan Kız, 4 ses).",
      "Bu sayfa da öyle hazırlandı: Rast donanımı ve Sofyan usulü. Aşağıdaki ölçülerde deneyin; "
      "Kaydet yer sorar, kart değişmez."]),
    ("1-İlk adımlar", "02-nota-girisi", "Uşşak: Nota girişi ve arızalar", "Uşşak", "B-1",
     "Başlarken · Fareyle ve harflerle nota yazmak",
     "Nota girişi aracı, nota değerleri, harflerle nota, makam arızaları ve ↑/↓ ile arıza basamakları.",
     ["[usul=Düyek, tempo=180] : " + EMPTY_88] + [": " + EMPTY_88] * 3,
     ["Birinci ölçünün boş yerine tıklayın, soldan Nota girişi'ne basın (ya da N).",
      "Rakam nota değerini seçer: 5 dörtlük, 4 sekizlik, 3 on altılık, 6 yarımlık; 0 es yazar.",
      "C D E F G A B harfleri Do Re Mi Fa Sol La Si yazar. Donanımdaki arızalar (burada Segâh, "
      "Si koma bemol) kendiliğinden gelir.",
      "Başka bir arıza için Nota girişi'nin yanında açılan sütundan seçin: üstte natürel, solda "
      "diyezler, sağda bemoller.",
      "↑ ve ↓ son notayı Türk arıza basamaklarıyla yükseltir, alçaltır; Ctrl ile oktav.",
      "Boşluk tuşu çalar ve durdurur. Esc nota girişini kapatır."]),
    ("1-İlk adımlar", "03-hizli-giris", "Hicaz: Hızlı giriş", "Hicaz", "B-4 C4",
     "Başlarken · Klavyeyle hızlı nota yazmak (S)",
     "Hızlı girişte imleç gölge notadır: ↑/↓ ile gezer, Enter ile yazarsınız.",
     ["[usul=Sofyan, tempo=160] : " + EMPTY_44] + [": " + EMPTY_44] * 3,
     ["Birinci ölçüye tıklayın, S'ye basın (ya da soldaki Hızlı giriş düğmesine).",
      "İmleç gölge notadır: ↑/↓ çizgi ve aralıklarda bir basamak gezer, Ctrl+↑/↓ bir oktav.",
      "Rakam nota değerini seçer (5 dörtlük, 4 sekizlik), 0 es yazar.",
      "Enter gölge notayı yazar; donanımdaki arızalar ve akort kendiliğinden gelir.",
      "* ya da + son notayı yükseltir, - alçaltır (Türk arıza basamakları).",
      "Esc ya da yeniden S hızlı girişi kapatır. Usul dizeğinde çalışmaz."]),
    ("1-İlk adımlar", "04-thm", "Halk müziği: THM donanımları", "", "",
     "Başlarken · TRT halk müziği donanımları ve arızaları",
     "THM aracı TRT halk müziği donanımlarını açar; rakam koma sayısıdır.",
     ["[usul=Sofyan, tempo=160] : " + EMPTY_44] + [": " + EMPTY_44] * 3,
     ["İlk ölçüyü seçin, soldaki THM aracından bir donanım tıklayın. Arızadaki rakam koma "
      "sayısıdır: ♭2 = 2 koma bemol, ♯3 = 3 koma diyez.",
      "Nota girişini açın: THM donanımında yandaki sütun THM arızalarını gösterir "
      "(♯1 ♯2 ♯3 ♯ ♯5 ve ♭1 ♭2 ♭3 ♭4 ♭).",
      "THM perdeleri koma × 22,64 sent çalar; makam akordu bu notalara uygulanmaz.",
      "↑ ve ↓ eşit aralıklı yarım seslerle gider, yolda donanımın THM perdesine uğrar."]),
    ("2-Dinleme ve akort", "05-dinleme", "Hüseynî: Dinlemek, tempo ve akort", "Hüseynî", "B-1 F4",
     "Başlarken · Çalmak, tempo, usullü metronom, makam akordu",
     "Çalma, tempo, usullü metronom, ahenk ve Makam akordu penceresi.",
     ["[section=Çıkış, usul=Sofyan, tempo=160] : La4:24 Si4b1:24 Do5:24 Re5:24",
      ": Mi5:24 Fa5#4:24 Sol5:24 La5:24",
      "[section=İniş] : La5:24 Sol5:24 Fa5#4:24 Mi5:24",
      "[final] : Re5:12 Do5:12 Si4b1:24 La4:48"],
     ["Boşluk tuşu baştan ya da seçili notadan çalar.",
      "Tempo üstteki çalma çubuğunda sayıdır (♩ = 80); sayıyı yazıp Enter'a basın.",
      "Metronom düğmesi açıkken usul ölçülerinde metronom düm ve tek çalar.",
      "Ahenk alttaki durum çubuğundan değişir; notalar yazıldığı gibi kalır, ses değişir.",
      "Makam akordu düğmesi (araç çubuğu ya da Araçlar menüsü) perdelerin çıkış, iniş ve durak "
      "değerlerini gösterir. Diziyi dinle orada makamın dizisini çalar."]),
    ("2-Dinleme ve akort", "06-duyum", "Hicaz: Duyum işaretleri", "Hicaz", "B-4 C4",
     "Başlarken · Bir notanın sesini elle ayarlamak",
     "Duyum işareti bir notanın sesini natürele göre mandalla verir; baskıda çıkmaz.",
     ["[usul=Sofyan, tempo=160] : La4:24 Si4b4:24 Do5#4:24 Re5:24",
      ": Mi5:24 Re5:24 Do5#4:24 Si4b4:24",
      "[final] : La4:96"],
     ["Soldan Duyum aracını açın. Bir ya da birkaç nota seçip işarete tıklayın ya da işareti "
      "notaya sürükleyin.",
      "−2 notayı natürelden 2 mandal pest, +5 natürelden 5 mandal tiz çaldırır, ±0 natürel. "
      "İşaret o notada makam akordunun yerine geçer.",
      "0~−4 kayıştır: nota natürelden başlar, üçte birinden sonra 4 mandal peste kayar.",
      "Mandal | Sent anahtarı paleti sente çevirir (+50¢).",
      "Makam akordunu göster her notanın şu an çaldığı değeri üstüne yazar.",
      "İşaretler soluk görünür; baskıda ve PDF'te çıkmaz."]),
    ("2-Dinleme ve akort", "07-solfej", "Uşşak: Solfej ile sesle nota girişi", "Uşşak", "B-1",
     "Başlarken · Do re mi okuyarak nota yazmak",
     "Solfej penceresi söylediğiniz nota adlarını ritmiyle ve perdesiyle yazar.",
     ["[usul=Sofyan, tempo=160] : " + EMPTY_44] + [": " + EMPTY_44] * 3,
     ["Önce usulü ve donanımı seçin (bu sayfada Sofyan ve Uşşak hazır).",
      "Yazmanın başlayacağı ölçüyü seçin, araç çubuğundaki Solfej düğmesine basın "
      "(Araçlar menüsünde de var).",
      "Kaydet'e basın: metronom sayar, çalma seçili ölçüden başlar. Nota adlarını ritmiyle "
      "söyleyin; uzayan notada \"ki, üç\" diye sayabilir, sus için \"es\" diyebilirsiniz.",
      "Dur'a basın: notalar yazılır. Geri al son yazılanı geri alır.",
      "Konuşma tanıma paketi kurulu değilse pencerede İndir çıkar; paket adları çok daha iyi "
      "tanır. Ses dosyası yükleyerek de yazdırabilirsiniz."]),
    ("2-Dinleme ve akort", "08-kaydet-paylas", "Rast: Kaydetmek ve paylaşmak", "Rast", "B-1 F4",
     "Başlarken · Kaydet, PDF, MusicXML, görüntü",
     "Kaydetmek, PDF ve MusicXML olarak dışa aktarmak, görüntüyü panoya kopyalamak.",
     ["[usul=Sofyan, tempo=160] : Sol4:24 La4:24 Si4b1:24 Do5:24",
      ": Re5:48 Do5:24 Si4b1:24",
      "[final] : La4:24 Si4b1:24 Sol4:48"],
     ["Dosya > Kaydet eseri .mscz olarak kaydeder.",
      "Dosya > Dışa aktar: PDF (baskı), MusicXML (başka nota programları), MIDI ve ses dosyası.",
      "Kamera düğmesi notanın bir bölümünü görüntü olarak alır. Ctrl+Alt+C seçili bölümü "
      "doğrudan panoya kopyalar.",
      "Duyum işaretleri ve öteki görünmez öğeler baskıya ve PDF'e girmez."]),
]

WRAP = 100  # characters per line of the steps text (10 pt frame text on an A4 page)


def steps_text(steps):
    lines = []
    for i, step in enumerate(steps, 1):
        lead = "%d. " % i
        lines += textwrap.wrap(step, WRAP, initial_indent=lead, subsequent_indent="    ")
    return lines


def write_card(section, name, title, makam, key, subtitle, notes, measures, steps):
    folder = os.path.join(ROOT, section)
    os.makedirs(folder, exist_ok=True)
    txt = os.path.join(folder, name + ".txt")
    mscx = os.path.join(folder, name + ".mscx")

    head = ["# title: " + title]
    if makam:
        head.append("# makam: " + makam)
    head.append("# altbaslik: " + subtitle)
    if key:
        head.append("# key: " + key)
    head += ["# source: TurkScore Başlarken", "# notlar: " + notes, ""]
    body = []
    for i, m in enumerate(measures, 1):
        marks = ""
        if m.startswith("["):
            marks, m = m.split("]", 1)
            marks = marks + "]"
        if i == len(measures) and "final" not in marks:
            marks = marks[:-1] + ", final]" if marks else "[final]"
        body.append(("m%d %s %s" % (i, marks, m.strip())).replace("  ", " "))
    with io.open(txt, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(head + body) + "\n")

    sys.argv = ["beste2mscx.py", txt, mscx] + ([] if makam else ["yok"])
    beste2mscx.main()

    # the steps in a text frame under the title frame
    lines = steps_text(steps)
    frame = ("      <VBox>\n"
             "        <height>%d</height>\n"
             "        <Text>\n"
             "          <style>frame</style>\n"
             "          <text>%s</text>\n"
             "          </Text>\n"
             "        </VBox>\n") % (int(len(lines) * 2.6 + 3), escape("\n".join(lines)))
    with io.open(mscx, encoding="utf-8") as f:
        x = f.read()
    end = x.index("        </VBox>\n") + len("        </VBox>\n")
    x = x[:end] + frame + x[end:]
    with io.open(mscx, "w", encoding="utf-8", newline="\n") as f:
        f.write(x)
    print(os.path.relpath(mscx, ROOT))


def main():
    for card in KARTLAR:
        write_card(*card)


if __name__ == "__main__":
    main()

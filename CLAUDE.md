# Makam Nota: Türk müziği nota yazım programı (MuseScore 4.7.6 çatalı)

Bu depo, MuseScore Studio 4.7.6'dan çatallanmış bir Türk makam müziği nota programıdır (GPL-3.0).
Çalışma adı "Makam Nota"; asıl ad sonra konacak. "MuseScore" adı ve logosu marka olduğu için kullanılamaz.

- Çatal: github.com/bariskaraelma/TurkScore
- Dal: `makam-4.7.6`
- Eski `makam` dalı (4.7.5 tabanlı) kullanılmıyor.

Önceki eklenti çalışması "Makam" eklentisiydi (MuseScore 4 eklentisi, `Makam.qml` v0.23.2; ayrıca TurkAriza ↑/↓ eklentileri).
Bu program o eklentilerin yaptığını yerleşik yapar.

## Kullanıcı tercihleri

- Kullanıcıyla Türkçe konuşulur.
- **"anlat" / "kod yazma anlat sadece"** denince yalnız açıklama yapılır, kod yazılmaz. Kodlamaya "başla", "ekle", "Evet, başla" gibi açık onayla geçilir.
- **Kurulu orijinal MuseScore'a ve onun AppData ayarlarına dokunulmaz.** Okumak serbesttir. Değişiklikler yalnız bu programda yapılır.
- Kullanıcının başka bir uygulamaya yapıştıracağı metin:
  - düz kod bloğunda verilir;
  - alıntı bloğu (`>`) kullanılmaz;
  - metnin içinde tablo ve satır başı `>` olmaz.
- Commit ve push, bu dalda iş akışının parçası olarak yapılır. Commit mesajları İngilizce, `Makam: ...` önekiyle yazılır.

## Derleme

- **Yerel:** `makam\derle.bat`, ardından `makam\calistir.bat`. Ayrıntı `makam/KURULUM.md`'de.
  - Taşınabilir yapılandırma (`app-portable`); ayarlar `build.install\Data\settings` içinde durur.
  - Kullanılan sürümler: Qt 6.10.2 msvc2022_64 (`C:\Qt`), Visual Studio 2022 Build Tools.
- **GitHub Actions** (yaklaşık 40 dk):
  ```
  gh workflow run build_windows.yml -R bariskaraelma/TurkScore --ref makam-4.7.6 -f platforms=windows_portable -f build_mode=devel
  ```
  - Paket şöyle indirilir: `gh run download <id> -n <artifact> -D <klasör>`.
  - MSI paketi gizli GUID istediği için yalnız taşınabilir paket üretilir.
  - GitHub 2026-11-12'de bu çatalda Actions'ı "kullanım çok büyük" diye durdurdu; kullanıcı yeniden açtı. `build_macos.yml` iş akışı ayrıca açıldı (`gh api -X PUT .../actions/workflows/<id>/enable`). Mac derlemesi (evrensel, imzasız .dmg) yaklaşık 55 dk; başlatma: `gh workflow run build_macos.yml -R bariskaraelma/TurkScore --ref makam-4.7.6 -f build_mode=devel`.
- **Yayın (GitHub Releases, hesapsız indirilir):** `turkscore-0.1` (yalnız Windows) `turkscore-0.2` (Windows + Mac, 81f08aae) ve `turkscore-0.3` (Windows + Mac, 01e98155, 2026-11-13; Hızlı giriş, usul kirişleri, düm üst çizgide; Mac paketi Actions 43379782802'den). Windows paketi yerel derlemeden: `build.install` içinden `App`, `Other`, `help.html`, boş `Data` ve `OKUBENI.txt` bir `TurkScore` klasörüne konur, `tar -a -cf` ile zip'lenir. Kişisel ayarlar (`Data\settings`) pakete girmez. OKUBENI.txt depoda yok; 0.3 için yeniden yazıldı (Hızlı giriş tuşları içinde). Mac paketi Actions'tan (`gh run download`), Mac'te henüz denenmedi. 0.2 etiketi 22a503ad'de kaldı (zorla taşımaya izin yoktu).
- 2026-11-12: kullanıcı adı `bariskaraelma-gif` → `bariskaraelma`, depo adı `MuseScore` → `TurkScore` oldu (remote, notlar ve belgeler güncellendi; GitHub eski adresleri yönlendirir). Depo hâlâ musescore/MuseScore çatalı olarak görünür.
- **Unity build açık** (`MUSE_COMPILE_USE_UNITY=ON`). Yeni bir `.cpp` dosyası unity gruplarını kaydırır, upstream dosyalarında "ambiguous symbol" hataları çıkar. Bu yüzden her yeni `.cpp` dosyası unity'den çıkarılır:
  - `src/engraving/CMakeLists.txt`: `set_source_files_properties(... SKIP_UNITY_BUILD_INCLUSION ON)` listesine eklenir (`editahenk.cpp`, `makamtuner.cpp`, `editstaffspacing.cpp` gibi).
  - Çok yerde kullanılan başlıklara (`actionicon.h`, `system.h` gibi) dokunmak derlemeyi çok uzatır; mümkünse kaçınılır.
  - QML modellerinde de aynısı yapılır (`src/notationscene/qml/MuseScore/NotationScene/CMakeLists.txt`, `makamtuningmodel.cpp`).
  - Yeni `.cpp` içinde `using namespace mu::engraving` kullanılmaz.
- Çalışma kopyası CRLF (`core.autocrlf=true`).

## Yapılanlar ve kodun yeri

Bizim eklediğimiz her şey `Makam:` yorumuyla işaretlidir. Aramak için: `git grep -n "Makam:"`.

- **Yeni eser** (sihirbaz yok, doğrudan boş sayfa): `src/project/internal/projectactionscontroller.{h,cpp}`.
  - Komutlar: `file-new`, `file-new-with-usul`, `file-new-usul`.
  - `BlankScoreKind`: tek çalgı / çalgı + usul / yalnız usul.
  - Başlık çerçevesi var, ilk sistemde girinti yok, varsayılan ahenk "4 ses".
  - Başlangıç sayfası düğmeleri: `src/project/qml/MuseScore/Project/ScoresPage.qml` ve `scorespagemodel`.
  - Başlangıç: `src/appshell/internal/startupscenario.cpp`.
- **Çalgılar** (`share/instruments/instruments.xml`, "turkish-music" grubu):
  - `turk-muzigi`: sol anahtarı.
  - `usul`: 2 çizgili vurmalı dizek. Düm = 36 (güçlü vuruş, üst çizgi, sap yukarı), tek = 43 (zayıf, alt çizgi, sap aşağı). Kullanıcı istedi (2026-11-13); önceden tersiydi. Eski eserde usul bırakılınca `makamFillUsulStaves` partinin drumset'ini çevirir (`ChangeDrumset`, geri alınabilir).
- **Donanım paleti** (17 AEU donanımı) ve **usul paleti** (17 usul):
  - Veri: `src/engraving/dom/makamdata.h`.
  - Palet: `src/palette/internal/palettecreator.cpp`.
  - Usul kimliği: TimeSig kiriş gruplarının son düğümü `pos = 10000 + usul kodu` (`USUL_MARKER_BASE`).
  - Usul bırakılınca usul dizeği düm/tek ile dolar: `makamFillUsulStaves`, `src/engraving/editing/edit.cpp`.
  - Kiriş (sap bağlantısı) grupları kullanıcının tanımıyla (2026-11-13), `Usul::beams` (1/d) ve `Usul::breaks16` (yalnız 16'lık/32'lik kesilen yerler, düğüm 0x110): Sofyan 2+2+2+2 (sekizlik), Türk Aksağı 2+2+1, Devr-i Hindi 3+2+2, Devr-i Turan 2+2+3, Düyek 4+2+2 (1+2+1 tek kiriş; 16'lıklar 2 sekizlikte bir), Müsemmen 3+2+3, Aksak 2+2+2+3 (16'lıklar 2+2+2+2+1: son vuruştaki iki 16'lık ayrı), Evfer 2+2+2+1+2 (7. sekizlik tek başına), Raks Aksağı 2+3+2+2, Oynak 3+2+2+2, Cengi Harbi 2+2+3+3. Sofyan, Aksak, Evfer'de "te" düm'dür (düm sesiyle çalınır, düm çizgisinde): bir ara heceye bakıp tek yapılmıştı, kullanıcı Aksak'ı dinleyip düzeltti (2026-11-13). Kayıtlı paletlerdeki usul hücreleri `makamRefreshUsulCells` ile yenilenir (palet sürümü 9). Eğitim dersleri aynı tabloyu kullanır (`USUL_BEAMS`, `beste2mscx.py`).
- **Ahenk** (durum çubuğunda açılır menü; Yerinden / 1 ses / 4 ses / 5 ses / Yazıldığı gibi):
  - Kod: `src/engraving/editing/editahenk.{h,cpp}`. Ahenk = partinin çalgı transpozisyonu.
  - Arayüz: `src/appshell/qml/MuseScore/AppShell/notationstatusbarmodel.*` ve `NotationStatusBar.qml`.
  - Palet donanımları yazılı ton olarak yorumlanır: `writtenKeySigEvent`.
- **Akort motoru:** `src/engraving/editing/makamtuner.{h,cpp}`.
  - `tuneScore()` her komutun sonunda `Score::endCmd` içinde çalışır (`src/engraving/editing/cmd.cpp`). Böylece ilk ses de akortlu çıkar, Ctrl+Z tek adımda geri alır.
  - `Note::tuning` = kalibre sent − arıza işaretinin yerleşik sent değeri.
  - Makam tablosu `makam/araclar/makams.json`'dan üretildi (`gen_makam_table.py`). Bundan sonra doğrudan `.cpp` düzenlenir.
- **Makam akordu penceresi** (perdelerin çıkış/iniş/durak değerleri, mandal ya da sent):
  - `src/notationscene/qml/MuseScore/NotationScene/makamtuningmodel.*` ve `MakamTuningDialog.qml`.
  - Komut `makam-tuning`; araç çubuğunda düğme ve Araçlar menüsünde öğe var.
  - Ayarlar: `makam/calibration`, `makam/yedenSegah`, `makam/unit`.
- **Diziyi dinle** (Makam akordu penceresinde düğme, "örnek seyirle" kutusu; eklentideki "Diziyi dinle"):
  - Partisyon: `src/engraving/editing/makamdizi.{h,cpp}`. Dizi tabloları ve 27 SymbTr örnek seyiri eklentiden aktarıldı. Karar ve donanım `makamBasics()` ile `makamtuner.cpp`'den gelir.
  - `.mscx` metni Bolahenk'te ve akortsuz yazılır. Başlık "<Makam> dizisi" olduğu için akort motoru makamı başlıktan bulur.
  - Komut `makam-dizi` (argümanlar: makam kimliği, seyirli mi): `ProjectActionsController::listenMakamDizi`.
    - Dosyayı arka planda yükler, açık eserin ahengini (`setAhenk`) ve akordu (boş komut) uygular.
    - `%TEMP%\MakamNota\<id>[-seyir]-dizi.mscz` olarak kaydeder ve açar (eser açıksa yeni pencerede).
  - Açık eser o dizi ise (meta etiket `makamDizi`) yalnız baştan çalar. Yeni pencerede kendiliğinden çalmaz.
- **Türk arıza ↑/↓ merdiveni:** `makam::turkishStep()` (`makamtuner.cpp`), çağrıldığı yer `NotationInteraction::movePitch`. THM donanımında ya da THM arızalı notada ↑/↓ 12 eşit aralıklı yarım ses gider, yolda donanımın THM perdesine uğrar (kullanıcı istedi; Si♭2 donanımında: La♯ ↑ Si♭2 ↑ Si ↑ Do, Si ↓ Si♭2 ↓ Si♭ ↓ La; `thmTemperedStep`, `temperedNeighbour`). THM perdeleri merdivende `THM_STEP_BASE + koma` basamağıdır, böylece yanına gereken naturel/♯/♭ yazılır.
- **Usullü metronom:** usul ölçülerinde metronom düm/tek çalar, sayım bir usul ölçüsüdür. Kod: `src/engraving/playback/playbackeventsrenderer.cpp`.
- **Yükleniyor ekranı** "TurkScore" (kullanıcı seçti; programın öteki yerlerinde ad henüz değişmedi): arka plan `src/appshell/resources/LoadingScreen.svg` (lacivert, altın geometrik süsleme, soluk dizek çizgileri), yazılar `src/appshell/widgets/splashscreen/loadingscreenview.cpp` içinde UI yazı tipiyle çizilir (başlık, alt yazı, "MuseScore Studio 4.7.6 tabanlı · GPL-3.0", "Sürüm …": TurkScore sürümü, `TURKSCORE_VERSION`). Soluk dizeğin üstünde (çizgiler SVG'de kalır) `drawStaffSigns`: sol anahtarı, Hüzzam donanımı (Si ters bemol, Mi bakiye bemol, Fa diyez; Leland), ince ölçü çizgisi, THM düğmesinin arızaları (Si ♭2, Fa ♯3; Bravura). Yazı tipleri engraving modülünün Qt kaynaklarından yüklenir. MuseScore logosu ve web adresi kaldırıldı.
- **Sürüm ve güncelleme denetimi** (kullanıcı istedi, 2026-12-05): program sürümü `src/appshell/internal/turkscoreversion.h` içinde `TURKSCORE_VERSION` ("0.4"). **Her yayından önce bu sayı yayının etiketiyle (`turkscore-<sürüm>`) aynı yapılır**, yoksa yeni sürüm kendini eski sanıp kullanıcıya kendi yayınını önerir. Açılışta (`StartupScenario::onStartupPageOpened`, 3 sn sonra, bir kez) `makamupdatecheck.h` GitHub API'sinden `releases/latest` ister; etiket bu sürümden yeniyse ve kullanıcı o sürümü atlamadıysa (`appshell/makam/skippedUpdateVersion`) pencere açılır: sürümler, yayın notunun başlığında "Yenilikler" ya da "Bu sürümde" geçen bölümünün maddeleri (her madde ilk cümlesine, en çok 150 harfe kısalır, en çok 8 madde), düğmeler İndir (yayın sayfası tarayıcıda) / Sonra / Bu sürümü atla. Bağlantı yoksa sessiz kalır. Yayın notlarında yenilikler bu yüzden kısa maddelerle, ilk cümlesi özet olacak biçimde yazılır. Denemek için: `TURKSCORE_TEST_VERSION=0.2` ortam değişkeniyle açmak programı eski sürüm sayar. Güncelleme denetimi 0.4 ve sonrasında vardır; 0.3 kullanıcıları elle güncellemeli. MuseScore'un kendi güncelleme modülü kapalı kalır (`isAppUpdatable` false).
- **Logo / program simgesi** (kullanıcı B taslağını seçti): lacivert zeminde altın ay yıldız, bayrak oranlarında, ağzı 45° sağ yukarı. Kaynak `share/icons/AppIcon/turkscore_logo.svg` (ince altın çemberli, 48 px ve üstü) ve `turkscore_logo_small.svg` (çembersiz, daha büyük ay yıldız; 16–32 px). `MS4_AppIcon_*.png` ve `MS4_AppIcon.ico` bunlardan üretildi (dosya adları CMake değişmesin diye aynı kaldı; .ico içinde PNG'ler). macOS `.icns` ve `AppIcon.icon` değişmedi. Belge simgeleri (`MsczIcon`, `MscxIcon`) ve `mu_logo.svg` henüz MuseScore'un.
- **Görüntü yakalama** (kamera düğmesi): `share/plugins/imagecapture/` içine gömülü eklenti, komut `image-capture`.
  - Quick Copy (diyalogsuz panoya kopyalama): komut `image-capture-quick`, Dosya menüsünde, varsayılan kısayol Ctrl+Alt+C (`src/app/configs/data/shortcuts*.xml`). İki komut da eklenti yöneticisinde etkin olmasa da çalışır (`ProjectActionsController::openImageCapture`). Kullanıcı denedi, çalışıyor (2026-11-10).
- Paletlerden Batı'ya özgü olanlar gizlendi: anahtar, perde, klavye paletleri ve İtalyanca tempo terimleri.
- **Palet düzeni** (`palettecreator.cpp`):
  - Donanım hücrelerinde yalnız makam adları var. Ölçü göstergeleri paletinin adı "Usûl".
  - Metin paletinde legato, arco, distort, overdrive, caz tonu ve dizek/sistem metin çizgileri yok. 1.–4. Hane, Teslim, Saz, Ara Saz sistem metni olarak eklendi.
  - Varsayılan palette yalnız p, mf, f ve kreşendo/dekreşendo var. Büyük mücennep diyez/bemol yalnız "Daha fazla" bölümünde.
  - Kayıtlı paletler çalışma alanında (`Default.mws`) durur. Palet tanımı değişince `paletteworkspacesetup.cpp` içindeki `MAKAM_PALETTE_VERSION` bir artırılır. `MAKAM_PALETTE_RESET_VERSION` da o sürüme getirilirse kayıtlı paletler bir kez varsayılana döner (kullanıcının "Oluştur" hücreleri de gider). Yalnız donanım adı değiştiyse RESET sürümüne dokunulmaz: `makamRenameDonanimCells` kayıtlı paletlerdeki yerleşik donanım hücrelerine `makamdata.h`'deki adı verir, gerisi kalır (sürüm 5: "Hicaz, Hicaz Uzzal, Sultaniyegâh").
- **Nota araç çubuğu:** çift diyez/bemol, marcato, accent, tenuto varsayılan olarak gizli (`defaultNoteInputBarConfig`).
- **Ahenk listesi:** en üstte "Yazıldığı gibi (Batı)", sonra Bolâhenk'ten Dâvut Mâbeyni'ne 12 ney ahengi, yarımşar ses aşağı. Varsayılan Kız (4 ses), `DEFAULT_AHENK`.
- **Tempo:**
  - Yeni eserin başında ♩ = 80 var. İlk ölçüye 8'lik birimli usul bırakılınca ♪ = 90 olur (`makamSetDefaultTempo`, `edit.cpp`; değerler `makamdata.h`). Elle değişmiş işarete dokunulmaz.
  - Çalma araç çubuğunda hız % değil tempo sayısıdır (`tempoBpm`, `playbacktoolbarmodel`). Gösterge, işaretin birimini kullanır (`NotationPlayback::tempoUnit`).
  - Kutuya yazılan sayı Enter'da ya da kutudan çıkınca uygulanır (`onValueEditingFinished`). Önce her tuşta uygulanıyordu: 120'nin üstüne "80" yazarken önce 8 olup alt sınıra (×0,1) çarpıyor, kutu atlıyordu.
- **Elle aralık düzenleme** (`src/engraving/editing/editstaffspacing.{h,cpp}`, etkileşim `NotationInteraction`, fare `NotationViewInputController`):
  - Dizek aralığı: dizeğin solundaki tutamak (⇕) sürüklenir. Ctrl ile yalnız o satır değişir (sabit spacer); Ctrl'siz bütün satırlar değişir (dizek `userDist` ya da `minSystemDistance`). Klavye: Alt+PgUp/PgDown, Ctrl+Alt+PgUp/PgDown. İlk kullanımda dikey yayma kapanır.
  - Satır genişliği: son ölçünün sağındaki tutamak (⇔) satırın sonuna yatay çerçeve + satır sonu koyar ve çerçevenin genişliğini değiştirir. Çift tıklama ya da Yerleşim paletindeki "Satır sonu (yaslamasız)" (`makam-line-end`) satırı doğal genişliğe getirir. Hepsi MuseScore'un kendi öğeleri, dosya uyumlu kalır.
  - Notasyon görünümü hover olaylarını her kipte alır (tutamak imleci için).
- **Bona (sesle nota girişi):** nota adları ritimle, perdesiz söylenir (bona); program heceleri bulur, adlarını tanır, perdesiyle ve ritmiyle yazar.
  - Komut `makam-bona`. Araç çubuğunda ve Araçlar menüsünde. Pencere: `BonaDialog.qml`, model `bonamodel.*` (`src/notationscene/qml/MuseScore/NotationScene/`).
  - Akış: ölçü seçilir → Kaydet. Metronom ve sayım geçici açılır, çalma seçili ölçüden **Bona temposunda** başlar (♩ = 75 varsayılan, kullanıcı seçti; ayar `makam/bonaTempo`; çalma hızı `setTempoMultiplier` ile geçici değişir, eserin tempo işareti değişmez, kayıttan sonra eski hız döner). Dur'a basınca heceler bulunur, ızgaraya (8'lik/16'lık) oturtulur ve tek geri alma adımında yazılır.
  - **Geri al** düğmesi Bona'nın son yazdığını geri alır (geri alma yığınının en üstünde hâlâ o varsa: `m_writtenUndoIndex`). Yeniden çözümle önce son yazılanı geri alıp yerine yazar.
  - Mikrofon: `bonarecorder.*`, miniaudio 0.11.22 (`thirdparty/miniaudio/`, tek başlık). 16 kHz mono. Aygıt kendi iş parçacığında açılıp kapanır, çünkü miniaudio COM'u dengesiz kapatıyor.
  - Hece bulma (`bonaanalysis.cpp`, `findSyllables`): enerji eşiği + seslilik (otokorelasyon); 50 ms'ye kadar kesinti heceyi bölmez. Bir ses akışı içinde hece başı ünsüzdeki kısılmadır: 6 dB'lik kısılma tek başına, 1,5 dB'lik kısılma ses rengi değişimiyle (MFCC, önceki/sonraki 40 ms farkı ≥ 20) birlikte; kısılma 120 ms içindeki en alçak nokta olmalı, en derinler önce seçilir, aralarında en az `minSpacing` (ızgara biriminin %60'ı, 0,10–0,25 sn). Neden: kullanıcının "do re mi fa8 mi8" kaydında d, r, m'de ses kesilmiyordu, eski 6 dB kuralı 5 heceden 2'sini buluyordu (2026-12-05).
  - **Hece tanıma:** kullanıcı bir kez "Heceleri öğret"e basıp do re mi fa sol la si'yi ayrı ayrı söyler (7 ya da katları; yakın parçalar birleştirilir). Her hecenin ünlüsü (orta yarının ortalama MFCC'si) örnek olarak `makam/bonaSyllables` ayarında saklanır (binde bir tamsayı, yerelden bağımsız). Kayıtta ünlü en yakın örnekten bulunur; do/sol, mi/si, la/fa ayrımını ünlüden önceki hışırtı (s, f: sessiz, 3 kHz üstü baskın, çok sıfır geçişi) yapar, eşik öğretmede bulunur (varsayılan 6 kare). Öğretilmemişse notalar La.
  - Perde: tanınan derece (do 0 … si 6), bir önceki notaya en yakın oktavda; ilk nota dizeğin orta çizgisine en yakın. Arıza donanımdan gelir (`noteValForPosition`, fareyle girişteki yol).
  - Zaman eşleme: mikrofon zamanı − çalma konumu farklarının ortancası, sonra `secToTick` (kayıttaki hız / şimdiki hız ölçeğiyle, yeniden çözümlede hız eski haline dönmüş olur). "Gecikme" (varsayılan 190 ms, ayar `makam/bonaLatencyMs`) ses kartı gecikmesini düşer. **Klikle örtüştürme** (`alignmentOffset`): hece başlarının ızgara birimine göre dairesel ortalaması kayıttaki sabit geç/erken kalmadır (en az 3 hece, uyum ≥ 0,5, en çok birimin %40'ı); düşülür ve pencerede ms olarak yazılır.
  - Son kayıt ve çözümlemesi: `%TEMP%\makam-bona-son.wav` / `.txt`, öğretme kaydı `makam-bona-ogret.wav` (hata ayıklama için). Analiz yalnız std kullanır; programdan ayrı denemek için küçük bir test programıyla (bonaanalysis.cpp + WAV okuyucu, `cl /std:c++17 /utf-8`) derlenebilir.
  - Denendi: kullanıcının kaydında 5 hece ve 4 4 4 8 8 çıktı. Windows'un İngilizce yapay sesiyle öğretme + tanıma: 6/6 ve 7/8 doğru. Kullanıcının kendi sesiyle öğretmeli tanıma zayıf; bu yüzden konuşma tanıma eklendi (aşağıda).
  - **Konuşma tanıma (ayrı paket "TurkScore Bona", 2026-12-05):** kullanıcı istedi: ana TurkScore şişmesin, isteyen indirsin. Paket `bin\bona\` klasörüdür: `whisper-cli.exe` + ggml/whisper DLL'leri + MSVC çalışma DLL'leri (msvcp140, vcruntime140(_1), vcomp140; alt klasörde exe ana `bin`'deki DLL'leri görmez) + `ggml-small.bin` (~465 MB) + OKUBENI/lisans. Toplam ~477 MB. Hazır klasör `C:\MakamNota\bona-paket\TurkScore\...` (zip TurkScore zip'inin çıkarıldığı yere çıkarılır, klasörler birleşir). Model yoksa ya da exe yoksa Bona eskisi gibi ses renginden tanır, pencerede "İndir" (releases sayfası) çıkar. Mac'te `../Resources/bona` aranır, Mac derlemesi henüz yok.
    - Akış: kayıt (ya da dosya) `%TEMP%\makam-bona-konusma.wav` → `QProcess` ile `whisper-cli -m <model> -l tr -f <wav> --prompt "do re mi fa sol la si" -t <≤8> -nt -np -otxt -of <temp>` (durum `transcribing`, en çok 10 dk). Metin `namesFromText` ile adlara çevrilir (to→do, todo→do do, dore→do re, Türkçe harfler; ad olmayan kelimeler atılır). Whisper'ın zaman damgaları bir hece kadar kayık, kullanılmaz: zamanlar sesten gelir.
    - Hece sayısı adlara uydurulur: `findSyllables(..., wantedCount)` eksikse zayıf kısılmaları (≥ 0,8 dB, aralık `minSpacing`ın %60'ı) en güçlüden ekler, fazlaysa en zayıf alınmış kısılmayı çıkarır; kalan fark `fitSyllables` (en yakın iki hece birleşir / en uzun hece ikiye bölünür).
    - "es" (ez, sus) sus demektir: kendi hecesi olur, yazılacak notanın uzunluğunda sus yazılır (kullanıcı istedi; eskiden atılıyordu, hecesi sonraki notaya katılıp ritmi kaydırıyordu). Notalar `rhythmic=false` yazılır: 5/8 gibi usullerde dörtlük iki bağlı 8'lik olmaz (kullanıcı istedi), ölçü çizgisinde yine bağlanır.
    - Pencerede "Duyulan heceler" kutusu düzenlenebilir; "Bu hecelerle yaz" son yazılanı geri alıp düzeltilmiş adlarla yeniden yazar.
    - Legato hece başı kısılmadan 40 ms sonraya kaydırılır (`LEGATO_ONSET_SECS`, ünlü vuruşta duyulur); sondaki çok alçak parça (en yüksekten 14 dB aşağı) önceki heceye katılır; kısılma eşiği 5 dB (l: 5,9 dB).
  - **Perdeli solfej (2026-12-05, kullanıcı istedi: "sadece bona değil gerçek solfeji de algılasın"):** her karenin perdesi otokorelasyondan (en iyinin %85'ine ulaşan ilk tepe, parabolle; oktav aşağı hatası olmasın), hecenin perdesi ünlüsünün ortancası, `pitchSpread` %20–%80 aralığı. `readSolfege`: adların perde sınıfına en uyan akort (0–12 yarım ses taranır, AEU komalarıyla: do 0 re 9 mi 18 fa 22 sol 31 la 40 si 49 + donanım), uyum ≥ 0,6 **ve** hecelerin ≥ %50'si dengeli (yayılma ≤ 0,6) ise solfej (Kayıt (3) şarkı: %93 uyum, %83 dengeli; konuşma kayıtları: uyum ≤ 0,5, dengeli ≤ %41). Akordun oktavı melodiyi dizeğin orta çizgisine yaklaştırır (erkek sesi iki oktav pes okudu). Oktav sesten; arıza: komşu notaların akorduna göre (±3 nota ortancası, şarkıcı kayar) ≥ 0,6 yarım ses sapma (0,3 sn'den kısa notada 1,0; yayılma > 0,75 ise ya da sapma > 6,5 koma ise yok), en yakın AEU arızası (natürel kolay, ±1 ve ±8 zor). Yazarken `changeAccidental` + ölçü içi taşıma; akort komut sonunda `tuneScore` ile.
    - Solfejde adlar hecelere perdeyle yeniden hizalanır (`syllablesOfNames` → `alignByPitch`): ad başına 1,3 parçalık ince bölme, her ad 1–4 ardışık parça alır (DP; parça başı 0,4, farklı perdeli parça cezası, donanım dışı perde natürel 0,5 / öteki arıza 0,8 bedelle). Kayıt (3)'te uyum %69 → %93 ve "sol ki uç fa mi"deki fa natürel bulundu (kullanıcı: Hicaz, fa natürel).
    - Perde basamağı (iki dengeli 60 ms arasında ≥ 0,8 yarım ses) yalnız zayıf aday: güçlü yapılınca konuşulan kayıtta ritim bozuldu.
    - Sayma: "ki", "iki", "üç/uç", "dört", "beş" (`HOLD_NAME`) önceki notayı uzatır (`joinHolds`); kutuda "re ki üç" diye gösterilir. Kullanıcı şarkıda zaten "re ki uç" diye sayıyor.
    - Whisper `-nt` ile çalıştırılmaz: zaman damgasız kipte 52 sn'lik kayıtta 115 adın yalnız 11'ini yazdı.
    - Not uzunlukları olağan birim sayılarına yuvarlanır (1 2 3 4 6 8 12 16). Kalan: şarkılı kayıtta tutulan notalar (nota + ki + uç) bazen 7/16 çıkıyor; ölçüye bakan ritim düzeltmesi gerekir. Ad olmadan (paket yok) perdeden okuma şarkıcının yazıldığı perdede okuduğunu varsayar (±0,5 yarım ses), ahenk aktarımını çözemez.
  - **Ses dosyası yükle:** WAV/MP3/FLAC miniaudio ile (`MA_NO_DECODING` kaldırıldı), m4a/aac/wma Windows Media Foundation ile (`decodeAudioFile`, `bonarecorder.cpp`; mfplat/mfreadwrite/mfuuid bağlanır), 16 kHz monoya. Metronom yok: birim (en kısa nota) `estimateUnitSecs` ile hece başlarından bulunur — birim şarkıcıyı izler (n = round(IOI/P), P ← 0,75P + 0,25·IOI/n), maliyet = tam birime uzaklığın rms'i + 0,08 × (aradaki fazla birim sayısı ortalaması), 0,15–1,6 sn taranır. Birimin nota değeri (2/4/8/16) dörtlüğün temposunu 80'e en yakın yapan (`unitNoteValue`). `quantizeFree`: süre bir sonraki hece başına kadar; 1,75 birimden uzun sessizlik sus olur. Seçili ölçüden yazılır.
  - Denendi (test programı): Kayıt.m4a 20/20 ad (Whisper small, 7 sn), ♩≈65 8'lik, ritim 19/19 (yalnız son notanın uzunluğu kısa çıkıyor); rec1 (do re mi fa8 mi8) 4/4.

- **Finale benzeri arayüz** (Tercihler > Görünüm > Arayüz; ayar `makam/interface` = `musescore` | `finale`, varsayılan Finale: ayar yoksa Finale, yalnız `musescore` yazılıysa MuseScore):
  - Notanın solunda iki sütunlu, gruplu araç çubuğu: `src/appshell/qml/MuseScore/AppShell/NotationPage/MakamToolStrip.qml`. `NotationPage.qml` içinde `central` bir Item oldu: araç çubuğu + NotationView.
  - Gruplar (2026-11-13'ten beri, kullanıcı boş hücre istemedi; 15 araçtan tek boş hücre en sonda): Seçim | Nota girişi, Hızlı giriş | Usul — Makam | THM, Ölçü çizgisi | Tekrar — Artikülasyon | Nüans, Metin | Söz — Yerleşim | Özellikler, Bütün paletler. Ölçü çizgisi (bitiş çizgisi, U+E032) ve Tekrar (tekrar başı, U+E040) simgeleri nota yazı tipinden, aynı boyda (`barlineGlyphSize`) ve ortalı. Anahtar, Tempo, Süsleme aracı yok (tempo üstteki çalma çubuğunda).
  - Her araç çubuğun yanında dikey bir sütun açar (açılır kutu yok): Nota girişi → AEU arızaları (üstte naturel, solda 4 diyez, sağda 4 bemol; `MakamToolsModel::applyAccidental`, nota çubuğundaki arıza düğmeleri gibi). Öteki araçlar → kendi paleti, iki hücre genişliğinde, "Daha fazla" ile tam palet (`ToolPaletteColumn.qml`, palette modülü). THM donanımında THM arızaları (aşağıya bakın).
  - **Oluştur…** (Makam ve Usul sütunlarında, `ToolPaletteColumn.qml` içinde açılır pencere): kullanıcı kendi donanımını (ad + nota/arıza satırları) ya da usulünü (ad + birim + düm/tek darbları; ölçü = darb toplamı/birim) yapar. `PaletteRootModel::makamCreateDonanim` / `makamCreateUsul` hücreyi kullanıcının paletinin sonuna, palete eleman bırakılmış gibi (`dropMimeData`, özel hücre) ekler ve ölçü seçiliyse uygular. Paletler çalışma alanıyla kaydedilir.
    - Kullanıcı usulü kendini ölçü göstergesinde taşır (`makamdata.h`): işaret kodu `USUL_CUSTOM_CODE` (1000), işaretten sonra darblar (`pos = 20000 + i`, `action = len*2 + düm`) ve UTF-8 ad (`pos = 30000 + i`). Böylece dosya başka bilgisayarda da usulü bilir (usul dizeği, metronom, ad yazısı). `usulOfGroups` artık `std::optional<Usul>` döndürür, `Usul::name` `std::string`.
    - Durum: kullanıcı yeni makam ve usul oluşturmayı denedi, çalışıyor (2026-11-08).
  - Araç → palet eşlemesi: `PaletteRootModel::makamToolPalettes()` (`src/palette/qml/MuseScore/Palette/internal/paletterootmodel.cpp`). Kullanıcının kendi (sadeleştirilmiş) paletleri gösterilir.
  - Simgeler: Makam = ters bemol (koma, U+E280) solda aşağıda + çizgili bemol (bakiye, U+E442) sağda yukarıda; Usul = 5 üstte 8 altta, çizgisiz, palettekiyle aynı rakamlar; Metin = "Metin" yazısı. Nota yazı tipiyle (`ui.theme.musicalFont`); ötekiler MuseScore simge yazı tipinden.
  - Paneller (`NotationPageModel`, `src/appshell/qml/MuseScore/AppShell/notationpagemodel.cpp`): `applyMakamInterface` Finale kipinde açılışta ve kip seçilince (Tercihler kapandıktan sonra, zamanlayıcıyla) Paletler, Yerleşim, Özellikler'i kapatır; MuseScore seçilince açar ve Özellikler'i yerine takar. `makam-properties` komutu (`onMakamProperties`) Özellikler'i yüzen küçük pencere olarak açar: yalnız Özellikler düğmesi açar/kapatır. Metin ve Söz açmaz (kullanıcı istedi).
  - Model: `makamtoolsmodel.*` (`src/notationscene/qml/MuseScore/NotationScene/`). Notadaki etkileşime (NotationInteraction) dokunulmadı.
  - Durum: derlendi ve kuruldu; kullanıcı deniyor.
- **Hızlı giriş** (Finale'deki Speedy Entry; kullanıcı istedi, 2026-11-13):
  - Durum ve işlemler tek başlıkta: `src/notationscene/internal/makamspeedy.h` (yeni .cpp yok). Komut `makam-speedy` (`NotationActionController::toggleMakamSpeedy`, `NotationUiActions`, işaretli düğme), kısayol S. Kapalıyken açınca adla nota girişini başlatır; nota girişi bitince (Esc) kendisi de kapanır.
  - İmleç gölge notadır: girişin bulunduğu yerde, imleç çizgisinde, seçili nota değerinde (`showShadowNoteForMidiPitch`; çizgiden beyaz tuş perdesi çıkarılır). Fare gölge notayı taşımaz.
  - Tuşlar `NotationViewInputController::isMakamSpeedyKey/handleMakamSpeedyKey` (kısayollardan önce, `shortcutOverrideEvent`): ↑/↓ bir basamak, Ctrl+↑/↓ oktav; Enter notayı `addNote(step)` ile yazar (donanım arızaları ve akort kendiliğinden); * ya da + `pitch-up`, - `pitch-down` (son nota, Türk arıza merdiveni). Rakamlar MuseScore'un kendi nota değeri kısayolları; 0 es. Usul (vurmalı) ve tab dizeğinde çalışmaz.
  - Finale araç çubuğunda "Hızlı giriş (S)" düğmesi (sekizlik + hız çizgileri; `MakamToolsModel::speedy`). Açılınca nota görünümü odağı alır (`AbstractNotationPaintView`).
  - S önceden bağdı (slur). Varsayılan kısayollarda bağ kısayolsuz; kullanıcının eski `shortcuts.xml` dosyasında bağdaki S, dosyada `makam-speedy` yoksa yüklenirken düşürülür (`ShortcutsRegister::reload`).
  - Durum: derlendi, kuruldu; kullanıcı henüz denemedi.
- **THM donanımları** (TRT halk müziği; kullanıcının "trt thm donanimlari.docx" listesinden, 2026-11-11):
  - Finale araç çubuğunda Makam'ın yanında THM düğmesi (simge: sol altta Si ♭2, sağ üstte Fa ♯3; Bravura, `MakamToolsModel::thmFontFamily` yazı tipini yükler); yan sütunda "THM donanımları" paleti (Daha fazla / Oluştur yok). Sıra kullanıcının isteğiyle: 6. hücre "Si ♭, Do ♯".
  - Glifler SMuFL "Turkish folk music accidentals" (Bravura E450–E457: ♯1 ♯2 ♯3 ♯5, ♭1 ♭2 ♭3 ♭4). ♭ yalnız = 5 koma, ♯ yalnız = 4 koma (♯4 ayrı glif değil). Leland'da yoklar; MuseScore Bravura'dan çizer.
  - Veri `thmDonanimlar()` / `thmKomaSym()` (`makamdata.h`), 29 farklı donanım (belgedeki 36 görselden, aynı arızalılar birleşti; 2569 "hatalı" atlandı). Hücre adı arızalar + belgedeki örnek numaraları.
  - Palet `newThmKeySigPalette()` (`palettecreator.cpp`), türü KeySig; AEU donanım paletinden adıyla ayrılır (`THM_PALETTE_NAME`, `makamToolPalettes("thm")`). Kayıtlı paletlere `makamAddThmPalette` ekler ya da THM paletini yenisiyle değiştirir (`MAKAM_THM_PALETTE_VERSION`, şimdi 8; THM sırası değişince ikisi birden artırılır; öteki paletler ve kullanıcının hücreleri kalır).
  - Akort: `symKoma` / `accidentalKoma` 1–4 koma bemol, 1/2/3/5 koma diyez okur. THM perdesi (`NoteInfo::thm`: THM arızası ya da THM donanımındaki rakamlı arıza) makam kalibrasyonu ve yedenli Segah kuralı olmadan, kullanıcının tablosundaki sabit değeri çalar: koma × 1200/53 (♭1 −22.64, ♭2 −45.28, ♭3 −67.92, ♭4 −90.57, ♯1 22.64, ♯2 45.28, ♯3 67.92, ♯5 113.2), 0,01 sente yuvarlı. Notanın `tuning` değeri, MuseScore'un arızaya verdiği sentin (22,2'nin katları) üstüne eklenen farktır.
  - Nota girişi sütunu THM donanımında THM arızalarını gösterir (naturel; ♯1 ♯2 ♯3 ♯ ♯5 | ♭1 ♭2 ♭3 ♭4 ♭): `MakamToolsModel::updateThm` nota girişi konumundaki, yoksa seçimin başındaki donanıma bakar (`makam::isThmKeySig`). THM paletinin donanımları `THM_KEY_MODE` (KeyMode::IONIAN) ile işaretli, çünkü düz "Si ♭", "Fa ♯" AEU'dakilerle aynı; THM glifli donanımlar işaretsiz de tanınır. Palet sürümü 8.
- **Duyum işaretleri** (kullanıcı istedi, 2026-12-05; yalnız ses düzenlemesi, baskıda/PDF'te görünmez):
  - Notaya bağlı parmak numarası (Fingering), metni işaretli sayı: **natürele göre** mandal (1200/72 sent), Makam akordu penceresindeki gibi. "−2" yazılı notanın natürelinden 2 mandal pest, "+5" 5 mandal tiz, "±0" natürel. Makam akordunun yerine geçer (çıkış/iniş/durak, yeden, THM o notada uygulanmaz). Aralık ±12 (`DUYUM_MAX`); düz "0"…"5" gerçek parmak numarası sayılır (işaret gerekli). İlk sürüm (d9c2906c) göreliydi, kullanıcı natürele göre istedi.
  - Kod: `makam::duyumMandal` (`std::optional<int>`), `noteDuyum`, `soundingMandal` (`makamtuner.{h,cpp}`). Akort: `tuning = n × mandal − alter × 100 − Note::centOffset`. `tuneScore` işareti her zaman görünmez yapar (ekranda gri, dışa aktarmada yok, yer kaplamaz) ve notada yalnız son konan işareti bırakır.
  - Palet "Duyum" (`newDuyumPalette`, tür Fingering, adıyla ayrılır: `DUYUM_PALETTE_NAME`, `makamToolPalettes("duyum")`): +1 | −1 … +6 | −6, en sonda ±0 (sütunlar + | − kalsın diye). Kayıtlı paletlere `makamAddDuyumPalette` ekler ya da yeniler (`MAKAM_DUYUM_PALETTE_VERSION` 12, palet sürümü 12).
  - **Kayış (glisando) işareti** "0~−4" (başlangıç~bitiş, natürele göre mandal; kullanıcı istedi: Karcığar, Hüzzam'da Mi natürelden 4 mandal peste; makam kuralı değil, tek tek notaya konur): notanın akordu başlangıç değeri; çalarken sürenin ilk 1/3'ü (`GLIDE_HOLD`) sabit, kalan 2/3'te bitiş değerine düz kayar (bağlı notalar dahil). Kod: `DuyumMark`, `duyumMark`, `noteDuyumMark`, `duyumText` (`makamtuner`), çalma `NoteRenderer::render` (Multibend eklemlemesi + PitchCurve; Fluid sesleri perde bükmeyle çalar, Muse Sounds desteklemeyebilir). Ayraç ~, ∼ ya da 〜; içte işaretsiz sayı olur ("0", "4"). Palette 0~−4 | −4~0 satırı (palet sürümü 12). WAV dışa aktarmayla ölçüldü: 0,75 sn'lik notada 0,25 sn düz, sonra −66,7 sente doğru iniyor.
  - **Makam akordunu göster** (ayar `makam/showTuning`, `makam::showTuningValues`): `AbstractNotationPaintView::paintMakamTuning` her notanın üstüne natürele göre yuvarlanmış mandalı gri yazar (0 olanlara yazmaz); duyum işaretli notalar mavi, işaretin kendisi görünürken (görünmezleri göster açık) o notaya yazmaz. Yalnız ekran (isPrinting değilken), dosyaya girmez.
  - Finale araç çubuğunda "Duyum" düğmesi (Canvas: küçük kulak kenarı + içinde dik sekizlik, kullanıcı A seçeneğini seçti; Makam, THM'nin yanında; Tekrar son gruba geçti). Yan sütunun üstünde: Makam akordunu göster (diyapazon), Görünmezleri göster (göz, `show-invisible`), Duyum işaretlerini kaldır (`MakamToolsModel::removeDuyum`).
  - Durum: derlendi; komut satırında denendi (Uşşak Segâh −50 sent, "−1" ile −16,67; görünmez işaret PNG'de çıkmıyor). Arayüzü (simge, değer yazıları, düğmeler) kullanıcı deniyor. Kullanıcı GitHub'a göndermeyi kendisi söylesin istiyor olabilir: sormadan push yapılmadı.
- **Mızrap okları** (`guitarStrumDown/Up` artikülasyonu; dosya standart MuseScore dosyası kalır, asıl MuseScore'da kısa ok görünür):
  - Artikülasyon paletinin en başında (Bağ'dan önce): "Mızrap aşağı", "Mızrap yukarı" (`palettecreator.cpp`). İkinci tık kaldırır.
  - Uzun ince sap + küçük açık uç, ~3 aralık: kodla çizilir. Ölçüler `src/engraving/rendering/score/makammizrap.h`; şekil `TLayout::fillArticulationShape`, çizim `TDraw::draw(const Articulation*)`. Boşluk boyu `mag() * style().spatium()` (magS() değil: o oran).
  - Yerleşim `ChordLayout`: ANCHOR AUTO iken hep üstte; aynı akorda iki ok yan yana, konulma sırasıyla, çift ortalanmış (`layoutArticulations2`).
  - Komut satırından deneme: `MuseScore4.exe -o out.png test.mscx` (kurulu program). Kurulumdan sonra programı açıp zorla kapatma: palet sürümü sıfırlanmış sayılır ama palet kaydedilmez (`MAKAM_PALETTE_VERSION` bu yüzden 4).
- **Makam Eğitimi** (Başlangıç > Öğrenin, ilk sekme; kullanıcının seçtiği "hazır ders notaları" yolu, ileride usuller için sayfa içi vuruş çizimi eklenebilir):
  - Dersler `share/makam-egitim/<n-Bölüm>/<ders>.mscx|.mscz`, kurulumda `<program>/makam-egitim`. Klasör = bölüm, dosya = kart; baştaki numara gösterilmez. Aynı adlı `.txt` (beste metni) kartın başlığını (`# title:`), altyazısını (`# altbaslik:`, yoksa makam · form · usul) ve notunu (`# notlar:`, ipucunda tamamı) verir.
  - Kod: `LearnPageModel::makamLessons` / `openMakamLesson` (`src/framework/learn/qml/Muse/Learn/learnpagemodel.cpp`), görünüm `internal/MakamLessonsPage.qml`, sekme `LearnPage.qml` ("makam" sayfası).
  - Ders `file-open` ile Nota sekmesinde açılır, programın çalıcısıyla dinlenir. `NotationProject::load` yolunda `/makam-egitim/` olan dosyayı yeni eser sayar: Kaydet yer sorar, ders dosyası değişmez.
  - Üretim: `python -I -X utf8 makam/egitim/dersleri_uret.py` her `.txt`'den `.mscx` yapar (`makam/egitim/beste2mscx.py`, kullanıcının dönüştürücüsünün kopyası: bütün usuller, `# altbaslik:`, x/4'te dörtlüklü tempo yazısı). `--kaynak` dizi (Rast, Uşşak, Hüseynî, Hicaz) ve 16 usul dersinin `.txt`'lerini baştan yazar.
  - İlk içerik: 4 makam dizisi, 16 usul, Örnek Eserler'de Hicaz Saz Semâîsi. Sırada: kullanıcının kendi besteleri (çoğu kendi bestesi) ve SymbTr örnekleri (lisansı CC BY-NC-SA 4.0: kaynak gösterilir, ticari olmayan kullanım).
  - Durum: derlendi; dersler kart olarak görünüyor, tıklanınca açılıp çalıyor (2026-11-08).

- **SymbTr MusicXML açma** (2026-11-12; `src/engraving/editing/makamsymbtr.{h,cpp}`, çağrı `NotationProject::doImport` içinde, içe aktarmadan hemen sonra, undo geçmişi dışında):
  - Tanıma: ilk ölçüdeki "Makam: X, Form: Y, Usul: Z" yazısı (SymbTr'nin dönüştürücüsü burakuyar/MusicXMLConverter bunu metronomla aynı metne koyar). Yazı alt başlığa "X · Y · Z" olarak taşınır (ayarlayıcı makamı oradan bulur); "?" yazılı güftekâr/besteci silinir.
  - Usul: adı ve n/d'si TurkScore usullerinden biriyle tutan ölçü göstergelerine usul işareti konur (Aksak, Aksak Semâî, Düyek…). Ağır Aksak, Fahte, Devr-i Kebîr gibi listede olmayanlar düz kalır.
  - Arızalar: SymbTr her notaya kendi perdesini verir (işaret yoksa ve `<alter>` yoksa naturel; bakiye bemol, küçük mücennep diyez gibi işaretlerde `<alter>` hiç yazılmaz, perde işaretten okunur). Süsleme notalarında dönüştürücü işareti de düşürür: orada ölçüdeki önceki aynı nota, yoksa donanım. Yazılı arızalar silinir, sonra Türk okumasına (donanım + ölçü içi taşıma, `noteInfo` ile aynı) göre gereken yere arıza/naturel konur; sonda `readKomas` ile denetlenir, `tuneScore` çalışır. Ayarlayıcıdan açılan yardımcılar: `accidentalKomaShift`, `accidentalOfKoma`, `keySigKomas`, `readKomas` (`makamtuner.h`).
  - Görünüm: SymbTr'nin kirişleri silinir (BeamMode AUTO); usulü tanınan göstergeler usul gruplamasını, x/4 göstergeleri (Ağır Aksak 9/4, Ağır Aksak Semâî 10/4, Fahte 20/4…) her çeyrekte kiriş kesen gruplamayı alır. Not: MuseScore'un `Groups::endings` işlevi tablosunda olmayan bir gösterge için boş gruplama döndürüyor (boş kopyayı listeye ekleyip düğümleri yerel kopyaya yazıyor), bu yüzden bütün ölçü tek kiriş oluyordu; ortak koda dokunulmadı. "Music" adlı bölüm `turk-muzigi` çalgısına çevrilir (ad, kısa ad T.M., gitar sesi).
  - Kullanıcı isteğiyle (2026-11-12): x/8 usullerde (kendi kiriş tanımı yoksa) sekizlikler 2'şerli, tek sayıda sonu 3 (Aksak 9/8 = 2+2+2+3), onaltılıklar 2 sekizlikte bir kesilir (9/8 = 2+2+2+2+1; düğüm 0x110); Düyek 8/8 hep 2'şerli (`aksakNodes`). 2026-11-13'ten beri bütün x/8 usullerin kendi kiriş tanımı var; `aksakNodes` yalnız usul işareti tanınmayan x/8 göstergelerde kullanılır. Güftedeki "." (saz yerleri) silinir; "ARANAĞME", "SAZ" gibi büyük harfli bölüm adları dizek metnine ("Aranağme") çevrilir. Başlıktaki izafet "-I" → "-i" ("Bîgâne-i").
  - Deneme: MTG/SymbTr'den 17 eser (13 makam), txt ile nota nota karşılaştırma: 8.831 notadan 8.823'ü doğru perdeden okunuyor. Kalan 8: dönüştürücünün düşürdüğü ama aslında naturel olan süsleme notaları.
  - Lenovo'nun makale raporu (2.200 eser): 59 makamda donanım boş, ötekilerde makama göre sabit (ör. Hicaz'da Fa diyez); tekrar/dolap işaretleri hiç yok. Bunlar veride yok; perdeler yine doğru çıkar (boş donanımda her notada arıza).

- **Açık hata: N / A-G bir süre çalışmıyor** (2026-11-13; kullanıcı çok sayıda usulü 2-3 ölçü arayla yerleştirdikten sonra). Günlükte eylem "no one can handle the action: note-input-by-note-name" diye reddediliyor; Esc + nota sayfasına tıklama düzeltiyor. `NotationActionController::startNoteInputAllowed` (düzenleme/sürükleme sürüyor, pencere etkin değil ya da odak notada değil) false dönüyor. Nedeni bulmak için reddetme nedeni değiştikçe günlüğe "Makam: note input refused: …" / "allowed again" yazılır (`build.install\Data\settings\logs`). Bir dahaki takılmada bu satıra bakılıp düzeltilecek.

## Sıradaki işler

1. **Sesle nota girişi**:
   - Bona: ritim, hece tanıma (öğretmeli), perde, Bona temposu, klikle örtüştürme, Geri al, konuşma tanıma (ayrı paket) ve ses dosyası yükleme yapıldı; yukarıya bakın. Kalan: Bona paketini GitHub'a yüklemek (kullanıcı deyince), Mac için whisper derlemesi, dosya modunda son notanın uzunluğu.
   - Sonra Ezgili solfej (perde takibi), aynı kayıt ve nicemleme altyapısıyla.
2. Makam akordu için "Bu esere kaydet". (Makam başına "Diziyi dinle" yapıldı; sırada: yeni pencerede kendiliğinden çalma.)
3. Sağ sütunda Claude paneli (sonra).
4. Daha sonrası:
   - Program adı ve simgesi
   - Kurulum paketi
   - Çeviriler
   - Upstream MuseScore güncellemelerini alma düzeni

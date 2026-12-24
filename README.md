# hga22-dcf77-bridge
HGA22 -> DCF77, pontos idő közeltéri induktív csatolású adóval

- 📖 [A projekt teljes leírása](https://electrodiy.blog.hu/2026/12/23/hga22_dcf77_bridge_rp_pico-val)
- 🎥 [A működést bemutató videó](https://youtu.be/TTpkHmpsUUw)


![A próbapanelen megépített készülék](docs/breadboard.jpg)


A program a [Nano HGA22-projekt](https://github.com/bt-soft/nano-hga22)
továbbfejlesztett változata. A vevő 3,3 V-os táplálással is működik;
a megépített példányban a Q2 source-feszültsége 1,619 V volt.

A használt RP2040 Purple panel mérete hasonló az eredeti Picoéhoz, de a
fizikai lábkiosztása eltérhet. A KiCad kapcsolási rajz eredeti
Pico-szimbólumot használ, ezért a Purple panel bekötését külön ellenőrizni kell.


![kapcsolási rajz](wiring-diagram.png)


## VSYS-mérés beállítása

A mérési mód a [defines.h](include/defines.h) fájlban választható:

- **Eredeti Pico:** a beépített 1:3 osztó a belső GPIO29 / ADC3 bemenetre
  csatlakozik. Ehhez a beállítás:

  ```cpp
  #define HGA_VSYS_SOURCE HGA_VSYS_PICO_INTERNAL
  ```

- **Purple panel:** az alapértelmezett beállítás külső osztót használ a
  GPIO28 / ADC2 bemeneten:

  ```cpp
  #define HGA_VSYS_SOURCE HGA_VSYS_EXTERNAL_ADC2
  ```

  Az osztó bekötése: `mérendő táp → 33 kΩ → GPIO28 → 15 kΩ → GND`.
  A két ellenállás közös pontja csatlakozik a GPIO28-ra. A firmware az
  osztó 48/15 arányával számol. A fenti kapcsolási rajzon az osztó felső
  pontja `+Vbus` jelölésű; így a kijelzett érték ezt a tápot méri, amely
  nem feltétlenül azonos a Pico VSYS feszültségével. Ha a VSYS-t kívánjuk
  mérni, az osztó felső pontját arra kell kötni. A mérendő tápnak és az
  osztó kimenetére jutó ADC-feszültségnek is a panel megengedett
  tartományában kell maradnia.

A választás módosítása után a firmware-t újra kell fordítani és fel kell
tölteni.


### Hangolás tárolása

Az `HGA_TUNING_EEPROM_ENABLED` alapértelmezésben `1`: az alsó
frekvenciát a program a két külön távirattal megerősített idő után, vételi
szünetben menti. Újraindításkor az ellenőrzőbájttal és tartománnyal
ellenőrzött rekordot betölti; az időt külön újra meg kell erősíteni.
Az új, CRC-8-at használó formátum a korábbi hangolási rekordot nem fogadja el:
az új hangolás mentéséig `KAL HIBA` jelenhet meg. A menübeállítások megmaradnak.
Változatlan frekvencián nem írja újra a flash-t. A Pico nem valódi EEPROM-ot,
hanem a flash egy szektorának emulációját használja. Áramkimaradás írás közben
elveszítheti a rekordot; sérült rekordot nem használ fel.
Ha a `HGA_AUTO_TUNE_ENABLED` értéke `0`, a vevő a mentett frekvenciát,
ennek hiányában az alapértéket használja keresés nélkül.

### Menübeállítások tárolása

Az AGC, a DCF engedélyezése és a DCF-időköz külön ellenőrzött rekordban,
ugyanabban a flash-alapú EEPROM-emulációban tárolódik, mint a hangolás.
Változtatás után a program legalább két másodpercig összegyűjti a további
módosításokat, majd vételi szünetben ment és visszaellenőriz. Adás vagy
ütemezett adás közben nem ír flash-t. A hangolás törlése nem törli a
menübeállításokat.

Mentés alatt vagy a biztonságos vételi szünetre várva `MENTES FUGG`, hiba
esetén `BEALL HIBA` jelenik meg; a soros naplóban a `Beall` mező jelzi a
betöltést, a függő mentést és a hibát. Sikertelen mentést legkorábban egy
perc múlva próbál újra. Ha a táp a mentés befejezése előtt megszűnik, az
utolsó módosítás elveszhet; flash-írás közbeni áramkimaradás a hangolási
rekordot is érintheti. Sérült menürekordnál a program hibát jelez, és a DCF
engedélyezése nélkül az alapértékeket használja.

A flash-írás alatt az Arduino-Pico a másik magot is szünetelteti. A firmware
előtte leállítja a mintavételezést és eldobja a részleges dekóderállapotot,
majd újraindítja a vételt; a váratlan ADC- vagy puffervesztést külön jelzi.
Az átkapcsolás hatását és az időpontosságot hardveren ellenőrizni kell.
Mentési hiba esetén a kijelző `KAL HIBA` figyelmeztetést mutat, bekapcsolt
naplózásnál pedig `Kal=MENTESI_HIBA` jelenik meg. Sérült mentett adatnál
szintén `KAL HIBA` látható. A sikertelen mentést a program legkorábban egy
perc múlva próbálja újra.

A menü `HANGOLAS TORLESE` pontja engedélyezett hangolástárolás és automatikus
hangolás esetén vételi szünetben törli és visszaellenőrzi a rekordot, feloldja
a futó hangolás zárolását, majd új keresést indít.
Az idő megerősítése is megszűnik, ezért ismét két külön távirat szükséges.
Hiba esetén `KAL HIBA` látható.

## DCF77-keretkódoló

A [Dcf77Encoder](include/Dcf77Encoder.h) a következő perc helyi idejéből
állítja össze a 0–58. másodperc adatbitjeit, a hétköznapot és a paritást is
beleértve. Az ütemező a HGA-tól kapott időt továbbfuttatja, és a jelenlegi
európai szabály szerint kezeli a téli és nyári időszámítás közötti váltást.
Az átállás előtti órában beállítja az A1 előjelző bitet.

Az A2 szökőmásodperc-előjelző bit nulla marad, és a program nem állít elő
szökőmásodperces keretet. Ehelyett minden UTC-hónapváltás előtti egy órában
és az utána következő első percben tiltja az adást, továbbá nem indít olyan
ötperces adást, amely a védett időszakot érintené. Az 1–15. bitek nullák:
a külső figyelmeztető, időjárási és adóüzemi adatok nem érhetők el.
A kódoló önmagában nem vezérel kimenetet.

A kísérleti adás öt percig tart, indításához két külön, egymással összhangban
lévő távirattal megerősített, 30 másodpercen belüli idő szükséges. A
várakozási idő 5, 10, 15, 30 vagy 60 percre állítható; alapértelmezésben
15 perc. Az első várakozás a bekapcsolástól, a továbbiak az adás végétől
számítanak. A HGA-vétel és a keverőjel az adás alatt szünetel.



### Soros diagnosztika
A soros diagnosztika bekapcsolásához a `#define __DEBUG__` sort
ki kell venni a megjegyzésből, majd újra kell fordítani és feltölteni a
firmware-t. Kikapcsoláshoz a sort ismét megjegyzésbe kell tenni;
a `#define __DEBUG__ 0` nem kapcsolja ki, mert a makró létezése számít.
Kikapcsolva a broadcast-napló és a csak a naplóhoz szükséges diagnosztikai
adatgyűjtés is leáll, a kijelzés és a mintavesztés kezelése viszont megmarad.

Bekapcsolva: 115200 baud, 8N1, UTF-8. A firmware kb. másodpercenként naplósort küld:
`AGC` = fokozat (`OFF/7`: a szabályozás kikapcsolt, a fokozat maximális),
`ADC` = 8 bites szélsőértékek,
`VSYS` = a választott ADC-bemeneten, névleges referencia és osztóarány
alapján számított tápfeszültség. A [beállításban](include/defines.h) az
eredeti Pico beépített ADC3-as osztója vagy a
[külső ADC2-es osztó](#vsys-mérés-beállítása) választható.
Bekötetlen bemenetnél a kijelzett érték érvénytelen lehet;
`--` = még nincs eredmény,
`HIBA` = hibás vagy telített ADC.
A mérés indítás után, majd percenként, vételi szünetben történik; röviden
megszakítja a HGA-mintavételezést. A további mezők:

- `SNR`: a nyugalmi hang alapján becsült jel–zaj arány; nem kalibrált RF-mérés.
- `FSK`: az alsó és felső hang időszakos energiamaximuma; `AC`: a teljes
  váltakozó energia maximuma.
- `R`: a felső hang arányának, `Q`: a domináns hang AC-energián belüli
  arányának szélsőértékei; `0-0` akkor is lehet, ha nem volt megfelelő mérés.
- `D` / `W`: az adaptív és rögzített döntés eltérései / gyenge ablakok
  időszakos mintavételezéssel számolt darabszáma.
- `F`: alsó frekvencia és hangolási állapot (`S`: keres, `C`: frissen
  igazolt, `P`: próbálkozott, `-`: egyik sem); `Viv`: vivőjelzés,
  `Szink`: friss, megerősített szinkronjelzés.
- `OVF`: összesített mintavesztések száma / az időszak okbitjei:
  `1` ADC FIFO, `2` mintasor, `4` ADC-konverziós hiba. A Nano fáziskódja
  itt nem értelmezett. `QP`: a 1024 elemű sor időszakos csúcsfoglaltsága.
- `REF`: az adaptív döntés referenciái; `DEC`: a három dekóder időeredményeinek
  összesített számai. `BC`: felismert broadcast-címek / eldobott keretek száma.
  Az érvényes broadcast-adat külön sorban, hexadecimálisan és nyomtatható
  ASCII-szövegként jelenik meg.
- `Kal`: `NINCS`, `BETOLTVE`, `FUGGO`, `MENTVE`, `SERULT`,
  `MENTESI_HIBA`, `TOROLVE`, `TORLESI_HIBA` vagy `LETILTVA`.
- `Beall`: `NINCS`, `BETOLTVE`, `FUGGO`, `MENTVE`, `SERULT` vagy
  `MENTESI_HIBA` a menübeállítások tárolási állapota.
- `DCF`: az alábbi állapot, majd az adási ablakban feldolgozott másodpercek
  és a beállított időköz percben.
  - `KI`, `HIBA`: az adás kikapcsolt, illetve az adó vagy a keret
    előkészítése hibát jelzett.
  - `IDOKOZ`: az előző adás befejezése utáni várakozási idő még nem telt le.
  - `SZOKOMP`: a lehetséges szökőmásodperc körüli védett időablak miatt az
    adás nem indulhat.
  - `VARAKOZAS`: az adó a további indítási feltételekre vár.
  - `INDUL`: a kezdő perchatárra vár, közben a HGA-vétel működik;
    `ADAS`: az adás folyamatban van, a HGA-vétel és a keverő áll.
- `DcfHatra`: a beállított időközből hátralévő másodpercek, felfelé
  kerekítve; aktív vagy kikapcsolt adásnál nulla.
- `DcfFriss`: `1`, ha friss, megerősített és továbbfuttatható idő van;
  egyébként `0`. Az időköz letelte és a többi feltétel ettől független.
- `DcfHga`: a jelenlegi indítási várakozás utolsó HGA-átkapcsolási akadálya (`NINCS`, `KERET`,
  `MINTASOR`, `MINTAHIBA`); `DcfElutasit`: a perchatáron elutasított
  indítások összesített száma. Új ütemezés esetén is megfigyelhető az ok.

A `DCF` az összevont állapotot mutatja: egyszerre több akadály is fennállhat.
A HGA-val kapcsolatos `DcfHga` ok az utolsó szüneteltetési kísérlet eredménye,
nem feltétlenül a naplósor kiírásának pillanatnyi állapota.

`Ido=OK`: megerősített idő, `Ido=JEL`: még nem megerősített időjelölt,
`Ido=--`: nincs megjeleníthető idő; a dátum és az óraidő nem kerül a naplóba.
Az `Eredmeny` az utolsó feldolgozott időeredmény állapota: 0 érvénytelen,
1 ismétlés, 2 várakozik, 3 megerősített, 4 ellentmondás. Mintavesztéskor
visszaáll 2-re. Ez nem eseménynapló: a következő eredmény felülírhatja,
mielőtt a soros naplóban megjelenne. A `Kimaradt` az indulás óta a foglalt
vagy túl kicsi soros naplópuffer miatt kihagyott naplóüzenetek száma; nem
a vevő mintavesztését méri.

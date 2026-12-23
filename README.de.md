# WaveChip64 – von Nuxman

Ein Synthesizer für Akai-MPC-Standalone-Geräte im Stil eines legendären 8-Bit-Soundchips aus den Heimcomputern der 80er. Er ist komplett neu geschrieben und nutzt keinen Code aus bestehenden Emulatoren wie reSID. Vorlage war nur das öffentlich dokumentierte Verhalten des Chips: Oszillator-Bits, Rauschgenerator-Taps und die Hüllkurven-Zeittabelle.

**Instrument** · 0 Ein / 2 Aus · MPE (noch nicht zuverlässig) · läuft auf MPC X, Live, Live II, One, One+, Key 61, Key 37, Force, Live III, XL (MPC OS 3.10.1 oder neuer). Gebaut mit MPC Plugin SDK 1.2. **Läuft nicht auf der MPC Sample**, weil sie nur Effekte lädt.

Die bebilderte Anleitung ist `WaveChip64 Anleitung.pdf`: jede Seite, jeder Regler, und wann sich VU-Meter und Schlagzeugerin bewegen.

**Auf der MPC finden:** Taste **Sounds** drücken und **Plugins** wählen. Dort steht WaveChip64 mit eigener Kachel in der Gruppe **External Plugins**. Auch im Plugin-Browser einer Plugin-Spur steht es unter **External Plugins**.

**Drei Arten zu spielen:**

1. **Als Synthesizer:** auf den Pads spielen wie jedes andere Instrument. Mit *Init Pulse* anfangen und *Pulse Width* und *PWM Depth* drehen, oder durch die 77 Presets blättern. Bei *Arp Chord* spielt ein Pad einen ganzen Akkord.
2. **Als Drum-Maschine:** *Chip Drum Kit* laden. Jedes Pad ist ein Chip-Drum, die Seite DRUMS zeigt, welcher. *Kit Type* drehen, während der Beat läuft.
3. **Mit dem Tracker, wie damals am C64:** Noten stehen in einer Tabelle, die von oben nach unten abläuft, eine Spalte pro Stimme. Ein fertiger Song zeigt sofort, wie es geht: Öffne die Seite TRACKER, wähle unter PATTERN FILE **chip song instruments** und tippe auf **LOAD**. Stell die MPC-Sequenz auf 4 Takte und drücke PLAY (**TRACKER** unten links muss grün auf **ON** stehen, in einem neuen Projekt ist das so). Du hörst Melodie, Akkorde, Bass, Kick und Snare aus nur drei Stimmen. Tippe dann eine Note an, drehe *Note* und hör, was sich ändert.

## Was es kann

- **Oszillator wie auf dem Chip**: 24-Bit-Phasenzähler und 12-Bit-Ausgang. Wellenformen: Dreieck, Sägezahn, Puls (Breite und PWM-LFO) und Rauschen aus einem 23-Bit-Schieberegister.
- **Kombinierte Wellenformen** (Tri+Saw, Tri+Pulse, Saw+Pulse, alle drei) als bitweises UND, wie beim Chip: dünne, schräge Klänge.
- **Ring Mod** und **Hard Sync** gegen einen zweiten, internen Modulator-Oszillator (Abstand über *Mod Tune*). Ring Mod wirkt wie auf dem Chip nur auf Dreieck-Wellenformen.
- **Chip-Hüllkurve**: 8-Bit-Zähler mit den 16 originalen Zeitstufen (2 ms … 8 s Attack, 6 ms … 24 s Decay/Release) und der typischen stufigen, exponentiellen Kurve. Sustain hat 16 Stufen (0–15).
- **Filter** LP/BP/HP mit Resonanz. **6581** = angezerrt und schmutzig, begrenzter Bereich. **8580** = sauber.
- **Stimmen**: *3 Voice* (wie das Original, die älteste Stimme wird gestohlen) oder *Poly 8*.
- **Arpeggiator** für die klassischen schnellen Akkord-Arps. Der Gate bleibt offen, nur die Tonhöhe springt. Tempo in "Frames" (1/50 s, PAL) oder 1/16 und 1/32 zum MPC-Tempo. Mit *Arp Chord* spielt **eine** Taste einen ganzen Akkord.
- **Lo-Fi**: Bit Crush (16 → 4 Bit) und Decimate (Sample-Rate-Reduktion).
- Pitch Bend (Bereich einstellbar). Das Mod-Wheel (CC 1) fügt Vibrato hinzu.
- **MPE** (ab 2.3, SDK 1.2; **funktioniert noch nicht richtig, am besten ausgeschaltet lassen**). So ist es gedacht: Jede Note hat ihren eigenen Pitch Bend, Druck (*Press*) und Wischen (*Slide*), von den MPC-Pads oder einem MPE-Controller. Einschalten auf der Seite **MPE** (Taste oben rechts auf MASTER): *MPE On*, Zone, Kanäle, Bend Range. Unter *MPE Performance* wählt man für Press und Slide je ein Ziel und eine Tiefe: **Vibrato** (bis 100 Cent zusätzlich), **Pulse Width** (±45 % um den Pulse-Width-Regler), **Cutoff** (±3 Oktaven), **Volume** (bis ×1,5 lauter bzw. leiser) oder **Resonance**. Standard: Press → Vibrato, Slide → Pulse Width, beide 100 %. Press wirkt nur nach oben (0…1), Slide um seine Mitte. Im Arp-Modus folgt die Arp-Stimme der ersten gehaltenen Taste. Drums, Tracker und Instrumente nutzen MPE nicht. Ohne *MPE On* spielt alles wie bisher. Die MPC zeigt an der Plugin-Kachel ein MPE-Abzeichen.
- **Glide, Groove und Chip Echo** (ab 1.5, Seite ARP+VIB): *Glide* lässt Töne ineinander gleiten. *Rhythm* zerhackt gehaltene Töne und Akkorde (auch das Arp) im Takt der MPC nach einem 16-Schritt-Muster: Straight, 8ths, Offbeat, Gallop, 3-3-2, Clave, Skip, Stutter, Broken oder Random (jeden Takt neu). *Gate* bestimmt, wie lang jeder Schritt klingt, *Swing* schiebt jeden zweiten 1/16-Schritt nach hinten. Eine Schritt-Anzeige zeigt das Muster und den laufenden Schritt. *Chip Echo* ist ein Echo im Songtempo (1/16 bis 3/8, auch triolisch) mit dumpfen, angerauten Wiederholungen: *Echo Time*, *Feedback*, *Echo Mix* und *Ping-Pong* (springt zwischen links und rechts).
- **Drum Kit** (ab 1.1): Jede Taste einer Oktave ist ein Chip-Drum, gespielt wie in 8-Bit-Spielemusik. Alle 1/50 s (ein "Frame") wechseln Wellenform und Tonhöhe nach einer kleinen Tabelle. Mehr dazu im Abschnitt "Drum Kit".

## Tracker (ab 2.0)

Ein eingebauter Tracker im Stil der 8-Bit-Musikeditoren (eigener Code, kein fremder Player). Ein Pattern hat **64 Zeilen × 3 Stimmen**. Jede Zelle enthält:

- **Note** (`C-4` usw.); `===` ist Note-Off, `---` heißt "nichts".
- **Wellenform** (`TRI`, `SAW`, `PUL`, `NOI`, `T+S`, `T+P`, `S+P`, `TSP`); `...` behält die Welle. Ohne gesetzte Welle spielt die Waveform des Sounds.
- **Effekt** mit Hex-Wert:

| Nr. | Effekt | Wert |
|---|---|---|
| 1 | Slide Up | Tonhöhe steigt um Wert/32 Halbtöne pro 1/50 s und bleibt bis zur nächsten Note |
| 2 | Slide Down | genauso abwärts |
| 3 | Arpeggio | xy: alle 1/50 s Ton, Ton + x, Ton + y Halbtöne |
| 4 | Pulse W | Pulsbreite der Stimme (00–FF), bleibt bis zur nächsten Angabe |
| 5 | Volume | Lautstärke der Stimme (00–FF) |

**Abspielen:** *Tracker* auf PLAY und die MPC starten. Der Tracker läuft synchron zum MPC-Tempo und zur Song-Position (sampelgenau, auch bei Loop, Locate und Tempowechseln), *Rows/Beat* bestimmt die Zeilenlänge. Er spielt die Stimmen 1–3 mit dem gewählten Sound (im Drum-Kit-Modus die Drums). Solange er läuft, sind Arpeggiator und Rhythm-Gate aus, und live gespielte Noten nutzen die Stimmen 4–8. Bei Stop klingen die Töne mit dem Release aus.

**Hören:** Auf der MPC PLAY drücken. Der Schalter **TRACKER** unten links muss auf **ON** stehen (grün). Ab 2.8.1 ist er von Anfang an eingeschaltet, und ein Klang-Preset verstellt ihn nicht mehr. Leuchtet dort **OFF** rot, bleibt der Tracker stumm (Farben ab 2.6.1). Ein leerer Tracker tut nichts: Arpeggiator und Rhythmus-Gate arbeiten dann wie gewohnt. Ältere Projekte behalten ihren gespeicherten Schalterstand.

**Eingeben:** Zelle antippen (Cursor = weißer Rahmen) und mit den vier Reglern rechts Note, Welle, Effekt und Wert einstellen. Mit *REC* an schreibt jede Pad- oder MIDI-Note in die Cursor-Zelle, danach springt der Cursor um *Step* Zeilen weiter. Läuft die MPC, nimmt REC live auf (ab 2.9): Jede Note kommt in die Zeile, die gerade spielt (auf die nächste Zeile gerundet), in der Spalte des Cursors, und die Tabelle läuft mit. Hältst du eine Note über die nächste Zeile hinaus, kommt beim Loslassen ein `===` in die Tabelle; kurze Anschläge (Drums) bleiben einzelne Zellen. `===` schreibt ein Note-Off, `CLR` löscht die Zelle, `UNDO` nimmt die letzten Änderungen in der Tabelle der Reihe nach zurück (bis zu 64; grau = nichts mehr da; ab 2.9). Die Undo-Taste der MPC kennt nur Reglerbewegungen, nicht die Tabelle. REC ist seit 2.9 eine einzelne Taste: antippen = an (rot), noch mal = aus. Ist unten (oder auf der INSTR-Seite) ein Instrument gewählt, spielen Pads und Tastatur dieses Instrument in ihrer Tonhöhe, mit oder ohne REC; `--` spielt das Preset (ab 2.9). `CLR` zweimal schnell antippen fragt *CLEAR THE GRID?*: PATTERN leert das gezeigte Pattern, SONG alle Patterns samt Reihenfolge, NO bricht ab; UNDO holt es zurück. 16 Zeilen sind sichtbar; *00/10/20/30* blättert. Läuft der Tracker und REC ist aus, folgt die Ansicht der spielenden Zeile (heller Balken). Zeilennummern auf dem Schlag sind gelb.

**Song-Tempo (ab 2.7):** Rechts in der Titelleiste steht, für welches Tempo der Song gemacht ist, zum Beispiel `93.75 BPM`. Der Rahmen vergleicht es mit dem Tempo der MPC: **grün** = passt (bis 0,05 BPM Abweichung), **gelb** = fast (bis 2 BPM, etwa 94 statt 93,75), **rot** = weit daneben. Grau mit `---` heißt: In der Datei steht kein Tempo. Einstellen muss man es an der MPC, ein Plugin kann das nicht. In Pattern- und Song-Dateien steht es in der Zeile `bpm 93.75`; fehlt sie, liest das Plugin die Bemerkung `# MPC: 93.75 BPM` älterer Konverter-Dateien. SAVE schreibt das Tempo der MPC in die Datei (passt es zum Song, bleibt dessen genauer Wert), und das MPC-Projekt merkt es sich. Ein einzelnes Pattern, das in einen Song geladen wird, ändert dessen Tempo nicht.

**Sequenzlänge (ab 2.7.1):** Auch das Feld BARS hat einen farbigen Rahmen. **Grün** = die MPC-Sequenz passt zum Song (oder ist um ganze Durchläufe länger), **gelb** = es fehlt nichts, aber die Länge passt nicht genau, **rot** = zu kurz, hintere Teile spielen nie. Violett heißt: Länge noch unbekannt. Meldet die MPC die Länge nicht, misst das Plugin sie, sobald die Sequenz einmal durchgelaufen ist. Rote Rahmen (BARS und BPM) blinken alle 3 Sekunden kurz, gelbe und grüne nicht.

**Mixer (ab 2.8):** Ein Tipp auf einen Spaltenkopf (VOICE 1, VOICE 2, VOICE 3 oder DIGI) macht aus den vier Reglern rechts einen Mixer mit einer Lautstärke pro Spalte, auch auf den vier Q-Links und auch bei laufendem Song. Bei *Off* ist die Spalte stumm. Der Kopf zeigt die Lautstärke immer an: 100 % gedimmt, darunter gelb, OFF rot. Ab 2.9 sind die Köpfe große Tasten mit einem Rahmen in der Farbe der Spalte und einem Balken für die Lautstärke; bei offenem Mixer sind ihre Rahmen weiß. Ein Tipp in eine Zelle (oder noch einmal auf den Kopf) bringt EDIT CELL zurück. Die Werte werden mit Effekt 5 verrechnet, live gespielte Noten bleiben unberührt. Gespeichert wird im MPC-Projekt und in Song- und Pattern-Dateien als `mix 100 80 100 60` (nur wenn etwas nicht auf 100 steht; ältere Versionen überlesen die Zeile). Ein Song ohne diese Zeile stellt alles auf 100 %, ein Klang-Preset ändert den Mixer nicht. Die Lautstärken lassen sich automatisieren.

**DIGI-Spalte (ab 2.8):** Die vierte Spalte spielt 4-Bit-Samples, wie sie Musiker in den 80ern dem 6581 über das Lautstärke-Register entlockten (Gitarren, Drums, Sprache). Es klingt immer nur ein Digi, ein neues schneidet das alte ab. Eine Zelle besteht aus Note und Klangnummer (orange). Zelle antippen: Das Feld bei INSTRUMENT wird orange und zeigt Nummer und Namen, ein Tipp darauf öffnet die Liste der Klänge (bis 2.10.0 mit Pfeilen), *Note* die Tonhöhe. Ein Tipp auf die Nummer setzt den aktuellen Klang ein, mit REC schreiben die Pads in diese Spalte, `===` stoppt, `CLR` leert. Von den Effekten wirken 1, 2 und 5 (Slide auf, Slide ab, Lautstärke), *Cell Wave* hat hier keine Funktion.

- **Eingebaut** (alle im Code berechnet, keine fremden Samples): `1` Guitar (Grundton A-2), `2` Orch Hit, `3` Kick, `4` Snare, `5` Tom High, `6` Tom Mid, `7` Tom Low, `8` Wow (natürliche Tonhöhe bei C-4). Hörbeispiel: Vorlage **chip song digi**.
- **Eigene Klänge:** WAV-Dateien in den Ordner **`WaveChip64 Digis`** ganz oben auf einem Laufwerk legen (auf dem Laufwerk des Plugins legt es ihn selbst an). Sie werden auf Mono, 4 Bit und höchstens 8 kHz umgerechnet, höchstens 5 Sekunden, und bekommen die Nummern `9` und `A`–`Z`. Der Dateiname wird zum Namen (bis 16 Zeichen). Die Klänge liegen im MPC-Projekt und in den Song-Dateien, die WAVs werden danach nicht mehr gebraucht.
- **Im Textformat** ist es ein viertes Feld pro Zeile, `| A-3 1 5 C0` (Note, Klang, Effekt, Wert), eigene Klänge stehen als `digi 9  rate 5420  note C-4  name CLAP` und `data …` (eine Hex-Ziffer pro Sample) in der Datei. Ältere Versionen überlesen beides.

**Pattern-Dateien (ab 2.1):** Rechts in der Werkzeugleiste steht unter *FILE* der Name der gewählten Datei. Ein Tipp auf den Namen öffnet die Liste aller Dateien, danach geht auch das Datenrad oder Q-Link 1 (bis 2.10.0 gab es Pfeile ◀ ▶ neben dem Namen). Seit 2.1.2 läuft die Leiste über die ganze Seitenbreite, die vier Regler rechts sitzen dafür höher. Jeder Druck auf LOAD oder SAVE lässt den Rahmen mindestens 0,4 s gelb aufleuchten, damit man auch beim erneuten Laden derselben Datei sieht, dass es geklappt hat. **LOAD** lädt die Datei ins Pattern (ein `rows/beat` darin wird übernommen). **SAVE** schreibt das Pattern als neue Datei `pattern_001.txt`, `pattern_002.txt` … und überschreibt nie eine vorhandene. **DEL** (ab 2.9) löscht die gewählte Datei nach einer Rückfrage; das geht nur bei deinen eigenen Dateien in einem Ordner `WaveChip64 Patterns`, bei den mitgelieferten ist DEL grau. Was im Tracker steht, bleibt. Der Rahmen um den Namen zeigt das Ergebnis: gelb = läuft, grün = geladen, cyan = gespeichert, rot = Fehler (Datei unlesbar, kein Pattern darin, Laufwerk schreibgeschützt).

Die Dateien sind einfache Textdateien, die man am PC mit jedem Editor schreiben kann. Sie liegen in einem Ordner **`WaveChip64 Patterns`** ganz oben auf einem Laufwerk:

- auf dem Laufwerk, auf dem das Plugin installiert ist (neben `VST2 Plugins`). Dorthin speichert SAVE, und der Ordner bleibt bei Plugin-Updates erhalten;
- auf jedem USB-Stick oder jeder SD-Karte in der MPC (alle Laufwerke unter `/media`). Liegt die gewählte Datei auf einem Stick, speichert SAVE auf diesen Stick;
- dazu kommen die Vorlagen des Plugins (`Content/Patterns`). Ein Update ersetzt sie, darum dort nichts Eigenes ablegen:

| Vorlage | Rows/Beat | Inhalt | passender Sound |
|---|---|---|---|
| arp cascade | 8 | schnelle Akkord-Arpeggios auf zwei Stimmen, Puls-Bass | Init Pulse, Bubble Arp |
| bass acid slide | 4 | Saw-Bass mit Slides auf und ab, Rausch-Ticks | 6581 Reso Bass, Shadow Bass |
| demo arp groove | 4 | Puls-Bass, Akkord-Arpeggios, Rausch-Hats | Init Pulse |
| demo slide lead | 4 | Saw-Lead mit Slides, Bass mit wandernder Pulsbreite | Classic Lead |
| chip song instruments | 4 | ganzer Chip-Song: Lead, Akkord-Arpeggios, Bass mit Kick und Snare (ab 2.2) | jeder (nutzt Instrumente) |
| drums kit groove | 4 | Schlagzeug: Kick, Snare, Hats, Crash, Tom-Fill (seit 2.2 mit Instrumenten) | jeder |
| drums synth beat | 4 | Schlagzeug aus Wellenformen (Kick = Dreieck mit Slide Down) | normale Sounds, z. B. Init Pulse |
| melody a minor | 4 | Melodie in a-Moll, Akkord-Arpeggio, Dreieck-Bass | Init Pulse, Classic Lead |
| melody waltz | 3 | langsamer Walzer, Dreieck-Melodie, gebrochene Akkorde | Chip Flute, 8580 Tri Organ |
| chip song digi | 4 | der Chip-Song mit Gitarre und Trommel-Wirbel in der DIGI-Spalte (ab 2.8) | jeder (nutzt Instrumente) |
| song template | 4 | Song-Vorlage mit Erklärungen: zwei Patterns, Reihenfolge, Loop (ab 2.4.3) | jeder (nutzt Instrumente) |

Noten ohne Instrument spielt WaveChip64 mit dem gerade eingestellten Preset; Noten mit Instrument klingen immer gleich (siehe Instrumente).

Neue Dateien oder ein eingesteckter Stick erscheinen nach etwa 2 Sekunden in der Liste. Es werden bis zu 64 Dateien angezeigt: seit 2.4.7 zuerst deine eigenen, dann die mitgelieferten, jeweils alphabetisch. Groß- und Kleinschreibung, Leerzeichen und Bindestriche im Ordnernamen sind seit 2.4.7 egal. Bis 2.4.6 konnte die Suche auf 32-Bit-Geräten wie der One+ an Laufwerken mit großen Dateinummern scheitern; dann erschienen nur die mitgelieferten Dateien. Ganz am Ende der Liste steht seit 2.4.8 für jedes Laufwerk, was gefunden wurde: `(STICK: 3 files)`, `(STICK: no folder)` = kein Ordner `WaveChip64 Patterns` ganz oben auf dem Laufwerk, `(STICK: 0 of 5 .txt)` = Ordner da, aber keine der 5 Dateien endet auf `.txt`, `(STICK: error 13)` = Laufwerk nicht lesbar, `(no USB stick or card)` = kein Laufwerk gefunden. Mit ◀ von der ersten Datei aus ist man sofort dort. Das Lesen und Schreiben läuft in einem eigenen Thread, nie im Audio-Thread.

Aufbau einer Datei:

```
WaveChip64 pattern
rows/beat 4
# Kommentare beginnen mit #
00 | C-3 PUL 4 30 | C-4 SAW . .. | --- ... . ..
01 | --- ... . .. | === ... . .. | --- ... . ..
```

Jede Zeile beginnt mit der Zeilennummer in Hex (00–3F) und `|`. Danach folgt pro Stimme: Note (`C-4`, `C#4`, `===` Note-Off, `---` leer), Welle (`TRI SAW PUL NOI T+S T+P S+P TSP`, `...` behalten), Effekt (1–5, `.` keiner) und Wert (Hex 00–FF). Felder dürfen fehlen (`00 | C-3` reicht), Kleinschreibung geht, fehlende Zeilen bleiben leer, alles andere wird ignoriert.

### Hilfe (ab 2.4.3)

Die Taste **?** in der Titelleiste der TRACKER-Seite schaltet den Hilfe-Modus ein (sie leuchtet dann). Rechts, wo sonst die vier Regler stehen, erscheint die Erklärung; jeder Tipp auf eine Taste, ein Feld oder eine Tabellenspalte zeigt dort, was sie tut, und der angetippte Bereich bekommt einen gelben Rahmen. Im Hilfe-Modus ändern Tipps nichts, die Q-Link-Regler funktionieren weiter. **?** noch einmal antippen beendet die Hilfe. Die Texte sind englisch und in Großbuchstaben (die Pixel-Schrift hat keine Kleinbuchstaben). 22 Themen: Hilfe, PAT, BARS, POS, =>, BPM (ab 2.7), Zeilennummern, Stimmen, Note, Instrument, Welle, Effekt, Wert, Seiten, Tracker, REC, aktuelles Instrument, ===/CLR, R/B, Step, Pattern-Datei, LOAD/SAVE.

In 2.4.3 und 2.4.4 lagen die unsichtbaren Hilfe-Tippflächen (und in 2.4.4 die LOAD-Frage) auf der MPC immer über der Seite, weil die MPC die dort benutzten Sichtbarkeitsregeln nicht kennt. Seit 2.4.5 nutzen Hilfe und LOAD-Frage nur noch die Regel, die das SDK selbst verwendet.

**INSTR-Seite (ab 2.6):** Auch hier gibt es die Taste **?**, mit 17 Themen (Instrument, PRESET/USER, Klangname, LOAD, SAVE, DEL, Hüllkurve, Filter, Pulse + Mod, Schritt-Tabelle, Welle, Tonhöhe, Speed, Chip, TEST, COPY/PASTE/INIT). Der Schalter gilt für beide Seiten zugleich. Der grüne Knopf **TEST** leuchtet auf, solange die Testnote (C-4) klingt. Die drei Bereiche links (ENVELOPE, FILTER, PULSE + MOD) reagieren jetzt auf ihrer ganzen Fläche; bis 2.5.2 fingen die Wertefelder und Kurven die Tipps ab, nur die Lücken dazwischen wirkten.

### LOAD fragt nach (ab 2.4.4)

Steht schon etwas im Tracker (eine Note in irgendeinem Pattern oder eine Song-Reihenfolge), fragt **LOAD** erst nach: „LOAD THIS FILE?“ mit dem Dateinamen, **YES** lädt, **NO** bricht ab (eine andere Datei wählen bricht auch ab). Ist der Tracker leer, lädt LOAD sofort. Ab 2.8.3 merkt sich das MPC-Projekt auch, welche Datei gewählt war. Nach dem Laden des Projekts wird sie wieder gewählt, sobald sie gefunden ist (ein USB-Stick braucht nach dem Start ein paar Sekunden). Fehlt sie, steht die erste Datei der Liste da. Eine Song-Datei ersetzt den ganzen Song. Lädst du eine Pattern-Datei, während ein Song im Tracker steht (oder ein anderes Pattern als 01 gezeigt wird), gibt es ab 2.8.2 drei Tasten: **NEW** leert den Tracker und lädt nur dieses Pattern (Song steht dann auf *-*, BARS zeigt seine Länge), **INSERT** setzt es in das gezeigte Pattern und lässt den Song stehen, **NO** bricht ab. Vorher blieb der alte Song immer stehen. Was nicht gespeichert war, ist nach YES und NEW weg.

### Instrumenten-Bibliothek (ab 2.4.3)

Oben auf der INSTR-Seite, rechts neben dem Titel: Mit ◀ ▶ wählst du eines von 36 fertigen Instrumenten mit Namen, **LOAD** kopiert es in das Instrument, das du gerade bearbeitest (die Nummer unten links). Danach kannst du es wie jedes Instrument verändern.

| Gruppe | Instrumente |
|---|---|
| Drums (um C-3 spielen) | Kick · Kick Punch · Kick Deep · Kick Rock · Snare · Snare Noise · Snare Tight · Clap · Hat Closed · Hat Open · Tom · Crash |
| Bässe | Bass PWM · Bass Pluck · Bass Sweep · Bass Reso · Bass Octave |
| Leads | Lead Saw · Lead Sync · Lead Snazzy · Lead Bright · Lead Buzz · Lead Trill · Flute · Ring Bell |
| Akkorde (Grundton halten) | Arp Major · Arp Minor · Arp Major 7 · Arp Minor 7 · Arp Power · Strum Minor |
| Effekte | FX Laser · FX Coin · FX Jump · FX Explosion · Init |

Kick Rock, Snare Noise, Bass Pluck, Lead Snazzy, Lead Buzz und Strum Minor sind die für das Rock-Set vermessenen Instrumente. Die Bibliothek steht in `src/ins_library.h`.

**Eigene Instrumente (ab 2.6):** **PRESET / USER** in der Titelleiste der INSTR-Seite schaltet zwischen den 36 fertigen Klängen und deinen eigenen um. **SAVE** speichert das gerade bearbeitete Instrument als neuen USER-Klang und überschreibt nie einen. Jeder Klang ist eine kleine Textdatei im Ordner `WaveChip64 Instruments` ganz oben auf dem Laufwerk des Plugins; derselbe Ordner auf einem Stick oder einer Karte wird mit angezeigt (bis zu 128 Klänge). Die Dateien gelten für alle Projekte, überstehen Plugin-Updates und lassen sich weitergeben. Neue Klänge heißen `USER 01`, `USER 02` …; umbenennen geht am PC über den Dateinamen. **DEL** (nur in der USER-Bank zu sehen) löscht den gezeigten Klang nach einer Rückfrage endgültig; Instrumente in Songs bleiben, wie sie sind. Der Rahmen um den Namen zeigt das Ergebnis: gelb = läuft, grün = geladen, cyan = gespeichert, rot = Fehler. Auf der TRACKER-Seite gibt es keine Umschaltung: Ein Song spielt immer seine eigenen 35 Instrumente, die Bänke füllen sie nur.

### Song-Vorlage (ab 2.4.3)

Unter den mitgelieferten Dateien gibt es **song template**: ein kleiner Song aus zwei Patterns (Intro einmal, dann der Teil mit Melodie in Schleife), nur mit den Start-Instrumenten. Die Datei erklärt in englischen Kommentarzeilen jeden Teil des Song-Formats, wie man sie auf den Stick bringt und welche Instrumente es gibt. Zum Selbermachen am PC: kopieren, ändern, unter neuem Namen in `WaveChip64 Patterns` auf dem Stick speichern.

### Seite SID: Konverter direkt auf der MPC (ab 2.10)

`.sid`-Dateien in einen Ordner `WaveChip64 SID` ganz oben auf einem USB-Stick, einer SD-Karte oder einem internen Laufwerk legen. Auf seinem eigenen Laufwerk legt das Plugin den Ordner selbst an. Dateien, die ganz oben auf dem Laufwerk liegen, findet es auch.

1. **Datei:** das große Feld antippen und in der Liste wählen, oder mit Datenrad oder Q-Link 1 durchgehen.
   **PLAY** (ab 2.10.1) spielt das Stück direkt aus der SID-Datei, zum Anhören vor CONVERT. Auch jede Zeile der Liste hat eine Play-Taste. Während es spielt, geht es bei anderem *Tune* oder anderer Datei sofort damit weiter. Ein zweiter Tipp, **TO TRACKER** oder der Start der MPC beendet es. Der Klang ist nah am Original, aber keine exakte Kopie des Chips.
2. **CONVERT:** Das Plugin spielt das Stück unhörbar ab und schreibt Noten, Instrumente und Samples mit. Der Balken zeigt den Fortschritt, ein zweiter Tipp bricht ab.
3. **SAVE AS PATTERN** (ab 2.10.1): speichert den Song als Pattern-Datei. Jede SID-Datei bekommt einen eigenen Ordner, zum Beispiel `WaveChip64 Patterns/Tetris/Tetris 1.txt`. Die Zahl ist die Nummer des Stücks in der SID-Datei. Überschrieben wird nichts: Ist der Name schon mit anderem Inhalt vergeben, heißt die neue Datei `Tetris 1A`.
4. **TO TRACKER:** lädt die gespeicherte Datei in den Tracker. Steht dort schon etwas, wird vorher gefragt. Danach selbst auf TRACKER tippen, ein Plugin kann die Seite nicht wechseln.

**Datei und Tune:** In einer SID-Datei stecken oft mehrere Stücke, zum Beispiel Titelmusik, Level und Geräusche. *Tune* wählt das Stück in der Datei.

- Weiße Werte sind die Standardwerte der Datei, orange sind geändert. **DEFAULTS** setzt nach einer Rückfrage alles zurück.
- Nach dem ersten CONVERT gelten Änderungen der übrigen Werte sofort. Nur eine andere Datei, ein anderes Stück oder eine andere *Length* braucht ein neues CONVERT.
- **CONVERT ALL** (nur bei Dateien mit mehreren Stücken) wandelt alle um, ab 6 Stücken mit Rückfrage. **SAVE ALL** schreibt dann je Stück eine Pattern-Datei in den Ordner der SID-Datei. **TO TRACKER** lädt das Stück, das bei *Tune* eingestellt ist. Geräusche unter 6 Sekunden werden übersprungen, lassen sich ohne CONVERT ALL aber einzeln umwandeln.
- Erreichbar sind die ersten 64 Stücke einer Datei und bis zu 256 Dateien.
- Die Einstellungen dieser Seite werden nicht im Projekt gespeichert, der Song im Tracker schon.
- **Ab 2.10.4** liest der Konverter viele Stücke genauer: Töne klingen so lange aus wie im Original, Tonhöhen-Wechsel nach dem Loslassen gehen nicht mehr verloren, und mehr Dateien spielen überhaupt. Schon umgewandelte Songs ändern sich nicht, dafür neu umwandeln.
- **Samples (ab 2.10.4):** Ein Klang aus einer SID-Datei darf bis zu 120.000 Werte lang sein (bei 8 kHz 15 Sekunden, vorher 5). Lange Samples, die ein Stück abwechselnd mit zwei Schleifen liest, bleiben ganz. Stücke, die ihre Musik schon in der Startroutine spielen, behalten ihre ersten 4 Sekunden. Ältere Versionen schneiden so lange Klänge in Song-Dateien ab und laden sie aus MPC-Projekten nicht.
- **Gebundene Noten (ab 2.10.4):** Eine Note mit *Slide Up* und Wert 0 und demselben Instrument wie die klingende Note wechselt nur die Tonhöhe, ohne neuen Anschlag. So schreibt der Konverter Legato-Melodien. Ältere Versionen schlagen solche Noten neu an.
- Sehr schnelle Stücke bekommen 8 statt 4 Zeilen pro Schlag, damit das Tempo der MPC reicht.
- **Schlagzeug und Filter (ab 2.13.1):** Kurze Schläge enden nach so vielen Bildern (1/50 s) wie im Original. Das steht als `stop 3` in der Zeile des Instruments, vor `table`; ältere Versionen überlesen es und lassen den Klang die ganze Zeile stehen. Filterwerte werden auf die Frequenz umgerechnet, die auch PLAY benutzt, gefilterte Bässe klingen dadurch heller. Auf der Seite INSTR ist `stop` noch nicht zu sehen; ein PRESET löscht es. Schon umgewandelte Songs neu umwandeln.
- **BASIC-Programme (ab 2.12):** SID-Dateien, deren Name auf *_BASIC* endet, gehen jetzt auch, mit PLAY und CONVERT. Dafür hat das Plugin einen eigenen kleinen BASIC-Interpreter, vom Original-ROM ist nichts enthalten. Das Tempo ist eine gute Schätzung, meist auf wenige Prozent genau. **BASIC PROGRAM WITHOUT MUSIC** heißt: Das Programm wartet auf eine Taste oder braucht Teile des Originalrechners, die es hier nicht gibt.

**MIDI-Dateien auf der Seite SID (ab 2.13):** `.mid`-Dateien kommen in denselben Ordner `WaveChip64 SID`. In der Liste steht dann **SID** oder **MIDI** neben dem Namen. Wählen, PLAY, CONVERT, SAVE und TO TRACKER gehen wie bei einer SID-Datei, die Seite zeigt nur andere Werte:

- **VOICES:** *3* ergibt eine Pattern-Datei. *6* ergibt zwei, `Name A` und `Name B`. A kommt in dieses WaveChip64, B in ein zweites WaveChip64 auf einer anderen Spur (dort unter PATTERN FILE laden). Beide laufen mit dem Start der MPC zusammen.
- **LISTEN:** was PLAY bei 6 Stimmen spielt: Teil A, beide zusammen oder Teil B. An den Dateien ändert es nichts.
- **CHORDS:** *ARP* spielt Akkorde als schnelles Arpeggio, *ONE* nur den höchsten Ton. **GAPS:** *FILL* lässt in Pausen einer Stimme eine andere Spur spielen. **DRUMS** und **BENDS** schalten Schlagzeug und Tonhöhen-Fahrten (als Slides) ein und aus.
- **FROM BAR / TO BAR** nimmt einen Teil des Stücks, **ROWS** die Zeilen pro Schlag. **WHO PLAYS** zeigt nach CONVERT, welche Spur auf welcher Stimme liegt, **HEARD**, wie viele Noten der Datei noch zu hören sind.
- PLAY wandelt die Datei mit den eingestellten Werten um und spielt das Ergebnis. Drehst du einen Wert, geht es an derselben Stelle damit weiter. Der Klang ist einfacher als im Tracker (ohne Effekte und Chip-Charakter des Presets).
- Welche Spur auf welche Stimme kommt, entscheidet das Plugin selbst. Wer das für jede Spur einzeln einstellen will, nimmt den PC-Konverter. Mit denselben Einstellungen schreiben beide dieselben Noten.
- Schon vorhandene Dateien bleiben: Die neuen heißen dann `Name 2` oder `Name A2` und `Name B2`.

- `src/midi_convert.h` ist die C++-Fassung der MIDI-Seite des PC-Konverters, `src/midi_play.h` der Klang von PLAY dafür. Auch hier gilt: Änderungen immer in beiden Fassungen.
- `src/sid_play.h` erzeugt den Klang von PLAY in einem eigenen Thread. Eigener Code, keine fremden Tabellen.
- `src/sid_convert.h` ist die C++-Fassung des PC-Konverters. Beide müssen gleich bleiben: Änderungen immer in beiden machen.

**Dateiliste im Tracker (ab 2.10):** Ein Tipp auf den Namen bei PATTERN FILE öffnet eine Liste aller Dateien. Ab 2.11 scrollst du alle Listen durch **Wischen** über die Namen, dazu wie bisher mit Leiste und Pfeilen. Ein Tipp auf eine Zeile wählt die Datei und schließt die Liste, geladen wird mit LOAD. **Ganzen Ordner löschen (ab 2.11):** Ordner in der Liste antippen, dann **DEL**. Nach der Frage *DELETE THE WHOLE FOLDER?* sind alle Pattern-Dateien darin endgültig weg. Mitgelieferte Ordner lassen sich nicht löschen.

**Ordner in der Liste (ab 2.10.1):** Ordner haben ein **+**. Ein Tipp zeigt ihre Dateien eingerückt darunter, ein zweiter klappt sie zu. Offen ist immer nur ein Ordner. Das Datenrad geht durch alle Dateien und öffnet Ordner von selbst. Eigene Ordner in `WaveChip64 Patterns` gehen auch, eine Ebene tief. DEL löscht nur die gewählte Datei; ist der Ordner danach leer, verschwindet er mit.

**Instrumentliste im Tracker (ab 2.10.1):** Ein Tipp auf INSTRUMENT zeigt alle 35 Instrumente mit Namen, in der DIGI-Spalte die Digi-Klänge. Die Namen werden nicht gespeichert: Klänge aus PRESET und USER erkennt das Plugin an ihren Werten, alle anderen (auch die aus SID-Dateien) bekommen eine kurze Beschreibung wie *PULSE BASS* oder *NOISE DRUM*.

### MIDI- und SID-Konverter für den PC

Im Ordner `Content/Converter` liegt **MIDI and SID to WaveChip64.html** (Oberfläche seit 2.4.6 auf Englisch). Die Datei am PC per Doppelklick im Browser öffnen, sie braucht keine Installation, keinen Server und kein Internet. Sie wandelt eine MIDI-Datei oder eine C64-SID-Datei in eine Song-Datei für den Tracker um.

- **MIDI:** Der Konverter sucht Melodie, Bass, Akkorde und Schlagzeug heraus und gibt jedem eine Stimme; Stimme, Instrument und Oktave jeder Spur lassen sich ändern. Ab 2.12: **Akkorde werden zu schnellen Arpeggios** (oder auf Wunsch zu einer Note), Schlagzeug und Bass teilen sich eine Stimme (Schlag und Basston werden ein Instrument), und Spuren auf **+** übernehmen eine Stimme für ganze Abschnitte, in denen sie schweigt. **Voices: 6** schreibt zwei Dateien, A und B: WaveChip64 auf zwei MPC-Spuren laden, auf jede eine Datei, dann spielen sie zusammen. Die Seite zeigt, wie viele der Noten zu hören sind. Schlagzeug nutzt die mitgelieferten Drum-Instrumente; Pitch-Bends werden zu Slides, Klavier-, Glocken- und Zupfakkorde klingen aus, Lautstärken der MIDI-Datei werden nicht übernommen. Bei Läufen, die schneller sind als die Zeilen, fehlen Töne, und Spuren auf **+** lassen solche Stellen ganz weg: Dafür mehr Zeilen pro Schlag wählen.
- **SID:** Das Stück wird im Browser auf einem nachgebildeten C64 (6502, Timer, Raster-Interrupt) abgespielt, PSID und RSID. Aus den Registern des Soundchips liest der Konverter die Noten der drei Stimmen, das Tempo (auch krumme Frames pro Zeile) und bis zu 35 Instrumente (ab 2.5) mit Hüllkurve, Pulsbreite, Filter, Ring/Sync und Wellen-Tabelle. Arpeggios werden als Tabelle erkannt, lange Tonhöhen-Fahrten und gezogene Töne als Slides im Pattern (ab 2.10.2, sauberer ab 2.10.3). Wiederholt sich das Stück, wird `loop` gesetzt. Subtune und Länge sind wählbar.
- **Digis (ab 2.8):** Spielt ein SID-Stück Samples über das Lautstärke-Register, findet der Konverter die Klänge selbst: Er beobachtet, welcher Befehl die Sample-Daten liest. Startadresse = Klang, Lesegeschwindigkeit = Tonhöhe. Die Klänge kommen in die Song-Datei, die Einsätze in die DIGI-Spalte. Ketten aus sehr kurzen Stücken werden zu längeren Klängen verbunden. Gehaltene Töne (Anschlag und ein Stück, das sich ohne Lücke wiederholt) werden ab 2.8.1 ein einziger langer Klang. Ab 2.8.1 stimmt außerdem das Tempo von Stücken mit Digis genauer (vorher bis zu 5 % zu langsam), und Stücke, die ihren Bildschirm-Takt mit `INC $D019` bestätigen, werden richtig gelesen. Songs, die du mit einer älteren Fassung aus so einem Stück umgewandelt hast, wandelst du am besten neu um. Wiederholt sich die Digi-Spur als Ganzes und zeigen die Noten keinen Takt, richtet sich das Zeilenraster nach dieser Wiederholung. Digis über Pulsbreite oder Test-Bit werden nicht erkannt. Umgewandelte Originalstücke nur privat nutzen.
- Die Vorschau zeigt die Patterns wie im Tracker, **Listen** spielt eine grobe Skizze. Passt ein Stück nicht in 64 Patterns, kürzt **Shorten to fit** es auf den längsten passenden Ausschnitt.
- **Save file** legt die `.txt` in den Download-Ordner. Sie kommt auf den Stick in `WaveChip64 Patterns` und wird auf der TRACKER-Seite mit LOAD geladen. Das Tempo der MPC auf den angezeigten BPM-Wert stellen; seit 2.7 zeigt ihn auch die TRACKER-Seite.

Grenzen: Vibrato, schnelle Slides und Filterfahrten über mehrere Noten gehen verloren. SIDs mit Multispeed-Playern lassen sich nur grob übertragen. Umgewandelte Stücke anderer Komponisten sind nur für den eigenen Gebrauch gedacht.

### Song-Modus (ab 2.4)

Der Tracker hat **64 Patterns** (01–40 hex; bis 2.4 waren es 16) und eine **Abspielreihenfolge** mit bis zu 64 Positionen. Seit 2.4.1 bedienst du ihn in der Titelleiste über der Tabelle: links ◀ `PAT 01` ▶, rechts ◀ `POS 00` ▶ und ◀ `=> 01` ▶. Dieselben Werte liegen auch auf der dritten Q-Link-Spalte (Dateifeld antippen: Q-Link 2 Pattern, 3 Song, 4 Pos Pattern).

**Takte (ab 2.4.1):** Neben `PAT` steht, wie viele Takte die MPC-Sequenz mindestens haben muss: mit Song an für den ganzen Song, sonst für ein Pattern (bei 4 Rows/Beat sind das 4 Takte pro Pattern). Ist die Sequenz kürzer, springt die MPC vorher an den Anfang zurück, und der Song kommt nie über die ersten Patterns hinaus. Die Länge der Sequenz kann ein Plugin nicht selbst ändern; stell sie auf der MPC ein.

| Regler | Anzeige | Wirkung |
|---|---|---|
| **Pattern** | `PAT 01` (pink) | welches Pattern du siehst und bearbeitest |
| **Song** | `SONG -` / `POS 00` (gelb) | *Off* (ganz links): das bearbeitete Pattern läuft in Schleife, wie vor 2.4. *Pos 00–3F*: Song-Modus an, und der Regler wählt die Position der Reihenfolge, die *Pos Pattern* bearbeitet |
| **Pos Pattern** | `=> 01` / `=> END` (cyan) | welches Pattern an dieser Position spielt. *End* beendet den Song dort |

Die Reihenfolge füllst du von Position 00 an lückenlos: Song auf *Pos 00*, Pos Pattern auf 01, Song auf *Pos 01*, Pos Pattern auf 02 und so weiter. Nach der letzten Position springt der Song zur Loop-Position zurück (Standard 00; eine andere Loop-Position geht nur über die Song-Datei, Zeile `loop`).

Der Song folgt der MPC-Song-Position: Takt 1 der Sequenz ist Position 00, ein Pattern dauert 64 Zeilen. Bei 4 Rows/Beat sind das 4 Takte. Läuft der Song, springen Pattern, Song und Pos Pattern mit (ab 2.9 auch mit REC an), die Tabelle zeigt das gerade spielende Pattern.

**Speichern:** Alle Patterns und die Reihenfolge werden mit dem Projekt gespeichert. Ältere Versionen (2.4) lesen davon nur die ersten 16 Patterns. Alte Projekte laden ihr Pattern als Pattern 01. Ein Projekt mit Song in einer älteren WaveChip64-Version öffnet nur Pattern 01.

**Song-Dateien:** Ist mehr als Pattern 01 belegt oder eine Reihenfolge gesetzt, schreibt SAVE eine Song-Datei `song_001.txt`. Darin stehen alle belegten Patterns und die Instrumente. LOAD einer Song-Datei ersetzt den ganzen Song und schaltet Song auf *Pos 00*. LOAD einer normalen Pattern-Datei fragt ab 2.8.2: NEW ersetzt alles, INSERT lädt sie in das gerade bearbeitete Pattern, der Rest des Songs bleibt.

```
WaveChip64 song
rows/beat 4
order 01 02 03 02 03 04
loop 01
pattern 01
00 | C-3 1 PUL . .. | --- . ... . .. | --- . ... . ..
pattern 02
00 | ...
```

`order`: Patterns in Abspielreihenfolge (Hex 01–40). `loop`: Position, an der es nach dem Ende weitergeht. Jede Zeile `pattern NN` beginnt ein Pattern, die Zeilen darunter gehören dazu.

### Instrumente (ab 2.2)

Wie in den Trackern der 8-Bit-Zeit programmiert man den Chip direkt, ohne Preset: Jede Zelle hat eine **Instrument-Spalte** (`.`, `1`–`9` oder `A`–`Z`, pink zwischen Note und Welle). Eine Note mit Instrument spielt mit den Chip-Einstellungen dieses Instruments, egal welches Preset geladen ist. So entsteht ein ganzer Song (Schlagzeug, Bass, Arpeggios, Lead) mit *Init Pulse*. Eine Note ohne Instrument spielt wie bisher mit dem Preset (oder den Drums im Kit-Modus).

Ein Instrument besteht aus:

- **Hüllkurve** Attack, Decay, Sustain, Release (0–F, die SID-Stufen),
- **Filter** Off/LP/BP/HP, Cutoff (00–FF), Reso (0–F) und Cut Sweep (Cutoff ändert sich pro 1/50 s),
- **Pulsbreite** (00–FF) mit Sweep (pendelt zwischen 08 und F7), **Ring-Mod** und **Hard Sync** mit der Nachbarstimme,
- einer **Tabelle** mit bis zu 16 Schritten: pro Schritt eine Welle (`...` = behalten) und eine Tonhöhe relativ zur Note (−48…+48 Halbtöne). Alle *Speed* Frames (1/50 s) kommt der nächste Schritt. Am Ende springt die Tabelle zum **Loop**-Schritt oder bleibt auf dem letzten stehen. So entstehen Kick (Rauschen, dann Dreieck mit fallender Tonhöhe), Snare (Dreieck/Rauschen im Wechsel) und Akkord-Arpeggios (0, 4, 7, 12 im Kreis).

**Instrument eingeben (ab 2.2.1):** Wie in den Trackern der Zeit gibt es ein **aktuelles Instrument**. Es steht in der Werkzeugleiste der TRACKER-Seite unter *INSTRUMENT* (`--` = keins, dann spielt das Preset) und wird aus einer Liste gewählt (Feld antippen, ab 2.10.1; vorher mit ◀ ▶). Wer auf der INSTR-Seite ein Instrument wählt, macht es damit auch zum aktuellen. Jede eingegebene Note (Note-Regler oder REC mit Pads/Keyboard) bekommt das aktuelle Instrument; `===` und `---` haben keins. **Antippen der pinken Ziffer** einer Zelle setzt das aktuelle Instrument in diese Zelle, ohne die Note zu ändern. **Großes Datenrad:** Nach dem Antippen einer Zelle (oder ihrer pinken Ziffer) dreht das Rad das Instrument dieser Zelle weiter (`.`, 1 … F). Die Seitentasten 00/10/20/30 stehen dafür jetzt senkrecht rechts neben der Tabelle (die gezeigte Seite leuchtet), mit ▲ darüber (vorige Seite) und ▼ darunter (nächste Seite, von 30 geht es zurück zu 00). Ein Druck auf das Datenrad öffnet auf TRACKER und INSTR kein großes Bearbeitungsfenster mehr (das ließ sich nur über Menu verlassen); das Rad dreht den Wert wie gewohnt.

Welle und *Pulse W* (Effekt 4) einer Zelle übersteuern das Instrument für diese Zelle, *Volume* (Effekt 5) gilt auch. Slide und Arpeggio (1–3) wirken auch mit Instrument, zusätzlich zur Tonhöhe aus der Tabelle.

**INSTR-Seite:** Links stehen die drei Blöcke ENVELOPE, FILTER, PULSE + MOD mit Werten in Hex und einer kleinen Kurve, in der Mitte die Tabelle (Cursor = Rahmen, der gerade spielende Schritt leuchtet, `LOOP` am Loop-Schritt), rechts die Regler *Step*, *Wave*, *Pitch*, *Loop*. Wird die Welle eines Schritts nach dem Ende gesetzt, füllt WaveChip64 die Lücke mit `...`; `---` beendet die Tabelle dort. Unten: ◀ ▶ und die Nummer wählen das Instrument (01–0F), *Speed* mit `+`, **6581 / 8580** schaltet den Chip (derselbe Schalter wie auf MASTER), **TEST** spielt C-4 eine halbe Sekunde mit dem Instrument, **COPY / PASTE** kopiert ein Instrument auf ein anderes, **INIT** setzt es auf einen einfachen Puls zurück.

**35 Instrumente (ab 2.5):** 1–9 und A–Z. Vorher waren es 15. Alte Projekte und Dateien laden unverändert; ältere WaveChip64-Versionen kennen G–Z nicht. SAVE schreibt G–Z nur in die Datei, wenn sie geändert wurden.

**Mitgelieferte Instrumente** (Startwerte jedes neuen Projekts, G–Z sind einfache Pulse; alle frei änderbar):

| Nr. | Instrument | Nr. | Instrument | Nr. | Instrument |
|---|---|---|---|---|---|
| 1 | Kick | 6 | Lead (Saw, LP) | B | Ring-Glocke |
| 2 | Snare | 7 | Dur-Arpeggio | C | Tom |
| 3 | Hi-Hat zu (HP) | 8 | Moll-Arpeggio | D | Crash |
| 4 | Hi-Hat offen | 9 | Flöte (Dreieck) | E | Sweep-Bass (Filter fällt) |
| 5 | Bass (Puls mit PWM) | A | Sync-Lead | F | Init (Puls) |

Die Instrumente werden mit dem Projekt gespeichert. **SAVE** schreibt sie zusammen mit dem Chip in die Pattern-Datei, **LOAD** übernimmt Instrumente und Chip, wenn die Datei welche enthält (alte Dateien lassen die Instrumente unverändert). Auf der TRACKER-Seite stellst du *Cell Instr* der angetippten Zelle mit dem Datenrad ein.

In der Datei sieht eine Zelle mit Instrument so aus: `C-3 1 PUL 4 30` (Note, Instrument, Welle, Effekt, Wert); das Instrument darf fehlen, dann gilt das alte Format. Dazu kommen die Zeilen

```
chip 6581
instrument 1  adsr 0 7 0 0  filter off 80 0 +0  pulse 80 +0  ring 0  sync 0  speed 1  loop 06  table NOI+20 TRI+00 TRI-05
```

Alle Angaben in Hex, Sweeps mit Vorzeichen; fehlende Teile bleiben auf den Werten eines Init-Instruments. Neue Vorlagen: **chip song instruments** (Lead, Arpeggios, Bass mit Kick und Snare, nur aus Instrumenten); **drums kit groove** nutzt jetzt die Instrumente 1–4, C und D und klingt mit jedem Preset gleich.

**Speichern:** Das Pattern wird im Projekt gespeichert, auch in Presets, die man auf der MPC speichert. Das Laden eines Werks-Presets setzt die Tracker-Regler zurück, das Pattern bleibt. Alte Projekte und Presets (bis 1.9.9) laden unverändert, der Tracker ist dort aus; mit ausgeschaltetem Tracker klingt 2.0 bitgleich wie 1.9.9.

## Drum Kit

Nur mit Rauschen geht das nicht: Rauschen liefert Hi-Hats, Becken und den "Knall". Den Körper von Kick, Snare und Toms machten die Musiker damals mit **Puls und Dreieck, deren Tonhöhe pro Frame schnell abstürzt**. Eine Snare wechselt zwischen Rausch-Burst und tonalem Puls. Genau so arbeiten die Tabellen hier.

| Taste | Drum | Aufbau |
|---|---|---|
| C | Kick | Rausch-Klick → Puls → Dreieck, Tonhöhe fällt |
| C# | Boom Kick | langer, tiefer Dreieck-Fall |
| D | Snare | Rauschen / Puls abwechselnd |
| D# | Clap | Rauschen mit Pausen-Frames |
| E | Hard Snare | kurz und hart |
| F / G / A | Low / Mid / High Tom | Rausch-Anschlag, dann fallendes Dreieck |
| F# | Closed Hat | sehr kurzes hohes Rauschen (stoppt die Open Hat) |
| G# | Pedal Hat | kurzes Rauschen |
| A# | Open Hat | längeres Rauschen |
| B | Crash | langes Rauschen |

Jede Oktave funktioniert gleich. Die MPC-Pads liegen standardmäßig auf der GM-Belegung, z. B. Pad-Note 36 = Kick und 42 = Closed Hat. **Drum Tune** verschiebt alle Tonhöhen, **Drum Decay** macht alle Drums kürzer oder länger. Filter, Chip-Charakter, Bit Crush und Width wirken weiter.

### Kit Type (ab 1.3)

Mit **Kit Type** wählst du einen Satz von Drum-Sounds. Die DRUMS-Seite zeigt die Belegung des gewählten Kits an. In allen Kits gilt: C = Kick, D = Snare, F# = Closed Hat, A# = Open Hat. Deine Patterns passen also zu jedem Kit.

- **Classic**: die Tabelle oben, der Klang von 1.0 bis 1.2 (Chip Drum Kit, Crushed Kit).
- **Full**: 24 Sounds über zwei Oktaven. Die untere Oktave (ab Note 36) ist ein komplettes Kit (Kick, Hard Kick, Snare, Clap, Rimshot, 3 Toms, 3 Hats, Crash). Die obere ist Percussion: Cowbell, Clave, Side Stick, Tambourine, Shaker, Low/High Conga, Bongo, Agogo, Woodblock, Triangle, Ride.
- **Electro**: im Stil von Drum-Machines. Langer Sub-Kick, Punch-Kick, E-Snare, Clap mit vier Schlägen, Rim Tick, lange Toms, Zap Tom, Cowbell, Zap Cymbal.
- **Arcade**: Spiel-Effekte als Drums. Boom, Bounce, Laser Snare, Hit, Jump, Coin, Tick, Power-up, Pew, Bonus, Shot, Game Over.
- **Gem** (ab 1.4): sehr kurze Drums im Stil später 80er-Spielmusik. C Kick, C# Low Kick, D Snare, D# Snap, E Low Snap, F Tom, F# Closed Hat, G Low Hat, G# Click (der Anschlag-Klick für Gem Bass 2), A Long Snare, A# Open Hat, B Crash.
- **Halfpipe** (ab 1.7): Drums einer Skate-Spiel-Musik von 1987 (PAL). C Kick und D Snare genau nach den Schritt-Tabellen des Stücks (Dreieck, Rauschen, Puls, Rauschen), dazu C# Low Kick, D# Short Snare, E High Kick, F/G/A Toms, F# Closed Hat, G# Pedal Hat, A# Open Hat, B Crash.
- **Rock** (ab 2.3): Drums einer Rock-Spielmusik von 1989 (PAL), Frame für Frame nachgemessen. Das Stück spielt Kick und Snare vor jedem Basston auf derselben Stimme: Rauschklick, Puls 50→48, bei der Snare noch ein Rauschschlag. C Kick, C# Boom Kick (der lange Kick aus dem Intro), D Snare, F/G/A Toms, F# Click Hat (der nackte Rauschklick), A# Open Hat, B Crash. Aus dem zweiten Stück desselben Spiels: D# Snare 2 (dunklerer Rauschschweif), E Kick 2 (Puls 52→43 mit Zischen), G# Noise Hat.
- **Racer** (ab 1.6.2): Rennspiel-Drums der späten 80er, nachgebaut nach den gesampelten 4-Bit-Drums solcher Stücke (das Preset „Racer Kit“ gibt ihnen mit Bit Crush und Decimate das Rauschen). C Kick, C# Kick −5, D Snare, D# Kick −3, E Kick −1, F Kick +4, F# Flatter-Hat (SID-Rauschen), G Tom, G# Tom −3, A Tom +4, A# Flatter-Wirbel, B Gitarren-Chug.
- **Game FX** (ab 1.3.4): Spielgeräusche, die keine Drums sind. C Alarm, C# Charge (Laser lädt), D Damage, D# Warp, E Boing, F Pickup, F# Blip, G Bomb Fall, G# UFO, A Teleport, A# Ricochet, B Level Up.
- **All** (ab 2.4.2): alle 120 Drum-Sounds, ein Kit pro Oktave. Ab Note 36 liegen die zwei Oktaven von Full (genau wie Kit Type Full), dann Electro, Arcade, Game FX, Gem, Racer und Halfpipe. Unter Note 36 liegen Classic (Noten 24–35), Rock (12–23) und noch einmal Halfpipe (0–11). Die DRUMS-Seite zeigt die Belegung des Kits, dessen Oktave du zuletzt gespielt hast. Das Preset **Full Kit** benutzt diesen Typ. Eine Pad-Bank hat 16 Pads, eine Oktave 12 Töne: Mit Pads verschieben sich die Kits deshalb über die Bänke, mit einer Tastatur passt es genau.

Die Tabellen stehen in `src/chip_drums.h`.

## Parameter

| # | Name | Bereich | Zweck |
|---|---|---|---|
| 0 | Volume | -40…+6 dB | Gesamtlautstärke |
| 1 | Waveform | 8 Wellenformen | Grundklang |
| 2 | Pulse Width | 1…99 % | Pulsbreite |
| 3 | PWM Depth | 0…100 % | LFO auf Pulsbreite |
| 4 | PWM Rate | 0.05…10 Hz | Tempo des PWM-LFO |
| 5 | Coarse | ±24 st | Transponieren |
| 6 | Fine | ±50 ct | Feinstimmung |
| 7 | Bend Range | 0…12 st | Pitch-Bend-Bereich |
| 8 | Mod Tune | -24…+36 st | Abstand Modulator ↔ Oszillator (Sync/Ring) |
| 9 | Ring Mod | On/Off | Ringmodulation (nur Dreieck) |
| 10 | Hard Sync | On/Off | Hard Sync |
| 11–14 | Attack / Decay / Sustain / Release | 0…15 | Chip-Hüllkurve (Anzeige in ms/s) |
| 15 | Cutoff | 30…12000 Hz | Filterfrequenz |
| 16 | Resonance | 0…100 % | Resonanz |
| 17 | Filter | Off/LP/BP/HP | Filtertyp |
| 18 | Chip | 6581/8580 | Filtercharakter |
| 19 | Flt Env | ±100 % | Hüllkurve → Cutoff (±5 Oktaven) |
| 20 | Key Track | 0…100 % | Tonhöhe → Cutoff |
| 21–23 | Vib Depth / Rate / Delay | 0…100 ct, 0.5…12 Hz, 0…1000 ms | Vibrato mit Einblendverzögerung |
| 24 | Voices | 3 Voice / Poly 8 | Stimmenmodus |
| 25 | Arp | Off/Up/Down/Up-Down/Random | Arpeggiator |
| 26 | Arp Speed | 1–4 Frames, 1/16, 1/32 | Schrittdauer |
| 27 | Arp Chord | Held/Minor/Major/Min7/Maj7/Octave/Power | gehaltene Tasten oder Akkord aus einer Taste |
| 28 | Arp Octaves | 1…3 | Oktavumfang |
| 29 | Bit Crush | 0…100 % | Bit-Reduktion |
| 30 | Decimate | 0…100 % | Sample-Rate-Reduktion |
| 31 | Width | 0…100 % | Stereo-Verteilung der Stimmen. Seit 2.4.10 sitzt ein einzelner Ton in der Mitte, weitere gehaltene Töne links und rechts davon (vorher lag der erste Ton ganz links); Tracker-Stimmen: links, Mitte, rechts |
| 32 | Velocity | 0…100 % | Anschlagdynamik |
| 33 | Drum Kit | On/Off | jede Taste = ein Chip-Drum |
| 34 | Drum Tune | ±12 st | Tonhöhe aller Drums |
| 35 | Drum Decay | -4…+4 | Länge aller Drums |
| 36–39 | Meter L / Meter R / Peak L / Peak R | 0…16 | nur Anzeige: VU-Meter der MASTER-Seite, vom Plugin selbst gesetzt (nicht automatisierbar) |
| 40 | Kit Type | Classic/Full/Electro/Arcade/Game FX/Gem/Racer/Halfpipe/Rock/All | Satz von Drum-Sounds (ab 1.3, Game FX ab 1.3.4, Gem ab 1.4, Racer ab 1.6.2, Halfpipe ab 1.7, Rock ab 2.3, All ab 2.4.2) |
| 41 | Glide | 0–1000 ms | Gleitzeit vom vorigen zum neuen Ton (ab 1.5) |
| 42 | Rhythm | Off/Straight/8ths/Offbeat/Gallop/3-3-2/Clave/Skip/Stutter/Broken/Random | 16-Schritt-Gate in 1/16, folgt dem MPC-Tempo; ohne laufenden Sequencer startet es mit der ersten Taste (ab 1.5) |
| 43 | Gate | 5–100 % | Länge jedes Rhythmus-Schritts (ab 1.5) |
| 44 | Swing | 0–75 % | verschiebt jeden zweiten 1/16-Schritt (ab 1.5) |
| 45 | Echo Time | 1/16, 1/8, 3/16, 1/4, 3/8, 1/8T, 1/4T | Echozeit zum Songtempo (ab 1.5) |
| 46 | Feedback | 0–90 % | Wiederholungen des Echos (ab 1.5) |
| 47 | Echo Mix | 0–100 % | Lautstärke des Echos, 0 = aus (ab 1.5) |
| 48 | Ping-Pong | 0–100 % | 100 % = das Echo springt zwischen links und rechts (ab 1.5) |
| 49 | Rhythm Step | 0–16 | nur Anzeige: laufender Schritt, schreibt das Plugin selbst (ab 1.5) |
| 50 | Env View D | 0–63 | nur Anzeige: welche Decay-Kurve das ADSR-Bild zeigt, schreibt das Plugin selbst (ab 1.6) |
| 51 | Env View R | 0–63 | nur Anzeige: welche Release-Kurve das ADSR-Bild zeigt, schreibt das Plugin selbst (ab 1.6) |
| 52 | Chip Char | 0–100 % | wie stark der Chip-Unterschied wirkt (ab 1.8; seit 1.9 nicht mehr auf der Oberfläche, nur noch in Presets gesetzt). 0 % = Klang wie bis 1.7 (nur der Filter-Unterschied). Seit 1.8.2 ändert der Regler den Klang, nicht die Lautstärke. Aufgedreht beim **6581**: kombinierte Wellenformen rau, kratzig und schnarrend; stark krummer, körniger DAC (hörbar auch beim Dreieck) und angezerrte, unsymmetrische Ausgangsstufe; tiefes „Plopp“ an Tonanfang und -ende; dumpfes Filter, das nie ganz schließt, wenig Resonanz, mehr Verzerrung. Beim **8580**: saubere Wellenformen (ohne Filter wie bei 0 %), kräftige, fast pfeifende Resonanz. Alte Projekte und Presets bleiben bei 0 %. |
| 53–56 | Drummer Body / L / R / Hits | – | nur Anzeige: Posen des animierten Schlagzeugers auf der DRUMS-Seite, schreibt das Plugin selbst (ab 1.9) |
| 57 | Logo Shine | – | nur Anzeige: Schimmer-Bild des NUXMAN-Logos auf der DRUMS-Seite, schreibt das Plugin selbst (ab 1.9.2) |
| 58 | Wave View | – | nur 1.9.3: Bild der Wellenform auf OSC; seit 1.9.4 ungenutzt (bleibt wegen der festen Reihenfolge) |
| 59–90 | Scope 1 … Scope 32 | – | nur Anzeige: Spalten 1–32 des Live-Oszilloskops auf OSC, schreibt das Plugin selbst (ab 1.9.4) |
| 91–122 | Scope 33 … Scope 64 | – | nur Anzeige: Spalten 33–64 des Live-Oszilloskops (ab 1.9.5) |
| 123–124 | Engine L, Engine R | – | nur Anzeige: Leuchten der Triebwerke im MASTER-Rahmen, folgt dem Pegel links/rechts (ab 1.9.6) |
| 125 | Tracker | Off / On (16 Raststufen) | Tracker spielt mit dem MPC-Transport (ab 2.0) |
| 126 | Track Rec | Off / On (16 Raststufen) | Pads/MIDI-Noten werden in die Zelle am Cursor geschrieben |
| 127 | Rows/Beat | 2, 3, 4, 6, 8 | Zeilen pro Viertel (Standard 4 = 1/16) |
| 128 | Edit Step | 0–8 | so viele Zeilen springt der Cursor nach einer Eingabe weiter (nur beim Eingeben, nicht beim Abspielen) |
| 129–130 | Edit Row, Edit Voice | 00–3F, 1–3 und Digi | Cursor-Position |
| 131–134 | Note, Cell Wave, Effect, Fx Value | – | Inhalt der Zelle am Cursor (Fx Value hex 00–FF) |
| 135–138 | Trk Cell, Trk Page, Trk Action, Trk Rows | – | Bedienung der Touch-Tabelle (Antippen, Seite, ===/CLR, Zeilennummern) |
| 139–330 | Trk N/W/H/L 1–48 | – | nur Anzeige: Bilder der 48 sichtbaren Zellen (Note, Welle+Effekt, zwei Wert-Ziffern) |
| 331 | Pat File | Liste der Pattern-Dateien | gewählte Datei, der Wert zeigt ihren Namen (ab 2.1) |
| 332 | File Action | – | LOAD / SAVE (Bedienung, springt zurück) |
| 333 | File Msg | – | nur Anzeige: Ergebnis von LOAD/SAVE (Rahmenfarbe) |
| 334 | File Step | – | Pfeile ◀ ▶ von 2.1.1/2.1.2 (seit 2.1.3 ungenutzt, bleibt wegen der festen Reihenfolge) |
| 335–340 | Tap NoteOff, Tap Clear, Tap Load, Tap Save, Tap Prev, Tap Next | 0 / 1 | Tasten ===, CLR, LOAD, SAVE, ◀, ▶: jeder Druck schaltet den Wert um, jede Änderung zählt als ein Druck (ab 2.1.3; vorher gingen Drücke verloren, weil die MPC das Zurücksetzen auf 0 nicht immer mitbekam) |
| 341 | Instrument | 1–9, A–Z | Instrument, das die INSTR-Seite bearbeitet (ab 2.2) |
| 342–345 | Ins Attack, Ins Decay, Ins Sustain, Ins Release | 0–F | Hüllkurve des Instruments (SID-Stufen) |
| 346–349 | Ins Filter, Ins Cutoff, Ins Reso, Ins Cut Swp | Off/LP/BP/HP, 00–FF, 0–F, −32…+31 | Filter des Instruments; Cut Swp ändert den Cutoff pro 1/50 s |
| 350–353 | Ins Width, Ins PW Swp, Ins Ring, Ins Sync | 00–FF, −32…+31, Aus/An, Aus/An | Pulsbreite (Sweep pendelt zwischen 08 und F7), Ring-Mod und Hard Sync mit der Nachbarstimme |
| 354–355 | Ins Speed, Table Loop | 1–4, 00–0F / Off | Frames pro Tabellenschritt; Schritt, zu dem die Tabelle am Ende springt |
| 356–358 | Step, Step Wave, Step Pitch | 00–0F, `---` `...` TRI … TSP, −48…+48 | Bearbeitung eines Tabellenschritts |
| 359–361 | Ins Env View, Ins Flt View, Ins PW View | – | nur Anzeige: Kurvenbilder |
| 362–393 | Ins W1–16, Ins P1–16 | – | nur Anzeige: die 16 Tabellenzeilen |
| 394–400 | Tap Ins Prev, Tap Ins Next, Tap Speed, Tap Test, Tap Copy, Tap Paste, Tap Init | 0 / 1 | Tasten der INSTR-Seite, Umschalt-Prinzip wie 335–340 |
| 401 | Cell Instr | `.`, 1–9, A–Z | Instrument der Cursor-Zelle im Tracker |
| 402–449 | Trk I1–48 | – | nur Anzeige: Instrument-Spalte der Tracker-Tabelle |
| 450 | Cur Instr | `--`, 1–9, A–Z | aktuelles Instrument: jede eingegebene Note bekommt es (ab 2.2.1) |
| 451–452 | Tap Cur Prev, Tap Cur Next | 0 / 1 | Pfeile ◀ ▶ neben INSTRUMENT (seit 2.10.1 ohne Taste, bleiben wegen der festen Reihenfolge) |
| 453–500 | Tap I1–48 | 0 / 1 | Antippen der pinken Ziffern der 48 sichtbaren Zellen |
| 501–502 | Tap Page Up, Tap Page Down | 0 / 1 | Pfeile ▲ ▼ der Seiten-Spalte |
| 503–550 | Tap C1–48 | 0 / 1 | Antippen der 48 sichtbaren Zellen (die Zelle bekommt dann das Datenrad für ihr Instrument) |
| 566 | Pattern | 01–40 | bearbeitetes und angezeigtes Pattern (ab 2.4, Song-Modus) |
| 567 | Song | Off, Pos 00–3F | Off = Pattern-Schleife; sonst Song-Modus an und Position in der Reihenfolge |
| 568 | Pos Pattern | End, 01–40 | Pattern an dieser Position; End beendet den Song dort |
| 569–574 | Tap Pat Prev/Next, Tap Song Prev/Next, Tap PosPat Prev/Next | 0 / 1 | Pfeile ◀ ▶ in der Titelleiste der TRACKER-Seite (ab 2.4.1) |
| 575–577 | Bars H, Bars T, Bars O | 0–9, 10 = leer | nur Anzeige: nötige Takte der Sequenz (Hunderter, Zehner, Einer) |
| 578 | Keymap View | 0–8 | nur Anzeige: welches Kit die DRUMS-Seite zeigt (bei Kit Type All das der zuletzt gespielten Oktave; ab 2.4.2) |
| 579–581 | Help, Tap Help, Help Topic | Off/On, 0/1, Intro / Topic 1–21 | Hilfe-Modus der TRACKER-Seite: an/aus (die Taste „?“ schaltet ihn selbst um), unbenutzt seit 2.4.5, die gezeigte Erklärung (ab 2.4.3) |
| 582–585 | Ins Library, Tap Lib Prev/Next/Load | 36 Namen, 0/1 | Instrumenten-Bibliothek in der Titelleiste der INSTR-Seite (ab 2.4.3) |
| 586–588 | Load Ask, Tap Load Yes, Tap Load No | Off/Ask/Yes, 0/1 | Nachfrage vor LOAD (ab 2.4.4; YES/NO setzen seit 2.4.5 Load Ask selbst, die beiden Tap-Parameter sind unbenutzt) |
| 589 | Play Row | – | unbenutzt seit 2.4.7 |
| 636–637 | Test Light, Ins Help Topic | 0–7, Intro / Topic 1–16 | Licht des TEST-Knopfs; Erklärung der INSTR-Hilfe (ab 2.6) |
| 638–641 | Lib Bank, User Sound, Tap Lib Save, Lib Msg | Preset/User, 0–127, 0/1, 0–5 | USER-Bank der Instrumente (ab 2.6) |
| 642–671 | Lib Char 1–30 | 0–101 | nur Anzeige: Buchstaben des Klangnamens (ab 2.6) |
| 672–673 | Tap Lib Del, Del Ask | 0/1, Off/Ask/Yes | Löschen in der USER-Bank mit Rückfrage (ab 2.6) |
| 681 | Bars Look | 0–4 | nur Anzeige: Rahmen von BARS, unbekannt / grün / gelb / rot / dunkelrot (ab 2.7.1) |
| 674 | Bpm Look | 0–4 | nur Anzeige: Rahmen des Song-Tempos, grau / grün / gelb / rot / dunkelrot beim Blinken (ab 2.7) |
| 675–680 | Bpm Char 1–6 | 0–12 | nur Anzeige: Ziffern des Song-Tempos (ab 2.7) |
| 682–761 | Digi N/I/F/H/L 1–16 | – | nur Anzeige: sichtbare Zellen der DIGI-Spalte (ab 2.8) |
| 762–793 | Tap D 1–16, Tap DI 1–16 | – | unsichtbare Tasten auf Digi-Zellen und -Nummern (ab 2.8) |
| 794 | Cur Digi | 1–9, A–Z | aktueller Digi-Klang (ab 2.8) |
| 795–804 | Digi Box, Digi Char 0–8 | – | nur Anzeige: oranges Feld mit Nummer und Name (ab 2.8) |
| 805 | Mixer | Off, On | Mixer statt EDIT CELL sichtbar (ab 2.8) |
| 806–809 | Vol Voice 1–3, Vol Digi | 0–100 % | Lautstärke der Tracker-Spalten, Vorgabe 100 % (ab 2.8) |
| 810–812 | Tap File Del, File Del Ask, File Own | 0/1, Off/Ask/Yes, No/Yes | DEL bei PATTERN FILE mit Rückfrage; File Own = die gewählte Datei ist eine eigene (ab 2.9) |
| 813–815 | Tap Undo, Undo Avail, Tap Rec | 0/1, No/Yes, 0/1 | UNDO-Taste (nimmt Tabellen-Änderungen zurück), Undo Avail = es gibt etwas zurückzunehmen (nur Anzeige), REC-Taste schaltet Track Rec um (ab 2.9) |
| 816–818 | Clear Ask, Clear Pat, Clear Used | Off/Ask/Pattern/Song, 0–63, 0–64 | Rückfrage nach zweimal CLR; die beiden Zahlen nur Anzeige (gezeigtes Pattern, belegte Patterns) (ab 2.9) |
| 606–635 | File Char 1–30 | 0–101 | nur Anzeige: Buchstaben des Dateinamens, zwei Zeilen zu 15 (ab 2.4.9; als MPC-Text konnte ein alter Name stehen bleiben) |
| 590–605 | Row Look 1–16 | 0–7 | nur Anzeige: Balken der spielenden Zeile (+4) und Cursor (1–3 = Stimme) je Tabellenzeile (ab 2.4.7) |
| 819–834 | Sid File, Sid Tune, Sid Length, Sid Rows, Sid Chip, Sid Speed, Sid Skip, Sid Note Off, Sid From, Sid To, Sid Loop, Sid Loop At, Sid Voice 1–3, Sid Digi | siehe Seite SID | Regler der Seite SID (ab 2.10), nicht Teil des Projekts |
| ab 835 | Sid ..., List ..., Tap ... | – | Tasten, Fragen und Anzeigen der Seite SID und der Listen (ab 2.10, PLAY und Felder ab 2.10.1; ab 2.11 ganz hinten *Swipe X/Y*, der Finger auf der Liste, und *Dir Del Ask*, die Frage vor dem Löschen eines Ordners; ab 2.13 *Midi ...* und *List Tag*, die Anzeigen für MIDI-Dateien. Bei einer MIDI-Datei stellen Sid Tune, Length, Chip, Speed, Skip und Note Off die Werte VOICES, LISTEN, CHORDS, GAPS, DRUMS und BENDS ein) |

**Q-Links auf der TRACKER-Seite (ab 2.1.1):** Antippen eines Bereichs legt die vier Q-Links auf seine Spalte (ab 2.9 liegen sie beim Öffnen der Seite auf den Reglern rechts): Werkzeugleiste links → Tracker, Track Rec, Rows/Beat, Edit Step (ab 2.9 in der Reihenfolge auf dem Bildschirm: Tracker, Rows/Beat, Track Rec, Edit Step); Spaltenkopf → die vier Lautstärken des Mixers (ab 2.8; vorher lagen hier Edit Row, Edit Voice, Edit Step und Cell Instr: Zeile und Stimme wählst du durch Tippen, das Instrument mit dem Datenrad, einem Tipp auf die Ziffer oder den Pfeilen, die Seite mit ihren Tasten); Dateifeld → Pat File, seit 2.4 dazu Pattern, Song, Pos Pattern; Regler rechts → Note, Cell Wave, Effect, Fx Value. In 2.1.0 ließen sich die ersten drei Bereiche nicht wieder anwählen.

**Q-Links auf der INSTR-Seite (ab 2.2):** Block ENVELOPE antippen → Attack, Decay, Sustain, Release; FILTER → Typ, Cutoff, Reso, Sweep; PULSE + MOD → Width, Sweep, Ring, Sync; Tabelle oder Regler rechts → Step, Step Wave, Step Pitch, Table Loop.

**Seiten auf der MPC:** MASTER · OSC · ENV+FLT · ARP+VIB · DRUMS · TRACKER (ab 2.0) · INSTR (ab 2.2). Die Q-Links sind in Vierergruppen als Spalten angeordnet. Waveform, Chip, Width und Decimate gibt es doppelt: auf ihrer eigenen Seite und auf MASTER. Dort stehen sie untereinander in der linken Spalte und liegen damit direkt auf den 4 Q-Links.

## Oberfläche

Eine eigene Pixel-Optik im Stil der 8-Bit-Heimcomputer: blauer Bildschirm mit hellblauem Rahmen, Drehregler mit dunkler Kappe, hellblauem Rand, weißem Zeiger und einem Ring aus 24 Segmenten in "Ladestreifen"-Farben (seit 1.3.5 mit feineren 2-px-Pixeln, damit sie besser lesbar sind), Fader als bunter Ladebalken, auf dem ein Neon-Strichmännchen mitläuft (seit 1.3.6; eigene Zeichnung im Stil einfacher Silhouetten-Figuren): runder Kopf, dicke Striche, dünner dunkler Rand, 8 Laufphasen mit großem Schritt und angewinkelten Armen. Das hintere Bein und der hintere Arm sind ein dunklerer Ton derselben Farbe. Jeder Fader hat seine eigene Farbe: Volume Pink, Attack Cyan, Decay Grün, Sustain Gelb, Release Orange. Der Fader ist dafür 56 statt 36 px hoch. Attack, Decay und Release haben nur die 16 SID-Stufen; dort macht das Männchen seit 1.3.7 pro Stufe einen ganzen Laufschritt (3 Phasen), statt mit einer halben Schrittfolge zu flackern. Die Namen der Regler stehen seit 1.3.5 als Wildstyle-Graffiti über den Reglern: schräge, hüpfende Buchstaben mit Farbverlauf von Pink nach Gelb, schwarzem Umriss und Farbtropfen. Weil die MPC Namen nur in ihrer eigenen Schrift zeichnen kann, sind sie fest in die Seitenbilder gemalt, und `art/patch_tui.py` entfernt die Namen in MPC-Schrift. Lange Namen werden schmaler, aber nicht kleiner. Die Werte darunter zeigt weiter die MPC an. Beim Schieben laufen das Männchen (rückwärts, wenn der Wert sinkt) und die Streifen im Fader. Die Spaltenüberschriften stehen seit 1.3.6 in schmalen Bubble-Buchstaben (wie das Logo, aber dünner) mit weißem Glanz und dunklem Rand, jede Spalte in einer eigenen Neonfarbe: Cyan, Pink, Gelb, Grün. Jede Seite hat ein großes Pixelbild: OSC einen Synthesizer, ENV+FLT ein Oszilloskop mit Hüllkurve, DRUMS eine MPC mit leuchtenden Pads (seit 1.9 die Schlagzeugerin, siehe unten). Seit 1.5 passen die Bilder zu den Neon-Schriften: das Oszilloskop als Neonröhren-Zeichnung (leuchtende Linien auf dunklem Grund; seit 1.6 zeichnet es die Hüllkurve live nach den Fadern Attack, Decay, Sustain und Release: vier übereinanderliegende Bildstreifen, Decay und Release in 8 Stufen), Synthesizer und MPC als Graffiti-Sticker (Neonfarben, dicker dunkler Rand, Glanzkante, Sprühwolke). ARP+VIB hat statt Keyboard und Noten seit 1.5 die Spalten GROOVE und CHIP ECHO mit der Schritt-Anzeige. Die Chip-Umschaltung ist mit **6581 / 8580** beschriftet, und die DRUMS-Seite zeigt die Tastenbelegung des gewählten Kits.

**Tiefe (ab 1.3.1):** Licht fällt von oben ein. Der Hintergrund wird in gerasterten Pixelstufen nach unten dunkler, unter den Überschriften läuft eine bunte Linie. Jede Q-Link-Spalte liegt in einer eingelassenen Wanne. Überschriften und Bilder werfen karierte Schatten. Zum Rand hin zerbröselt das Blau in graue Pixel.

Die Schalter haben ihre Beschriftung direkt in den Button-Grafiken, weil die MPC die Beschriftungen des Generators nicht anzeigt: Chip „6581“/„8580“, Voices „3 VOICE“/„POLY 8“ und Filter mit einer kleinen Pixel-Kurve, die zeigt, was durchkommt (OFF durchgestrichen, LOW = Tiefpass, BAND = Bandpass, HIGH = Hochpass). Ab 1.3.2 sitzen die grauen Randpixel (Rahmenblau und Hellgrau) nur noch in einem schmalen Streifen am Rahmen, außerhalb von Schrift und Reglern.

**MASTER-Seite (ab 1.3):** Ein rundes WaveChip64-Logo im Bubble-Graffiti-Stil (ab 1.3.3): WAVE oben, CHIP unten, eine große 64 darüber, grob gepixelt auf einer lila Sprühwolke. Daneben zwei VU-Meter (links/rechts, 16 Kästchen, -48…0 dB). Seit 1.6 steht das Logo mittig in der freien Fläche rechts der Reglerspalte, und die Meter laufen als gebogene Bögen wie eine Klammer um das Logo: ( Logo ). Eine Peak-Box bleibt 2 s am höchsten Wert stehen und fällt dann. Das Plugin schreibt die Meterwerte etwa 25-mal pro Sekunde in die Parameter 36–39. Die MPC zeichnet sie neu, wenn sie sich ändern.

Die Grafiken erzeugt `art/make_pixel_art.py` (reines Python, eigene Schrift und Grafik) nach `assets/`. Der Generator des SDK kennt keine Bild-Anzeigen. Deshalb fügt `art/patch_tui.py` die Meter und die umschaltbare Kit-Liste als Filmstreifen in ein eigenes `assets/TUI.json` ein. Reihenfolge nach Änderungen: `make_pixel_art.py` → `build.py` → `patch_tui.py` → `build.py`. Dateien dort mit den Namen der UI-Kit-Grafiken (`knob_uni.png`, `fader_h_uni.png`, `seg2_on.png` …) ersetzen beim Build die Kit-Optik in gleicher Größe. Die Namen der Regler und ihre Werte zeichnet die MPC selbst in ihrer Systemschrift, Pixelschriften erlaubt sie dafür nicht.

**DRUMS-Seite (ab 1.9, C64-Sprite seit 1.9.1):** Statt der Pixel-MPC sitzt rechts eine animierte Schlagzeugerin hinter ihrem Schlagzeug, gezeichnet wie ein C64-Multicolor-Sprite (breite Pixel, schwarze Umrisse): zerzauste rote Haare mit dunklem Ansatz, grünes Top, Nietengürtel. Das Schlagzeug hat Standtom links, Bassdrum vorne, Snare rechts, Crash-Becken links und Hi-Hat rechts auf Dreibein-Ständern. Bei jedem Pad-Schlag im Drum-Kit-Modus spielt sie eine kurze Bewegung (Ausholen, Schlag, Zurückfedern, je 1/25 s): Kick (Kopfnicken, die Haare schnellen hoch, die Bassdrum blitzt), Snare, Hi-Hat (schließt sich), Tom, Crash (Becken kippt) oder bei Effekt-Sounds „Yeah“ mit beiden Stöcken oben. Bei jedem Handschlag wippen die Haare mit. Welche Bewegung, entscheidet der Name des Sounds. Körper, linker Arm, rechter Arm und die vorderen Trommeln sind vier eigene Bildstreifen (Parameter 53–56; Drummer Body hat seit 1.9.1 10 statt 4 Bilder), daher kann sie Kick und Snare gleichzeitig spielen. Die Zeichnung steht in `art/drummer_c64.py`. Das Bild hat keine Funktion für den Klang.

**NUXMAN-Logo (ab 1.9.2):** Über der Schlagzeugerin steht das Herstellerlogo in fetten, leicht kursiven, ineinander geschobenen Graffiti-Buchstaben, grob gepixelt (3×3), mit Verlauf von Grau/Weiß unten über Gelb nach Rot oben, schwarzem Umriss und pinkem Neon-Schein. Etwa alle 4 Sekunden läuft ein Lichtstreifen von unten nach oben durch (12 Bilder, Parameter 57). Die Zeichnung steht in `art/logo_nuxman.py`.

**Live-Oszilloskop (ab 1.9.4):** Auf der OSC-Seite zeigt ein grüner Oszilloskop-Bildschirm das, was WaveChip64 gerade wirklich spielt: 64 Leuchtstriche (ab 1.9.5; 32 in 1.9.4) in 25 Höhenstufen, etwa 12-mal pro Sekunde (8-mal auf 32-Bit-MPCs; es ruht, solange der Tracker läuft), über zwei Schwingungen des tiefsten klingenden Tons. Die Abtastung startet immer an derselben Stelle der Schwingung, seit 1.9.5 direkt an der Phase des Oszillators gekoppelt (Trigger), darum steht ein gehaltener Ton ruhig; Filter, PWM, Sync, Ring-Mod und Akkorde sieht man als Bewegung. Die Höhe passt sich an wie die Auto-Einstellung eines Oszilloskops; erst beim deutlichen Ausklingen wird die Kurve kleiner. Bei Stille zeigt es eine flache Linie. Parameter 59–122, Zeichnung in `art/wave_scope.py`. (1.9.3 zeigte dort nur ein Bild der eingestellten Wellenform.) Logo und Schlagzeugerin auf DRUMS stehen seit 1.9.3 18 px weiter links, mittig zwischen Tastenliste und Rand.

**Rastschalter (ab 1.9.7):** Ring Mod, Hard Sync, Drum Kit, Chip, Voices, Filter und Arp Octaves haben 16 Raststufen, die ihre Werte wiederholen (Aus, An, Aus, An … bzw. Off, LP, BP, HP, Off …). Die MPC verteilt den ganzen Drehweg eines Q-Link auf die Stufen eines Parameters; so schaltet schon eine kleine Drehung (1/16) zum nächsten Wert, in beide Richtungen. Auf dem Bildschirm sind es Tastenreihen (OFF/ON, 6581/8580, 3 VOICE/POLY 8, Filterkurven, 1/2/3), die immer den aktuellen Wert zeigen; Antippen wählt direkt. Seit 2.5.2 benutzen Presets und Tasten weit auseinanderliegende Stufen (z. B. 6581 = erste, 8580 = letzte), weil die MPC den Wechsel zwischen Nachbarstufen beim Durchblättern von Presets nicht anzeigte. Gespeicherte Projekte und Presets behalten ihre Werte.

**Plattenhintergrund (ab 1.9.8):** OSC, ENV+FLT, ARP+VIB und DRUMS tragen eine sehr dezente Version der Metallplatten von der MASTER-Seite (ohne Rahmen): gerade Querfugen, einheitlich schräge Längsfugen, wenige Nieten. Nur die Hintergrundfarben werden leicht abgedunkelt oder aufgehellt; Bilder, Schrift und Bedienelemente bleiben unverändert.

**Läufer (ab 1.9.9):** Die Männchen auf den Fadern lehnen sich jetzt in Laufrichtung nach vorn (vorher kippte der Oberkörper nach hinten).

**MASTER-Rahmen (ab 1.9.6):** Logo und VU-Bögen liegen in einem Rahmen aus Metallträgern mit violetten Rohren auf blaugrauen, genieteten Metallplatten. In den Säulen links und rechts sitzen je zwei Triebwerke, deren grüne Kerne mit dem Pegel ihrer Seite aufleuchten (Parameter 123–124, Zeichnung in `art/master_frame.py`).

**SDK 1.2 / Version 2.3:** Größere Touch-Flächen nach den neuen SDK-Regeln (mindestens 48 px): die Tastenreihen der Rastschalter sind 54 statt 40 px hoch (ihre Graffiti-Namen sitzen dafür etwas höher), die Werkzeugleisten von TRACKER und INSTR 48 statt 40 px, die Seiten-Buttons 00–30 48 statt 46 px breit. Nur die 16 Tracker-Zeilen bleiben 28 px hoch, damit alle 16 Zeilen sichtbar bleiben (Zeile wählen ging bis 2.7 auch per Q-Link *Edit Row*). **Presets in Ordnern (2.3):** Alle 52 Sounds liegen zusätzlich als Preset-Dateien im Ordner `Presets/` des Plugins, in einer Ordner-Ebene (Nummer-Ordner-Name, wie ausgelieferte MPC-Plugins, ohne Gruppen): Leads (mit Init Pulse vorne), Bass, Arps & Chords, Pads & Keys, Plucks & Bells, FX, Kits, Gem Set, Racer Set, Halfpipe Set. Auf der Live III zeigt das Preset-Fenster im Plugin die Ordner; die Ansicht nach dem Tipp auf die Sounds-Kachel zeigte mit Gruppen nur den ersten Ordner. Auf der MPE-Seite öffnen Channels, Bend Range und die beiden Dest-Felder kein Auswahlfenster mehr (es war auf der MPC leer): Antippen legt die Q-Links darauf. **MPE auf der MPC (gemessen auf der Live III, MPC OS 3.11):** Die MPC schickt einem externen Plugin kein echtes MPE: alle Noten kommen auf Kanal 1, der Pad-Druck als polyphoner Aftertouch, eine Slide-Meldung (CC 74) gar nicht. Deshalb nimmt WaveChip64 bei eingeschaltetem MPE den polyphonen Aftertouch jeder Taste als *Press* dieser Note (Ziel und Tiefe von der MPE-Seite); bei ausgeschaltetem MPE bleibt er wie bisher ohne Wirkung. Slide wirkt nur mit einem echten MPE-Controller. Wird MPE eingeschaltet, schaltet WaveChip64 beide *Param Lock* mit ein (wie die MPE-Synths der MPC): beim Durchblättern von Presets und Programmen bleiben MPE und die Press-/Slide-Einstellungen erhalten. MPE aus schaltet die Locks wieder aus; von Hand lassen sie sich jederzeit lösen. Unten auf der MPE-Seite zeigt ein **Monitor**, was ankommt: Kanal der letzten Note (gelb 1 = normales MIDI, grün 2–16 = MPE-Kanal), Druck (Kanal-Druck oder polyphoner Aftertouch) und Slide (CC 74; „--“ = nichts empfangen). Dafür sind drei Anzeige-Parameter angehängt (MPE Mon Ch / Press / Slide). Im TRACKER legt ein Tipp auf ein Feld die Q-Links auf Note, Cell Wave, Effect und Fx Value. Sie entstehen beim Bauen aus `presets/presets.json`; jeder Eintrag übernimmt das gleichnamige eingebaute Programm (`"base": "program:..."`). Die alte Programmliste bleibt unverändert (Crushed Kit weiter Programm 30), alte Projekte laden wie bisher. Ein Preset ändert nur den Klang: WaveChip64 speichert Pattern und Instrumente nur, wenn sie vom Leerzustand abweichen, deshalb enthalten die Preset-Dateien kein Pattern und lassen das Tracker-Pattern beim Laden in Ruhe. Hinweis: „Lo-Fi Pad“ heißt als Datei „Lo Fi Pad“ (ein Bindestrich trennt im Dateinamen Ordner und Name); „Racer Bass“ hat dort PWM Rate 10 Hz, den Wert, den das eingebaute Programm wegen der Reglergrenze schon immer spielt. Ungetestet auf dem Gerät: ob die Standalone-MPC Gruppen und Ordner genau so anzeigt (laut SDK aus dem Quellcode der MPC-Software gelesen).

Neu ist die **MPE**-Seite: Aufbau vom SDK erzeugt, Grafiken in WaveChip64-Pixel-Optik aus `art/mpe_page.py` (ersetzen die `mpe_*.png` des SDK-Kits; `patch_tui.py` tauscht die drei Überschriften gegen gemalte Bubble-Schrift). Außerdem hat WaveChip64 jetzt eine **Kachel im Sounds-Modus** und ein **Track-Edit-Icon** (`browser_images/`): die Metallplatten der MASTER-Seite mit dem WAVE-64-CHIP-Logo in Originalpixeln, das Icon zeigt die „64“ mit dem weißen Pfeil. Sie entstehen mit `art/browser_tile.py` (braucht Pillow). Reihenfolge nach Änderungen jetzt: `make_pixel_art.py` → `build.py` → `patch_tui.py` → `browser_tile.py` → `build.py`.

## Presets

77 Programme, seit 2.4.2 nach Art sortiert. Seit 2.5.1 fehlen Rock Lead (zu ähnlich zu Halfpipe Lead), Sparkle Arp und Hero Arp; Gem Arp heißt jetzt Gem Chord und spielt pro Taste einen Maj7-Akkord, Gem Stab und Rock Stab heißen Gem Hit und Rock Hit (kurz angeschlagene Klänge, am besten als Akkord). Programmliste (Rad oben) und Preset-Ordner haben dieselbe Reihenfolge: Programm n ist Preset-Datei n. Sounds aus einem Set behalten den Set-Namen (Gem, Racer, Halfpipe, Rock); wer etwas im Stil eines Sets bauen will, nimmt z. B. „Racer Bass“ aus dem Ordner Bass und „Racer Kit“ aus Kits.

| # | Ordner | Presets |
|---|---|---|
| 1–19 | Leads | Init Pulse · Classic Lead · Sync Lead · Dream Lead · Temple Sync · Chip Flute · Sync Scream · 8580 Combo Lead · Gem Lead · Racer Lead · Racer Harmony · Halfpipe Lead · Rock Reso Lead · Rock Buzz · Jungle Lead · Ring Lead · Echo Lead · Wah Lead · Hero Sync Lead |
| 20–34 | Bass | Pulse Bass · Bouncy Bass · Shadow Bass · Clean 8580 Bass · Octave Bass · 6581 Reso Bass · Gem Bass · Gem Bass 2 · Racer Bass · Halfpipe Bass · Rock Bass · Rock Pulse Bass · March Bass · Reso Sweep Bass · Heavy Bass |
| 35–43 | Arps & Chords | Arp Chord · Bubble Arp · Power Arp · Chord goodness · Gem Chord · Racer Arp · Rock Arp · Star Arp · Power Chord |
| 44–50 | Pads & Keys | Chip Pad · Ninja Strings · Lo-Fi Pad · 8580 Tri Organ · Rock Keys · Nebula Pad · Fanfare Brass |
| 51–59 | Plucks, Hits & Guitars | Ring Bell · Coin Bell · Echo Bell · 6581 Grit Pluck · Halfpipe Pluck · Gem Hit · Rock Hit · Racer Guitar · Halfpipe Guitar (Guitars: Grundton, Quinte, Oktave zusammen spielen) |
| 60–64 | FX | Engine Drone · Laser Zap · Explosion · Gunfire · Warp Riser |
| 65–77 | Kits | Full Kit (alle Drums, Kit Type „All“) · Chip Drum Kit · Electro Kit · Arcade Kit · Crushed Kit · Game FX Kit · Gem Kit · Racer Kit · Halfpipe Kit · Rock Kit · Field Kit · Space Kit · Hero Kit |

Die Nummern sind die der MPC (ab 1). Bis 2.4.1 war die Programmliste in der Reihenfolge gewachsen, in der die Sounds dazukamen. Ein altes Projekt klingt trotzdem gleich, denn die MPC speichert die Einstellungen mit; nur die angezeigte Programmnummer zeigt jetzt auf einen anderen Namen.

Herkunft der Sets: **Gem** (1.4) aus einer späten 80er-Spielmusik, **Racer** (1.6) aus einer Rennspiel-Musik der späten 80er (ohne Filter), **Halfpipe** (1.7) aus einer Skate-Spiel-Lademusik von 1987, **Rock** (2.3) aus zwei Stücken einer Rock-Spielmusik von 1989. Alle wurden Instrument für Instrument nachgemessen. Die **Chip-Vorführung** (8580 Combo Lead, 8580 Tri Organ, 6581 Reso Bass, 6581 Grit Pluck) steht mit Chip Char 100 %: **Chip** zwischen 6581 und 8580 umschalten, dann hört man den Unterschied deutlich.

Das **Rock-Set** (ab 2.3) ist Instrument für Instrument aus einer Rock-Spielmusik von 1989 vermessen (PAL, 1/16 = 6 Frames, 125 BPM). Jeder Sound gehört auf eine eigene MPC-Spur:
- **Rock Bass**: dünner Puls, der beim Halten breiter wird, durch das 6581-Tiefpassfilter mit voller Resonanz. Das Filter schließt bei jeder Sechzehntel.
- **Rock Hit** (bis 2.5 Rock Stab): kurze Rechteck-Tupfer, die innerhalb einer Sechzehntel verklingen.
- **Rock Arp**: zwei oder drei Töne halten, alle 2 Frames ein neuer Ton, die Pulsbreite läuft weit auf und ab.
- **Rock Keys**: schmaler Puls, das Tiefpassfilter öffnet sich langsam, während der Ton auf ein Drittel ausklingt. Polyfon.
- **Rock Kit**: Kit Type „Rock“, durch das fast geschlossene, resonante Filter wie im Original. Im Stück steht vor jedem Basston eine Kick oder Snare, also gehört auf jeden Basston ein Kit-Schlag.

Aus dem zweiten Stück desselben Spiels (93,75 BPM, 1/16 = 8 Frames):
- **Rock Reso Lead**: gezupfter Puls, der fast ganz ausklingt. Die Pulsbreite wackelt dreimal pro Sekunde zwischen 44 und 62 %, das resonante Tiefpassfilter schließt beim Ausklingen.
- **Rock Buzz**: Im Original springt der Ton in jedem Frame zwischen Puls und einer Säge eine Oktave höher. Hier ist das ein Oktav-Arpeggio mit 1 Frame Tempo auf Saw+Pulse, ausklingend.
- **Rock Pulse Bass**: lange tiefe Töne, die Pulsbreite kriecht nach oben, durch das resonante Filter, ohne Sustain.
- Die schnellen Akkord-Anschläge dieses Stücks spielt **Rock Hit** als Akkord. Ein eigenes Preset klang fast gleich, deshalb gibt es keins.
- Die Drums liegen im Rock Kit auf D# (Snare 2), E (Kick 2) und G# (Noise Hat).

Bewusst abweichend vom Original:
- Rock Arp hat ein leichtes Filter, damit er sich von Racer Arp abhebt.
- Den Rauschklick und den Dreieck-Anschlag eine Oktave höher, mit dem Lead und Stab im Original beginnen, kann WaveChip64 nicht pro Note nachbilden. Dafür spielt man F# (Click Hat) des Rock Kit mit.

**Sounds im Stil von Spiel-Genres (2.3, seit 2.4.2 auch in der Programmliste).** Sie sind im Stil späterer 80er-Spielmusik gebaut, es sind keine Originalklänge nachgebaut. Seit 2.4.2 stehen sie in den Ordnern ihrer Art:
- **Run & Gun** (Dschungel-Shooter): Jungle Lead (Tri+Pulse mit schnellem Vibrato), Ring Lead (Ringmodulation, Quinte), March Bass (kurzer, dünner Marschbass), Echo Lead (Puls mit Ping-Pong-Echo 3/16), Gunfire (gefiltertes Rauschen, kurz) und Field Kit.
- **Space Shooter** (horizontale Weltraum-Shooter): Wah Lead (Säge durch resonantes Bandpass, öffnet pro Note), Reso Sweep Bass (Säge, Tiefpass mit voller Resonanz fällt langsam zu, mit Glide), Star Arp (Min7-Arp Up/Down mit langem Echo), Echo Bell (Ring-Glocke mit Ping-Pong-Echo), Nebula Pad (Tri+Saw durch Bandpass, langsamer Einsatz, langes Echo), Warp Riser (Rauschen durch Hochpass, langsamer Anstieg) und Space Kit (Electro-Kit mit Echo).
- **Action Hero** (große Action-Plattformer): Hero Sync Lead (Hard Sync, Glide, später Vibrato), Heavy Bass (Saw+Pulse durch das 6581-Filter, etwas Bit Crush), Power Chord (Powerchord-Arp mit Crush), Fanfare Brass (schmaler Puls durch Bandpass, Glide) und Hero Kit.

Ebenfalls in 2.3 wurden Classic Lead, Sync Scream, Bouncy Bass, Bubble Arp, Lo-Fi Pad und Racer Arp umgebaut, weil sie zu nah an einem anderen Sound lagen. Seit 2.4.2 klingen auch die gleichnamigen Programme so.

Das **Gem-Set** (ab 1.4) ist aus einer späten 80er-Jahre-Spielmusik nachgemessen und für das Zusammenspiel auf getrennten MPC-Spuren gedacht: Gem Lead (Puls durch das resonante 6581-Tiefpassfilter, das bei jeder Note aufgeht), Gem Bass (26 % Puls, gleiches Filter, schließt langsam), Gem Bass 2 (dünner 19 %-Puls ohne Filter; zusammen mit dem „Click“ auf G# des Gem Kit spielen), Gem Hit (bis 2.5 Gem Stab; kurze Akkord-Tupfer, Pulsbreite läuft herunter), Gem Chord (bis 2.5 Gem Arp; eine Taste spielt einen schnell gebrochenen Maj7-Akkord mit der Arp Speed „1/60 s“, der beim Halten in etwa 1,5 s ausklingt) und Gem Kit (Kit Type „Gem“; Kick, Hats, Snares und Click bleiben wie im Original voll laut und brechen dann hart ab).

In 1.3 sind Race Drums, Boom Drum Kit und Tight Kit entfallen, weil sie sich zu ähnlich waren. An ihre Stelle kamen die drei Kits mit eigenen Sounds. In 1.3.4 ersetzen Sparkle Arp den Maj7 Dream Arp, Engine Drone die Eastern Bell und Game FX Kit den Noise Drum. (Crushed Kit stand bis 2.4.1 fest auf Programm 30; seit 2.5.1 ist es Programm 69.)

**Engine Drone** ist ein dreckiger Motor-Bass: Saw+Pulse zwei Oktaven tief, verstimmter Hard Sync für das Knurren, schnelles Vibrato als Motorflattern, resonanter 6581-Filter und Bit Crush. Höhere Tasten bedeuten mehr Drehzahl, mit dem Pitch-Bend (12 Halbtöne) heult der Motor auf.

Alle Leads liegen in derselben Oktave, alle Bässe eine Oktave darunter. Sync Scream ist seit 1.3.3 eine Oktave tiefer gestimmt, weil der helle Sync-Oberton ihn höher klingen ließ.

## Tipps

- **Typischer Arp-Sound**: Preset *Arp Chord*, eine Taste halten. Mit *Arp Chord* = Held spielst du deine eigenen Akkorde.
- **Sync-Lead**: Waveform Saw, Hard Sync an, *Mod Tune* langsam drehen (gut auf einem Q-Link).
- **Chip-Groove**: einen Akkord halten, *Rhythm* = Gallop, *Gate* 60 %, dazu *Echo Mix* 30 % mit *Echo Time* 3/16 und *Ping-Pong*. Mit kurzem Release wird der Rhythmus härter.
- **Drums**: Noise mit kurzem Decay und Sustain 0. Für Kicks Pulse oder Triangle mit kurzem Decay, Coarse tief.

## Grenzen (ehrlich)

- Das ist **keine zyklengenaue Chip-Emulation**. Die Oszillatoren laufen mit der Sample-Rate der MPC und nicht mit ~1 MHz. Bei hohen Tönen gibt es deshalb Aliasing. Das gehört zum Lo-Fi-Charakter, ist aber nicht "korrekt".
- Kombinierte Wellenformen werden als einfaches UND angenähert. Der echte Chip klingt hier teils anders und auch von Exemplar zu Exemplar verschieden.
- Der Filter ist ein moderner State-Variable-Filter mit Chip-"Färbung", kein Schaltungsmodell. Jede Stimme hat einen eigenen Filter; der Chip hatte nur einen gemeinsamen.
- Nicht nachgebildet: der bekannte ADSR-Bug, Lautstärke-Register-Samples ("Digis") und Hard-Restart.

- Instrumente: ein Filter pro Stimme (wie überall in WaveChip64), Ring und Sync mit festem Abstand (`ring 1`, `sync 1`, Abstand über *Mod Tune*) oder mit der Nachbarstimme (`ring 2`, `sync 2`, ab 2.10.2, so schreibt es der SID-Konverter; ältere Versionen lesen die 2 als Aus); die Tabelle läuft im festen 50-Hz-Takt, nicht im Tempo. Kein Hard-Restart, keine Vibrato-Spalte (Tonhöhen-Schritte in der Tabelle gehen). Instrumente gelten nur für den Tracker, live gespielte Noten nutzen weiter das Preset.
- Tracker: 64 Patterns (ab 2.5) und 64 Song-Positionen. Die Loop-Position lässt sich nur in der Song-Datei setzen, nicht am Gerät; Patterns kopieren oder einfügen geht am Gerät nicht. Pattern-Dateien nur im eigenen Textformat (keine MIDI- oder Modul-Dateien); umbenennen geht nur am PC. Die Tabelle wird 25-mal pro Sekunde geprüft. Seit 2.4.6 gehen Änderungen der Anzeige nur noch in kleinen Portionen an die MPC (bei laufendem Song rund 140 statt 1800 pro Sekunde, höchstens 8 statt 138 pro Audio-Block), weil die vielen Meldungen auf der One+ Knackser verursachen konnten. Dafür ruht das Oszilloskop auf OSC, solange der Tracker läuft, und wird sonst etwa 12-mal pro Sekunde gezeichnet (32-Bit-Geräte: 8-mal).

## CPU

Ganzzahlige Oszillatoren, ein Filter pro Stimme, Steuerwerte alle 16 Samples. Auf dem Desktop liegt die Last unter 0,3 % pro Block. Auf der MPC sind ein paar Prozent eines Kerns bei 8 klingenden Stimmen zu erwarten. Der laufende Tracker kostet etwa so viel wie drei gehaltene Tasten; Instrumente kosten dabei nicht mehr (die Tabelle rechnet 50-mal pro Sekunde ein paar Ganzzahlen).

## Lizenz

MIT. Der gesamte DSP-Code ist eigener Code. Der Zustandsvariablen-Filter stammt aus dem SDK (`framework/dsp/svf.h`, MIT).

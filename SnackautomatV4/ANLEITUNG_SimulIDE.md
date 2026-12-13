# Snackautomat V4 – SPI-Test in SimulIDE

## Ordnerstruktur (neu)

```
SnackautomatV4/
├─ SnackautomatV4_SPI.atsln   <- diese Solution in Microchip Studio öffnen
├─ Snackautomat_V4.sim1       <- diese Schaltung in SimulIDE öffnen
├─ Master/  master.c, Master.cproj
└─ Slave/   slave.c, lcd_lib_de.h (Kevs Version mit 2 Displays), Slave.cproj
```

Warum zwei Projekte? Das alte `SnackautomatV4.cproj` kompiliert `master.c` **und** `slave.c`
zusammen → zwei `main()` → Linker-Fehler. Master und Slave sind zwei verschiedene µC,
also braucht jeder sein eigenes Projekt und seine eigene .hex-Datei.
Die alten Dateien `master.c`, `slave.c`, `SnackautomatV4.cproj/.atsln` im V4-Ordner werden
nicht mehr benutzt und können gelöscht werden.

## Bauen und starten

1. `SnackautomatV4_SPI.atsln` öffnen → **Build → Build Solution** (F7), Konfiguration *Debug*.
   Ergebnis: `Master/Debug/Master.hex` und `Slave/Debug/Slave.hex`.
2. `Snackautomat_V4.sim1` in SimulIDE öffnen. Die beiden ATmega88 haben die .hex-Pfade schon
   eingetragen (relativ zur .sim1-Datei). Falls nicht: Rechtsklick auf den µC → *Load firmware*.
3. Simulation starten. Erwartet:
   - LCD1 kurz „Snackautomat V4 / warte auf SPI…“, nach 0,5 s die erste SPI-Nachricht → Hauptmenü.
   - Taste **1–5** → Name + Preis, LCD2 zeigt „# = bestaetigen / * = abbrechen“.
   - **#** → Geldeinwurf: jeder Münztaster erhöht „Bezahlt“, „Fehlt“ zählt runter.
   - Genug Geld → Rückgeld 2 s → Ausgabe (LCD2: Reihe/Fach) 2 s → Hauptmenü.
   - **\*** oder 30 s ohne genug Geld → „Abgebrochen“ → Hauptmenü.

## Verdrahtung (ist in der .sim1 schon so)

| Signal | Master (mega88 „master“) | Slave (mega88 „slave“) |
|---|---|---|
| SS   | PB2 (Ausgang) | PB2 (Eingang) |
| MOSI | PB3 (Ausgang) | PB3 (Eingang) |
| MISO | PB4 (Eingang) | PB4 (Ausgang) |
| SCK  | PB5 (Ausgang) | PB5 (Eingang) |

Die vier Leitungen laufen über Tunnel gleichen Namens (SS/MOSI/MISO/SCK); der Logikanalysator
hängt ebenfalls an diesen Tunneln → dort sieht man jede Nachricht als Bytefolge.

**Master**
- Tastenfeld 4×3: Zeilen PD4–PD7 (Ausgänge), Spalten PD1–PD3 (Eingänge mit Pull-up).
- Münztaster: PC0 = 10 ct, PC1 = 20 ct, PC2 = 50 ct, PC3 = 1 €, PC4 = 2 €,
  je Taster + 100 Ω nach GND (interner Pull-up, gedrückt = LOW).
  In der Schaltung: unterster Taster = 10 ct, oberster = 2 €.

**Slave**
- LCD-Daten D4–D7 → PC0–PC3 (beide LCDs parallel), RS → PD4 (beide), RW → GND.
- LCD1 Enable → PD7 (Tunnel „En_1“), LCD2 Enable → PD1 (Tunnel „En_2“).

## SPI-Protokoll

Text-Nachricht, erstes Zeichen = Befehl, danach optional eine Zahl, Ende = `'\0'`.

| Nachricht | Bedeutung | Mode im Master |
|---|---|---|
| `I` | Hauptmenü | 0 Idle |
| `P3` | Produkt 3 gewählt | 1 Auswahl |
| `E3` | Produkt 3 ausverkauft | 1 Auswahl |
| `G50` | 50 ct eingeworfen | 2 Geld |
| `R20` | 20 ct Rückgeld | 3 Rückgeld |
| `A3` | Produkt 3 wird ausgegeben | 4 Ausgabe |
| `X` | Abbruch / Zeit abgelaufen | → 0 |

Master: `SPI_sendCommand('G', guthabenCent)` → baut „G50“ und schickt es mit SS LOW.
Slave: SPI-Interrupt sammelt Bytes bis `'\0'`, `main()` kopiert den Puffer und ruft
`befehlAusfuehren(cmd, wert)` auf.

## Was im Code geändert wurde

**master.c**
- `takt10ms`, `takt100ms`, `timertick` sind jetzt `volatile` (ohne das kann der Compiler mit -Os
  die Abfrage in der Hauptschleife wegoptimieren → Programm reagiert nie).
- Neue Funktion `SPI_sendCommand()`; jeder Mode-Wechsel schickt eine Nachricht.
- `CashReadInput()` gibt `true` zurück, wenn eine neue Münze kam → nur dann wird gesendet.
- Mode 3 (Rückgeld) und 4 (Ausgabe) zeigen jetzt je 2 s an und gehen dann weiter
  (Greedy-Rückgeld und Motor sind noch Platzhalter).
- `NumpadSelection()`: Index-Fehler behoben (`ProductStock[product - 1]`).
- Kleine Pause (20 µs) zwischen den SPI-Bytes, damit die Slave-ISR sicher mitkommt.

**slave.c**
- Kompilierte vorher nicht: fehlendes `stdio.h`, Tippfehler `ProdutPos`, `lcd_lib_de.h` fehlte im
  Ordner, `readInput()` wartete auf eine zweite Nachricht, die nie kam (und hatte kein `return`).
- Jetzt: ein Befehl pro Nachricht, Zahl direkt dahinter (`atoi(&text[1])`).
- `lcdZeile()` schreibt immer volle 16 Zeichen → kein `lcd_clearDisplay()` nötig, kein Flackern.
- Displays werden **vor** `sei()`/SPI-Init initialisiert (`lcd_init` sperrt kurz die Interrupts).

## Hinweis

Die Produkttabelle (Namen, Preise, Positionen) steht im Master **und** im Slave. Wenn ihr einen
Preis ändert, beide Dateien anpassen.

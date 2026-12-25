# Durchspiel-Test (Port-Werkzeug)

Ein Skript spielt das Spiel über benannte Klickbereiche durch und prüft Szenen, Gegenstände
und Flags. Kein Original-Code; die Eingaben gehen aber denselben Weg wie echte Nachrichten
(`GameContext::pumpMessage` → Mausbewegung/`CSzene_OnClick`/Taste), damit auch Wartestellen,
die Nachrichten zählen (SCRIPTING.md), wie beim Spielen reagieren.

Code: `src/game/walkthrough.*`, Schalter in `src/app/main.cpp`; Skripte `tests/walkthrough/`.

## Aufruf
```
tools/walkthrough.sh RentAHero "<…>/Rent-A-Hero/Common"          # alle Kapitel
./build/rentahero --cd RentAHero --common <Common> --play --skip-intro --no-auto-load \
  --save-dir <tmp> --hidden --virtual-clock 20 --walkthrough <skript>
```
Rückgabe 0 = Skript fertig, 3 = Fehler (Meldung mit Zeilennummer auf stderr).

## Vorgespulte Uhr `--virtual-clock <ms>`
`timeGetTime()` liefert eine Spielzeit, die je Game_Idle um `ms` weiterläuft; es wird nicht
gewartet. Der Mischer wird im Gleichschritt aufgerufen (22050 Hz, ohne Audiogerät), Sprache und
Musik enden also zur richtigen Spielzeit. Mit `--hidden` wird das Bild nicht an die Grafikkarte übergeben
(bremst sonst parallele Läufe); `shot`, `--dump` und `--shot` funktionieren weiter. Ein ganzes Kapitel läuft so in Sekundenbruchteilen.
Unterschied zum echten Spiel: feste Bildzeit statt ungebremster Schleife (TIMING.md) – die
Takt-Stufen sehen also immer dasselbe Raster.

## Befehle
| Befehl | Wirkung |
|---|---|
| `wait [ruhig-ms] [max-ms]` | bis das Spiel `ruhig-ms` lang ununterbrochen bereit ist (Vorgabe 1500, max. 300000) |
| `sleep <ms>` | Spielzeit vergehen lassen |
| `click <Bereich>` | Maus auf einen Punkt, an dem `CSzene_HitTest` genau diesen Bereich liefert, dann Klick |
| `move <Bereich>` | nur Mausbewegung (Text/Zeiger) |
| `clickxy <x> <y>` | Klick an Bildschirmkoordinaten |
| `item <ID>` | Gegenstand in der Leiste anklicken (blättert wie der Spieler am Rand) |
| `key <VK>` | Taste (`WM_KEYDOWN`) |
| `expect scene <Loc> <Szene>` / `item <ID>` / `noitem <ID>` / `flag <Offset> <Wert>` / `area <Bereich>` | Prüfung, sonst Abbruch |
| `shot <datei.ppm>` | Bildschirm speichern |
| `expect said <Satz…>` | alle genannten Sätze wurden seit der letzten Eingabe gestartet (Schlüssel der GER-Datei; Alternativen mit `\|`, `?` = ein beliebiges Zeichen) |
| `look <Bereich> <Satz…>` | Kurzform: `click`, `wait`, `expect said` |
| `skipping on\|off` | Sprache und Sequenzen wegklicken (siehe unten) |
| `areas` | anklickbare Bereiche und Gegenstände ausgeben (zum Erkunden) |
| `save [Name]` / `load [Name]` | über den Spielstand-Auftrag wie das Spielmenü (`g_SaveRequest` 2/1, Datei `Walk_<Name>.rah` im Spielstandordner); `load` vergleicht danach Szene, Gegenstände (als Menge) und Flags ab `0x3E80` mit dem Stand beim Speichern. Szene/Gegenstände abweichend → Fehler, Flags → nur Meldung. Ohne aktiven Helden wird übersprungen (Original sperrt dort das Speichern) |
| `note <Text>` | nur Ausgabe |
| `end` | letzter Befehl: das Spiel muss sich nun selbst beenden (Abspann); jedes andere vorzeitige Ende ist ein Fehler |

Bereichsnamen sind die Namen aus SZN bzw. Dateinamen der Ebenen (AREAS.md), wie in
`docs/locations/locNN.md`. Ein Bereich muss aktiv und an mindestens einem Punkt treffbar sein.

## Speichern und Laden (`--save-load`)
`tools/walkthrough.sh --save-load …` fügt nach jedem Kapitel `save`/`load` ein und spielt mit dem
geladenen Stand weiter. Stand 2026-11-22: ganzes Spiel fehlerfrei. Ergebnisse:
- In Loc29/S33 (nach Kapitel 16) und Loc25/S105 (nach Kapitel 33) ist Speichern gesperrt (kein
  aktiver Held) – wie im Original.
- Einzige Flag-Änderung durch das Laden: `S[0x3ED0]` (Bürobesuche) +1 nach Kapitel 3. Original:
  der Schauplatzstart `0x0040C010` zählt bei jedem Start hoch, also auch nach dem Laden.
- Gefunden und behoben: ein mit `--save-dir` angegebener, noch nicht vorhandener Ordner wurde nicht
  angelegt; Speichern schlug still fehl (jetzt `create_directories` wie beim Standardordner).

## Nebenwege (`--side`)
`tools/walkthrough.sh --side RentAHero <Common> [skript…]` prüft jedes Skript aus
`tests/walkthrough/side/` einzeln: Die Kopfzeile `# nach: NN_name` nennt das Hauptkapitel, bis zu dem
vorher gespielt wird; dann folgt der Nebenweg. Rückgabe 3, wenn einer fehlschlägt.

| Skript | nach | geprüft |
|---|---|---|
| `intro_ansehen.txt` | intro | Intro ohne Eingabe – Loc40/S114, Gleiter (Loc35), Teil 2, Drachenhöhle (Loc37, der Held geht nach zwei Aufforderungen selbst hinein), Loc40/S116, dann erster Tag im Büro |
| `intro_spielen.txt` | intro | Intro mit Eingaben – Teil 1 wegklicken, Blaster in Loc35 benutzen, Gleiter und Höhle in Loc37 |
| `klick_am_rand.txt` | 01 | Klick auf den Bildrand (oberste Zeile, linke Spalte) hält das Spiel nicht an |
| `buero_kommentare.txt` | start | alle Kommentare im Büro (Loc04/S6), am Schreibtisch und stehend; Smashville 1/7, 1/1007, 1/9 |
| `buero_ramil.txt` | 02 | Tür, Zeitung und Fass, während Ramil im Büro sitzt (Loc04, Ansicht BgRamTalk) |
| `kanalwesen_ohne_sack.txt` | 02 | Kanalwesen, bevor der Sack abgelegt ist (0x3E9C = 0): Stufe 1 → 2, danach nur Kommentar; der Kanal bleibt versperrt |
| `loui_ohne_ramil.txt` | 02 | zuerst zum Fremden in die Kneipe, ohne Ramil im Büro zu treffen (0x3E84 = 1) – Louis springt in Stufe 8 direkt zum Gang (Original: Durchfall 8 → 9) |
| `endavin_ohne_teile.txt` | 04 | Busch vor Endavin (Loc28/S31) ohne Teile der Verkleidung: drei Stufen (0x40E8) |
| `kloster_laden_korrektur.txt` | 04 | Laden beim ersten und zweiten Klosterbesuch mit `--fix-monastery-load` |
| `kloster_ohne_ring.txt` | 04 | Kloster (Loc06) vor dem Ring (0x3E8C = 0) |
| `kneipe_gespraeche.txt` | 04 | Loc03/Loc02 abseits der Hauptlinie – Wachen zur Rede stellen (Säbelfrau, 0x3ECC), Gäste, Sancho solange der Fremde da ist (0x3EAC), Sanchos Ohr (0x3EB0), Brust und Bier des Fremden |
| `kneipe_nach_angriff.txt` | 05 | nach dem Piratenangriff – die Gäste erzählen in zwei Stufen (0x3EA4 1 → 3), danach nur Zufallssätze; Sancho bekommt Gegenstand 13 zurück |
| `gegenstand13_im_kanal.txt` | 06 | Gegenstand 13 nach dem Vertreiben des Kanalwesens: in 1/7 nur Beschreibung, in 1/46 Kommentar |
| `loui_nach_angriff.txt` | 06 | Louis nach dem Piratenangriff (0x3EC8): Stufen 4…9, Gang durchs Büro (0x3EE4), Zufallssätze |
| `kanal_alle_raeume.txt` | 07 | alle Räume des Kanals (Loc07 47…56) in beide Richtungen, Kurbel ohne Seil, Gitter rütteln, der Pirat schaut in 51 herein (0x3F08) |
| `wald_kommentare.txt` | 07 | Kommentare und Wege im Pilzwald (Loc10); das Mädchen in fünf Stufen, danach klaut Rodrigo vergeblich das Springseil |
| `drache_versperrt.txt` | 09 | ohne das Tagesgespräch lässt der Drache Rodrigo nicht nach 59 (Loc16, Ereignis 2) |
| `schlucht.txt` | 09 | Schlucht 15/57, solange der Pirat noch nicht weg ist: hineinschauen |
| `lichtung_schaedel.txt` | 10 | Kommentare an der Lichtung 17/59, am Schädel 17/60 und im Schädel 18/61; Pilz (8) am Gehirn |
| `gegenstand_falsch.txt` | 12 | Gegenstände an der falschen Stelle – nur Beschreibung (CGame_DescribeItem), nichts ändert sich |
| `gehirn_rauch.txt` | 12 | nach der Säure noch einmal durchs Ohr hinaus (wartet auf den Rauch), dann zurück zum Kiefer |
| `nach_dem_piraten.txt` | 13 | Schädel und Lichtung, nachdem die Aasfresser den Piraten geholt haben; der Drache lässt nicht mehr nach 59 |
| `endavin_unvollstaendig.txt` | 14 | Busch vor Endavin mit unvollständiger Verkleidung (1, 3, 4 ohne 14); jedes Teil kommentiert, keine Verkleidung |
| `gleiter_schlucht.txt` | 14 | mit dem Gleiter direkt in die Schlucht (Karte 31/113 → 15/57), von dort in den Kanal: das Gitter ist wieder unten |
| `ring_verpasst.txt` | 14 | beim Ring-Gespräch zu lange gewartet: Ranama dreht sich wieder um (Loc06, Ereignis 20); zweiter Versuch; danach kein Kloster mehr |
| `endavin_verkleidet.txt` | 15 | Verkleidung an- und ausziehen, als Pirat vor dem Tor, Gasse 28/32 und Kneipe 29/33 mit allen Kommentaren, zurück in den Busch |
| `kerker.txt` | 16 | Kerker 30/34: Kommentare und erste Gesprächsreihe mit Jasper vor dem Blick durchs Fenster; Gespräch in 28/35 bis zum Ende |
| `jasmin_wege.txt` | 17 | mit Jasmin im Wald: jeder falsche Weg aus 10/37 und 10/38 wird abgelehnt, auch der Rückweg aus 19/68; Zwergentor 19/69 vor dem Gespräch |
| `bibliothek.txt` | 18 | Bibliothek 20/70: vorzeitig gehen (Tharain ruft zurück), nach Gesprächsende zurück durchs Tor; Jasmin an der Kette nach dem Laden |
| `bergwerk_kommentare.txt` | 19 | Bergwerk (Loc21): alle Wände, alle Wege 71…80, Hebel ohne Wirkung, Werkzeug an der falschen Stelle, heißer Leuchtstein |
| `bohrer_weiche.txt` | 20 | Bohrer mit falsch gestellter Weiche: fährt aus 73 und 79 los und kommt zurück; aus 76 zurück nach 73; Bohren nach dem Ende |
| `baum_stroh.txt` | 21 | Jasmin auf dem Baum (10/40): Rufe, Stroh hinlegen und wieder nehmen, Gegenstände zu früh, jede Stufe gespeichert und geladen |
| `kristalle_falsch.txt` | 22 | Kristallrätsel (22/1081): falsche Reihenfolge bleibt ungelöst, Kristalle wieder herausnehmen, mit eingesetzten Kristallen hinaus und zurück |
| `cynthia_haus.txt` | 23 | Cynthias Haus (14/90): alle Kommentare, Blumen, Kamin, Klappbett (0x3F8C 1 → 3), Rückkehr vom Brunnen |
| `nacht_waldweg.txt` | 24 | nachts nach Westen: Waldweg 19/101 statt 19/68, kein Durchkommen nach Esragoth; Kanal bei Nacht verschlossen |
| `insel_kommentare.txt` | 27 | Insel (26/93), Hütte (27/95) und Geheimraum (27/96): alle Kommentare, vorzeitig gehen, Megophias' Auge |
| `brunnen_nach_flug.txt` | 29 | Brunnen nach dem ersten Flug (Stufe 4) |
| `hafen_kommentare.txt` | 29 | Hafen (Loc08) mit allen Kommentaren, Sabrina in jeder Stufe, Boot ohne Fahne |
| `schiff_kommentare.txt` | 31 | Piratenschiff (Loc23/Loc24): Kiste hin und her, Tür rütteln, Kajüte mit allen Kommentaren, Treppe ohne Helm; nach der Flucht im Hafen |
| `helm_kommentare.txt` | 32 | Geheimraum mit falschem Gegenstand; nach dem Ablegen des Helms gibt es kein Zurück |
| `endkampf_falscher_helfer.txt` | 33 | falscher Helfer im Endkampf (Jasmin = Nummer 0) setzt die Reihenfolge auf 1 zurück (Loc25 attack: 0x4090 = 1), danach geht es mit der richtigen Reihenfolge trotzdem zu Ende |

Stand 2026-12-25: alle 41 fehlerfrei; sie laufen parallel (`RAH_JOBS`, höchstens 12 von selbst).
`RAH_LOG_DIR=<Ordner>` behält die vollständigen Ausgaben, `RAH_BIN` wählt ein anderes Programm.
Kopfzeile `# nach: intro` = neues Spiel mit Intro, `# nach: start` = ohne Intro, beide ohne Kapitel davor.

Beobachtung: Laden im Kloster 6/26 beim ersten Besuch macht daraus den zweiten (`S[0x3EE8]` 1 → 2).
Das Original zählt im Konstruktor `0x0040E730` ohne Bedingung hoch, verhält sich also genauso. Mit `--fix-monastery-load` bleibt es der erste (Nebenweg
`kloster_laden_korrektur.txt`; Schalter nennt die Kopfzeile `# schalter: …`).

## Ungeduldiger Spieler (`--skip`)
`tools/walkthrough.sh --skip RentAHero <Common>` spielt das ganze Spiel und klickt alle 300 ms, solange
der Klick nur Sprache oder eine Sequenz beendet (globales Klick-Ereignis `0x00481EE8` aktiv, Klicks
erlaubt). Im Skript: `skipping on|off`. Stand 2026-12-25: fehlerfrei bis zum Abspann.

## Abdeckung messen
Mit einem Build mit `-DCMAKE_CXX_FLAGS="--coverage -O1 -fprofile-update=atomic"` (über `RAH_BIN`) und
`gcov`: Hauptweg und die ersten 3 Nebenwege führen 78 % der Zeilen in `src/game/loc*.cpp` aus, mit
`--skip` und allen Nebenwegen 98 % (194 von 10640 offen). Offen sind vor allem: Sprungziele mit
Szenennummern über 1000, Fehlerausgänge und Zufallszweige.

## „Bereit“
Eingaben werden erst abgeschickt, wenn alles gilt (sonst nennt die Zeitüberschreitung den Grund):
- keine Wartestelle aktiv (`g_IdleDepth == 1`), kein Spielmenü, kein Schauplatzwechsel;
- Klicks erlaubt (`CSzene+0x514`), kein laufendes Vollbildobjekt (`+0x5DC`);
- das globale Klick-Ereignis `0x00481EE8` ist **nicht** aktiv – sonst würde der Klick nur
  Sprache oder eine Sequenz beenden (`speechEnd`, EVENTS.md);
- der Held hat kein Laufziel, dreht sich nicht, spricht nicht, kein offener Laufauftrag;
- keine eigene Eingabe ausstehend.
`click`/`move`/`item` verlangen 200 ms Bereitschaft, `wait` die angegebene Ruhezeit.

## Stand
| Skript | Weg | geprüft |
|---|---|---|
| `01_buero.txt` | Büro 4/6 → Smashville 1/7 | 2026-11-22 |
| `02_loui.txt` | 1/1007 → 1/9 → Louis Büro 5/10, Gespräch bis Stufe 4 | 2026-11-22 |
| `03_ramil.txt` | Büro mit Ramil (9 Gesprächsstufen), Geldsack = Gegenstand 7 | 2026-11-22 |
| `04_kanal.txt` | Sack abgelegt, Kanalwesen 1/46 bis Stufe 5 | 2026-11-22 |
| `05_fremder.txt` | Kneipe 3/12 → 2/13 → 2/2013 → 2/15, Piratenangriff, Gegenstand 1 | 2026-11-22 |
| `06_sancho.txt` | Sancho 2/14 gibt Gegenstand 13, in 1/7 benutzt (Kanalwesen weg) | 2026-11-22 |
| `07_kanal_labyrinth.txt` | 1/46 → Kanal 7/47 → 7/49 → 7/52: Sack ins Wasser, altes Seil reißt | 2026-11-22 |
| `08_pilzwald.txt` | Karte 31/113 → Pilzwald 10/37: Teddy (12) aus 10/41 gegen Seil (10) in 10/38 | 2026-11-22 |
| `09_gitter.txt` | Seil an die Kurbel 7/52, Gitter hoch, 7/53 → Loc15 Szene 57 | 2026-11-22 |
| `10_drache.txt` | Schlucht 15/57 → Drachenhorst 16/58, Tagesgespräch (9 Stufen) → 17/59 | 2026-11-22 |
| `11_schaedel.txt` | Totenschädel 17/60: Busch weg (4 Klicks), durchs Ohr → 18/61 | 2026-11-22 |
| `12_blatt.txt` | Pilz (8) aus 10/39 an die Schnecke 10/44 → Blatt (6) | 2026-11-22 |
| `13_gehirn.txt` | Blatt aufs Gehirn 18/61, Kiefer auf, Aasfresser holen den Piraten | 2026-11-22 |
| `14_hut_hand.txt` | Hut (4) und Hand (3) im Drachenhorst | 2026-11-22 |
| `15_ring.txt` | Kanal zurück, Endavin 28/31 (Ring-Flag), Kloster 6/26 → 6/27: Gegenstand 14 | 2026-11-22 |
| `16_endavin.txt` | verkleidet durchs Tor 28/32, Gegenstand 25, Piratenkneipe 29/33 | 2026-11-22 |
| `17_kerker.txt` | Krug → Kerker 30/34, Fenster 28/35, Jasper, Gitter → Flucht nach 10/37 | 2026-11-22 |
| `18_esragoth.txt` | 10/38 → 19/68 → Zwergentor 19/69, Ramil, Tür → Bibliothek 20/70 | 2026-11-22 |
| `19_tharain.txt` | Tharain (8 Stufen), Gegenstand 21, Weg nach 71 offen | 2026-11-22 |
| `20_bergwerk.txt` | Jasmin an der Kette, Bergwerk 21/71…80: Schaufel, Spitzhacke, Leuchtstein | 2026-11-22 |
| `21_bohrer.txt` | Kessel, Bohrer nach 76 (Zunder 26), Weiche, Bohrer nach 79 → 22/81 | 2026-11-22 |
| `22_halskette.txt` | Pilzwald 10/40: Jasmin auf dem Baum, Stroh, Feuer, Halskette (16) | 2026-11-22 |
| `23_kristalle.txt` | Kristallrätsel 22/1081 → Loc09/S89 → Cynthia 14/90 | 2026-11-22 |
| `24_cynthia.txt` | Cynthia (Stufe 5) → Brunnen 12/91 (Nacht) | 2026-11-22 |
| `25_nacht.txt` | Nachtgespräch mit dem Drachen (Brunnen-Stufe 2), Brunnen ohne Geldsack | 2026-11-22 |
| `26_brunnen.txt` | Geldsack aus 15/57, Brunnen bezahlt, Rat (0x3FBC) | 2026-11-22 |
| `27_flug.txt` | Gespräch vor dem Abflug (5 Stufen) → Insel 26/93 | 2026-11-22 |
| `28_megophias.txt` | Hütte 27/95, Geheimgang, Megophias 27/96 (16 Stufen), Weg zur Grube | 2026-11-22 |
| `29_grube.txt` | Grube 26/98, Helm-Hinweis, Drache zurück (Busch in 10/39 weg) | 2026-11-22 |
| `30_hafen.txt` | Hafen 8/99: Sabrina aus dem Fass, 5 Gesprächsstufen, Gang → 8/100 | 2026-11-22 |
| `31_fahne.txt` | Fahne (2) aus 26/98, ans Boot, Fahrt zum Piratenschiff 23/103 | 2026-11-22 |
| `32_schiff.txt` | Kiste, Sabrina öffnet die Kajüte 24/103: Flasche (24), Helm (5), zurück | 2026-11-22 |
| `33_helm.txt` | Helm in die Anlage in 27/96, aufsetzen → Cyberspace 25/105 | 2026-11-22 |
| `34_endkampf.txt` | Endkampf (Helfer 1…6), Schlusssequenz 41/112, Spiel beendet sich (`end`) | 2026-11-22 |

**Das ganze Spiel** läuft vom neuen Spiel bis zum Abspann durch: rund 5230 s Spielzeit bis zum
Abspann (knapp 90 Minuten), etwa 40 s Laufzeit, Rückgabe 0. Bisher keine Port-Fehler gefunden; alle
Flag-/Gegenstandsänderungen wie im Port-Code erwartet. Nebenwege siehe oben.
Gegenstand 13 bleibt nach dem Benutzen in der Leiste – wie im Original: `0x004079E0` ruft
nur `Inventory_SetEvent(13, 0)` (`0x00442240`), keine Entfernen-Funktion (Callee-Liste).

# Randfälle und offene Annahmen (Stand 2026-12-25)

Prüfung der letzten 20 Stellen, die im Code mit `UNVERIFIED` markiert waren. 15 sind geklärt, 5 betreffen
Tonhardware bzw. Windows von 1999 und lassen sich hier nicht belegen.

## Messung
Prüfbuild mit Zählern an allen betroffenen Stellen, dazu Hauptweg (mit `--audio3d`) und 40 Nebenwege. In
jeder besuchten Szene wurden bis zu dreimal alle Mauspositionen im Raster 4 × 3 durchgerechnet
(Trefferprüfung und Einrasten des Laufziels, ohne Wirkung auf das Spiel): 72 Mio. Punkte, 47 Mio.
Laufziele. **Kein Zugriff außerhalb eines Puffers.** Das ist eine Messung über die Testwege, wo kein
eigener Grund dabeisteht, also kein Beweis für jeden denkbaren Spielverlauf.

## Geklärt
| Stelle | Ergebnis |
|---|---|
| Einrasten des Laufziels (`actor.cpp`) | **Port-Fehler behoben:** Vergleiche mit Vorzeichen (PATHFINDING.md). Ziele liegen immer auf der Karte: Klicks 0…639 × 0…359, die Leiste fängt y ≥ 360 ab, alle festen Laufziele im Code liegen innen |
| Namensdialog (`main.cpp`) | **Port angeglichen:** Größe, zentrierter Text, vorhandener Name markiert (MENU.md) |
| Regler ohne Tongerät (`menu.cpp`) | **Port angeglichen:** Original liest die globalen Lautstärken (`0x00443C40`) |
| Tiefentest ab Z ≥ 4 (`tccsprite.cpp`) | belegt: `0x0043AE90` |
| Breite/Höhe 0 (`tccsprite.cpp`) | belegt: Original zeichnet nichts (`0x0043A430`, `0x0043A8C0`). Negative Werte liefen dort vorzeichenlos weiter; nie gemessen |
| Speicherinhalt Knoten 0 (`pathfinder.cpp`) | belegt: Debug-CRT, Füllbyte `0xCD` an `0x00476F5E` |
| Zeigerauswahl (`pe.hpp`) | gegenstandslos: jede Zeigergruppe hat genau einen Eintrag |
| Textumbruch (`font.hpp`) | gegenstandslos: kein Hilfetext mit Tabs, doppelten oder randständigen Leerzeichen |
| Trefferraster (`area.hpp`) | Index höchstens 3599 bei x < 640, y < 360 |
| Transparenztest (`layer.cpp`) | Punkt liegt im Bereichsrechteck, das aus dem Bildrechteck entsteht (auch mit Zoom) |
| Wegraster (`pathfinder.hpp`) | Rand des Rasters ist immer gesperrt; nie gemessen |
| Tiefenkarte und Bildquelle (`blit.cpp`, 2 Stellen) | nie gemessen |
| Farbe nach dem letzten Animationsbild (`tcc.cpp`) | Original undefiniert; nie gemessen (51 561 Aufrufe) |
| Farbe auf BMP-Ebene (`layer.cpp`) | Original ohne Prüfung; Aufruf nie gemessen |

## Nicht belegbar (weiter `UNVERIFIED` im Code)
| Stelle | Warum | Wirkung |
|---|---|---|
| Vorgabe der Karte vor dem ersten Setzen (`audio.cpp`) | die Werte 0.5/1.493/0.5 sind als EAX-Vorgabe GENERIC dokumentiert (BASS-Doku), dass die Karte damit startet, nicht | nur `--audio3d` |
| Hall-Algorithmus (`mixer.cpp`) | lief in der Hardware der Soundkarte | nur `--audio3d` |
| Panorama nach Azimut (`mixer.cpp`) | wie oben | nur `--audio3d` |
| Hallanteil nach Abstand (`mixer.cpp`) | wie oben, Formel nicht gefunden | nur `--audio3d` |
| Abtastratenumrechnung (`mixer.cpp`) | hing von Windows-Version und Treiber ab | nur Töne mit geänderter Tonhöhe (Gleiter, Blasen). Alle WAV-Dateien haben 22 050 Hz wie die Ausgabe und werden sonst unverändert gemischt |

Klären könnte das nur eine Aufnahme von einem echten Rechner mit Windows 98 und EAX-Soundkarte.

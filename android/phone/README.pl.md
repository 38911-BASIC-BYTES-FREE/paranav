# ParaNav Phone (próba)

Cały komputer lotu ParaNav na telefonie z Androidem – pomyślany dla telefonów z e-papierem
(np. Bigme HiBreak Pro). Telefon uruchamia **ten sam program co urządzenie LilyGO**
(`src/main.cpp` + `lib/navcore`, zbudowane przez NDK); `src/main/cpp/platform.cpp` podmienia
tylko sprzęt:

| Urządzenie LilyGO | Telefon |
|---|---|
| e-papier 960×540 | obraz 960×540 powiększony na ekran telefonu |
| KLAWISZ / BOOT | duże przyciski z prawej albo klawisze głośności (góra = KLAWISZ, dół = BOOT); krótko / przytrzymaj 0,7 s |
| dotyk | dotyk na obrazie |
| moduł GPS | GPS telefonu (przez ten sam parser NMEA) |
| karta SD | `Android/data/pl.paranav.phone/files/` (wgraj tam zawartość karty, np. `adb push`) |
| bateria | bateria telefonu |
| barometr | BlueFlyVario przez Bluetooth (w przygotowaniu) |
| FANET, barometr na kablu, tryb USB | brak |

Na razie bez pracy w tle przy wygaszonym ekranie – aplikacja trzyma ekran włączony.

# ParaNav Phone (próba)

Cały komputer lotu ParaNav na telefonie z Androidem – pomyślany dla telefonów z e-papierem
(np. Bigme HiBreak Pro). Telefon uruchamia **ten sam program co urządzenie LilyGO**
(`src/main.cpp` + `lib/navcore`, zbudowane przez NDK); `src/main/cpp/platform.cpp` podmienia
tylko sprzęt.

## Obsługa
* **Dotyk i gesty:** dotknięcie jak na ekranie urządzenia; przesunięcie w lewo / w prawo = następny /
  poprzedni ekran; w menu przesunięcie w prawo = wstecz, w górę / w dół = strony; szczypanie = zoom
  mapy TOPO, mapy i zapisanego lotu; przeciąganie = przesuwanie mapy zapisanego lotu; przytrzymanie
  palca = menu.
* **Przyciski telefonu** – cztery funkcje, przypisanie w **Menu → Telefon → Przyciski telefonu**
  (naciśnij funkcję, potem przycisk):
  **DALEJ** (następny ekran / pozycja, przytrzymaj = WYBIERZ), **WYBIERZ** (menu, wybór, zapis),
  **WSTECZ** (poprzedni ekran / pozycja, przytrzymaj = CEL), **CEL** (do startu, wyjście).
  Domyślnie: głośność w górę = DALEJ, w dół = WSTECZ. Wszystkie podpowiedzi na ekranach używają tych nazw.
* **Menu → Telefon:** planowanie i edycja tras na mapie, strefy (OpenAir), aktywacje na dziś, punkty,
  profile sprzętu – te same ekrany co w aplikacji do zarządzania urządzeniem, ale pliki trafiają od razu
  do programu w telefonie (sprawdzenie, wczytanie, aktywna trasa).

## Sprzęt
| Urządzenie LilyGO | Telefon |
|---|---|
| e-papier 960×540 | obraz 960×540 powiększony na cały ekran |
| moduł GPS | GPS telefonu (przez ten sam parser NMEA) |
| karta SD | `Android/data/pl.paranav.phone/files/` (zawartość karty, np. `adb push`) |
| bateria | bateria telefonu |
| FANET (radio) | **ruch z sieci OGN przez internet** (włącznik FANET w menu): FLARM, FANET, trackery OGN słyszane przez stacje naziemne; opóźnienie kilku sekund – podgląd sytuacji, nie ostrzeganie przed kolizją; telefon sam nie nadaje; statki z flagą „bez śledzenia” są pomijane |
| barometr | BlueFlyVario przez Bluetooth (w przygotowaniu) |
| barometr na kablu, tryb USB | brak |

Na razie bez pracy w tle przy wygaszonym ekranie – aplikacja trzyma ekran włączony.

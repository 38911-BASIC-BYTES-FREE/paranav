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
* **Przyciski telefonu** – każdy robi jedną rzecz (bez przytrzymywania); domyślnie na Bigme HiBreak
  Pro trzymanym poziomo: prawy górny (vol dn) **DALEJ** – następny ekran / pozycja, prawy dolny (F1)
  **WYBIERZ** – menu, wybór, zapis, lewy górny (vol up) **WSTECZ** – poprzedni ekran / pozycja,
  lewy dolny (F9) **CEL** – do startu, wyjście. Inne przypisanie: **Menu → Telefon → Przyciski
  telefonu** (dotknij funkcji, naciśnij przycisk). Wszystkie podpowiedzi na ekranach używają tych nazw.
* **Strefy z open flightmaps:** przy starcie, gdy zaczął się nowy cykl AIRAC (co 28 dni) i jest internet,
  telefon sam pobiera aktualne polskie strefy z www.openflightmaps.org i je instaluje (zastępują poprzednie
  pliki stref; komunikat „Strefy AIRAC 2613 zainstalowane: 890”). Ręcznie: **Menu → Telefon → Pobierz
  aktualne strefy**. Wyłączenie automatu i „pas przygraniczny”: Menu → Telefon → Strefy, aktywacje i punkty.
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

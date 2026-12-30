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
  lewy dolny (F9) **CEL** – do startu, wyjście. Funkcje idą za **położeniem**: po obróceniu telefonu
  o 180° prawy górny przycisk dalej robi DALEJ itd. Inne przypisanie: **Menu → Przyciski telefonu**
  (dotknij funkcji, naciśnij przycisk; „zamień strony”, gdyby działały odwrotnie). Wszystkie podpowiedzi
  na ekranach używają tych nazw.
* **Ostrzeżenia na czerwono** (kolorowy e-papier): karta ostrzeżenia (w strefie, zbliżanie do strefy,
  paliwo, wysokość, GPS, bateria, ruch), „W STREFIE!”, „WRACAJ”, ostrzeżenie o ruchu, a na mapach aktywne
  strefy; nieaktywne strefy zostają cienkie i przerywane.
* **Strefy z open flightmaps:** przy starcie, gdy zaczął się nowy cykl AIRAC (co 28 dni) i jest internet,
  telefon sam pobiera aktualne polskie strefy z www.openflightmaps.org i je instaluje (zastępują poprzednie
  pliki stref; komunikat „Strefy AIRAC 2613 zainstalowane: 890”). Ręcznie: **Menu → Dane → Pobierz
  aktualne strefy**. Wyłączenie automatu i „pas przygraniczny”: Menu → Dane → Strefy, aktywacje i punkty.
* **Menu** (telefoniczne): Lot, Nawigacja (z planowaniem tras na mapie), Paliwo, Wysokościomierz
  i BlueFly, Szybowanie, Alarmy, Ekran i mapa, FANET (ruch OGN), **Dane** (pobierz strefy; strefy,
  aktywacje i punkty; trasy; profile sprzętu; zapisane loty; wczytaj ponownie), Przyciski telefonu,
  Pomoc, **Zamknij aplikację** (zapisuje lot i ustawienia). Ekrany danych to te same ekrany co w aplikacji
  do zarządzania urządzeniem, ale pliki trafiają od razu do programu w telefonie.
* **Ekran SYSTEM:** bateria telefonu, GPS (satelity, dokładność), BlueFly i barometr, ruch OGN, liczba
  stref i ich cykl AIRAC, aktywacje, punkty, mapy, folder danych.

## Folder danych
Przy pierwszym uruchomieniu aplikacja pyta o zgodę **„Dostęp do wszystkich plików”**. Z nią dane trzyma
w folderze **`ParaNav`** w pamięci telefonu (obok `Download`, `Documents`) – widocznym w menedżerze plików,
z tymi samymi podfolderami co karta SD urządzenia: `airspace/`, `waypoints/`, `route/`, `logs/` (loty IGC,
GPX, `flights.csv`), `maps/`, `terrain/`, `config.ini`, `profiles.ini`. Dane z poprzedniego miejsca
(`Android/data/pl.paranav.phone/files`) przenosi sama. Bez zgody zostaje stary folder aplikacji (inne
aplikacje go nie widzą). Zgodę można dać później: Ustawienia → Aplikacje → ParaNav Phone → Dostęp do
wszystkich plików, potem ponownie uruchomić aplikację. Po wrzuceniu plików: Menu → Dane → Wczytaj
ponownie dane.

## Sprzęt
| Urządzenie LilyGO | Telefon |
|---|---|
| e-papier 960×540 | obraz 960×540 powiększony na cały ekran |
| moduł GPS | GPS telefonu (przez ten sam parser NMEA) |
| karta SD | folder `ParaNav` w pamięci telefonu (zawartość karty) |
| bateria | bateria telefonu |
| FANET (radio) | **ruch z sieci OGN przez internet** (włącznik FANET w menu): FLARM, FANET, trackery OGN słyszane przez stacje naziemne; opóźnienie kilku sekund – podgląd sytuacji, nie ostrzeganie przed kolizją; telefon sam nie nadaje; statki z flagą „bez śledzenia” są pomijane |
| barometr | BlueFlyVario przez Bluetooth (w przygotowaniu) |
| barometr na kablu, tryb USB | brak |

Na razie bez pracy w tle przy wygaszonym ekranie – aplikacja trzyma ekran włączony.

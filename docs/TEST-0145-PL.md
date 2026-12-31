# NBT 0145 · upstream 210 · CP103 · test toru F3

Wersja lokalna z commita `c8c253c2`. Sufiks `+DIRTY` wynika z tego, że commit nie trafił na zdalną gałąź.
Ta wersja diagnozuje F3. Do zwykłego słuchania 5.1 wybierz Music Collection (00FC).

## Instalacja i powrót

1. Na postoju w Settings → About zanotuj wersje obu slotów. Aktywny powinien być ten,
   który chcesz zachować. Instalacja do drugiego slotu zastąpi jego obecną wersję.
2. Rozpakuj cały ZIP. Uruchom NBT-AndroidAuto-Installer.exe z katalogiem _internal obok.
   Użyj ENET. Zaczekaj do końca kontroli stabilności. Zostaw głośność na niskim poziomie.
3. W Settings → Sound → Playback method wybierz tryb. Po każdej zmianie uruchom NBT ponownie.
   Jeśli chcesz wrócić do starszej wersji, najpierw wybierz Music Collection (00FC),
   a następnie poprzedni slot w About. Starsze wersje mogą nie rozumieć nowej opcji F3.

## Jedna próba w trzech trybach

Przenieś do Plików na iPhonie oryginalny plik `NBT-51-Ls-60s.m4a` (ALAC 5.1).
Ten sam odtwarzacz, połączenie i głośność we wszystkich próbach. Wyłącz efekty przestrzenne,
jeśli możesz to zrobić bez zmiany pozostałych ustawień. Zapisz, czy były włączone.
Nie włączaj w tle natywnego utworu 5.1. Test nie wymaga płatnej aplikacji.

Przez ENET otwórz http://169.254.199.99:8000/ → Statistics → CarPlay audio.
W razie potrzeby włącz Settings → System → Developer Options → Enable web interface on port 8000.
Jeśli brakuje przycisku zapisu, odśwież stronę przez Ctrl+F5. Ustaw odświeżanie co 0,5 s.
Pozostaw Statistics otwarte przez 20–30 s od startu dźwięku. W każdej próbie kliknij
**Save last 30 s (JSON)** jeszcze w trakcie odtwarzania i zapisz, gdzie faktycznie słychać ton.
Przycisk zapisuje pomiary z bieżącej karty. Nie zbiera audio, danych telefonu ani tytułów.

| Próba | Playback method | Spodziewane wskazanie i nazwa pliku |
|---|---|---|
| A | Music Collection (00FC) | Tylko lewy tył w odsłuchu kontrolnym. Zapisz jako A-FC.json |
| B | F3 (5.1 test) | Aktywny Left surround oraz niezerowy pierwszy wynik Slots 0–1. Zapisz jako B-F3.json |
| C | F3 (test slots 2-7) | Aktywny Left surround oraz Slots 0–1 muted, PCM peaks 0 / 0. Zapisz jako C-F3.json |

Wymagane są APAC 5.1, rosnący licznik A2I blocks i brak nowych błędów zapisu.
Jeśli widać AAC 2.0, Realtime stereo, rozmowę lub kilka silnych kanałów źródłowych,
nie wyciągaj wniosków z tej próby. Krótkie przerwy między tonami są normalne.
Gdy jest cicho, **nie podkręcaj głośności**. Powiadomienia i stereo nadal mogą grać.
Po zapisaniu pomiarów wróć do 00FC.

## Interpretacja przy poprawnym A i lewym przodzie w B

* **C jest ciche.** To mocna przesłanka, że w B słychać kopię stereo ze slotów 0–1.
  Potwierdź, czy C2A, stan źródła i połączenie były porównywalne.
* **C gra z przodu.** Przy zerach w 0–1 dźwięk musi trafiać tam inną drogą.
  Sprawdź miksowanie i mapowanie za mikserem, w tym ustawienia DSP.
* **C gra z lewego tyłu.** Sprawdź jeszcze pozostałe kanały plikiem WAV z paczki.
  Kolejno co 3 s grają L, R, C, LFE, Ls i Rs. Bas może być przekierowany przez wzmacniacz.

Jeśli nawet A nie gra z lewego tyłu, najpierw wyjaśnij działanie toru kontrolnego.
JSON opisuje mikser i stan wysyłki C2A. Do potwierdzenia położenia dźwięku potrzebny jest odsłuch.
Po każdej próbie warto zapisać osobno logi instalatora funkcją Save diagnostic logs.
Przed udostępnieniem sprawdź ich zawartość.

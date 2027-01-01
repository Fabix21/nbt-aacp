# NBT 0147 · upstream 210 · CP103 · F3 i 00FC

Lokalny build z commita `4ee250cb`. Dopisek `+DIRTY` wynika z lokalnego commita.
Zachowuje poprawkę pauzy 00FC z 0146 i oba tryby F3 z 0145. Nie przełącza rezerwacji BMW.
Celem jest sprawdzenie, na którym etapie F3 traci rozdzielenie kanałów.

## Instalacja na postoju

1. W Settings → About sprawdź wersje w obu slotach. Uruchom tę, którą chcesz zachować.
   Instalator zastąpi drugi slot. Zachowaj też poprzedni instalator.
2. Rozpakuj cały ZIP. Zostaw katalog `_internal` obok `NBT-AndroidAuto-Installer.exe`.
   Zainstaluj przez ENET i poczekaj na zakończenie kontroli stabilności.
3. Po zmianie Settings → Sound → Playback method uruchom NBT ponownie.
   Pozostaw domyślne opcje przełączania źródła, pauzy i wznawiania.

## 00FC i samoczynna pauza

Wybierz Music Collection (00FC). Przy małej głośności odtwórz przez CarPlay jeden utwór
przez 8–10 minut. Nie musisz uruchamiać muzyki 5.1 w BMW.

Jeśli dźwięk zniknie, odczekaj 5 sekund. Zapisz czas, stan przycisku na iPhonie i to,
czy licznik utworu nadal się przesuwa. Jeśli pojawi się ▶, pobierz logi przez Save diagnostic logs
w instalatorze przed ręcznym wznowieniem. Do analizy przydadzą się `knob.log` z wpisami
`[FC gap]`, `carplay-*.log` i `native.log`. Sprawdź zawartość przed udostępnieniem.

Sprawdź też ręczną pauzę i przełączenie na radio. Podczas krótkiej utraty źródła 00FC
program czeka 1,6 s i może raz ponowić wybór źródła, jeśli telefon nadal gra.
Może to przywrócić 00FC również po celowym wyłączeniu bez wskazania innego źródła.
Przy braku potwierdzenia po 4,5 s program może wysłać pauzę. Nie wysyła automatycznego Play.

## Jeden sygnał, trzy próby

Włącz panel w Settings → System → Developer Options → Enable web interface on port 8000.
Zmień domyślne hasło w panelu. Otwórz Statistics → CarPlay audio.

- Bezprzewodowy CarPlay na tym samym iPhonie — http://192.168.105.1:8000/
- Laptop przez ENET — http://169.254.199.99:8000/

Puść z iPhone’a `NBT-51-Ls-60s.m4a` przy małej głośności. Użyj kolejno Music Collection (00FC),
F3 (5.1 test) i F3 (test slots 2-7). W każdym trybie sprawdź APAC 5.1, tylko Left surround,
rosnący licznik A2I blocks i brak nowych błędów. Po 20–30 s użyj Save last 30 s (JSON).
Przy każdym pliku zanotuj, gdzie słychać sygnał. Przy ciszy nie zwiększaj głośności.

- **BMW SrcNr** i układ opisują ostatni dopasowany komunikat BMW. Strzałka wskazuje odbiorcę.
  Wiek komunikatu jest w milisekundach. BMW reset oznacza wyzerowaną informację odtwarzacza.
- **TX SrcNr** i report queued opisują naszą wysyłkę. Nie ma tu potwierdzenia ze wzmacniacza.
- **No matched BMW reply** oznacza brak dopasowanego komunikatu. Nie wnioskuj z tego o liczbie kanałów.
- W ostatnim trybie sprawdź też Slots 0–1 muted i PCM peaks 0 / 0. Jeśli zwykłe F3 gra z przodu,
  a po wyciszeniu pary jest cisza, BMW prawdopodobnie wykorzystuje tę parę. Jeśli wciąż gra z przodu,
  trzeba sprawdzić późniejsze miksowanie. Jeśli gra z tyłu, sprawdź wszystkie kanały załączonym WAV
  w kolejności L, R, C, LFE, Ls, Rs po 3 s. Na koniec wróć do 00FC.

Do samego testu z panelem nie potrzeba SSH. Zapis JSON zawiera pomiary audio.
Do sprawdzenia konfiguracji ARM służy osobne narzędzie NBT-LAPTOP-0146-MAP.

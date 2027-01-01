# NBT 0148 · upstream 210 · CP103 · głośność na 00FC

Lokalny build 59f862d5. Oznaczenie +DIRTY pochodzi z lokalnej wersji.
Zachowuje poprawkę pauzy 00FC z 0146 i oba tryby testowe F3.
Nie zmienia przypisań źródeł BMW ani rezerwacji F3.

## Instalacja na postoju

1. Sprawdź w Settings → About oba sloty. Uruchom wersję, którą chcesz zachować.
   Instalator może nadpisać drugi slot. Zachowaj też ZIP poprzedniego buildu.
2. Rozpakuj cały ZIP na laptopie. Uruchom NBT-AndroidAuto-Installer.exe przez ENET.
   Poczekaj na zakończenie kontroli stabilności. Sprawdź w About, czy aktywny jest 0148.
3. Do próby głośności wybierz Music Collection (00FC). Jeśli zmieniasz Playback method,
   uruchom NBT ponownie. Nie musisz uruchamiać pliku w kolekcji.

## Muzyka i zapowiedzi

Zacznij przy małej głośności BMW. Sprawdź Settings → Sound → Audio gain.
Zanotuj poprzednie ustawienie. Do porównania zacznij od 0 dB.
Music volume during navigation określa, ile muzyki zostaje pod zapowiedzią.
Domyślnie jest to 25%. W 0148 osobny strumień nawigacji na buforowanym 00FC
gra o około 6 dB ciszej przy 0 dB. Dotyczy też innych aplikacji korzystających z tego strumienia.

1. Włącz Statistics → CarPlay audio na laptopie pod http://169.254.199.99:8000/
   lub na iPhonie po bezprzewodowym CarPlay pod http://192.168.105.1:8000/.
   Jeśli panel jest wyłączony, użyj Settings → System → Developer Options →
   Enable web interface on port 8000. Zmień domyślne hasło.
2. Puść ten sam fragment muzyki przed pierwszą zapowiedzią, podczas komunikatu Waze
   i przez 5 sekund po nim. Zapisz Save last 30 s (JSON). Powtórz dla stereo i APAC.
3. Sprawdź też Siri. Wywołaj ją i zamknij, a po wznowieniu odczekaj kilka sekund.
   Bez aktywnej zapowiedzi lub rozmowy pole Music level powinno wrócić do 100%,
   a napis speech zniknąć. Zapisz JSON, jeśli tak się nie stanie.
4. Jeśli przy 100% muzyka wciąż jest za cicha, spróbuj +3 dB w Audio gain.
   Przy dodatnim ustawieniu 0148 ogranicza szczyty muzyki wspólnie na sześciu kanałach.
   To ustawienie jest współdzielone z innymi trybami. Na czas ich porównania wróć do 0 dB.
5. Odtwórz muzykę przez 8–10 minut. Jeśli telefon sam pokaże ▶, zapisz logi
   w instalatorze przez Save diagnostic logs przed wznowieniem.

Input peaks pokazuje szczyty muzyki i strumienia nawigacji przed regulacją w oknach
około 1 s. Pomiar nie obejmuje wzmacniacza, pokrętła BMW ani głośności w kabinie.
Krótka zapowiedź może wypaść między odczytami. Jeśli słyszysz Waze, a Nav pozostaje
puste, zanotuj to. Komunikat może iść inną drogą. JSON zawiera liczby i identyfikatory
trasy audio. Nie zawiera nagrania. Pliki z Save diagnostic logs sprawdź przed udostępnieniem.

## F3 bez przełączania źródła

Jeśli F3 jest już aktywne, pozostaw je aktywne. Do samego odczytu mapy nie trzeba
instalować 0148. Uruchom START.bat z osobnego NBT-LAPTOP-0146-MAP.zip przez ENET.
Skrypt pyta o mapy obu źródeł, także nieaktywnego. Zachowaj raport NBT-MAP-*.txt.
Selektor jest numerem wejścia. Nie podaje liczby aktywnych kanałów.

Przy aktywnym F3 w trybie 5.1 test puść NBT-51-Ls-60s.m4a z iPhone’a.
Zapisz po 20–30 s JSON i zanotuj głośnik. Jeżeli używasz już trybu test slots 2-7,
sprawdź też, czy Slots 0–1 ma oba szczyty zerowe. Nie zwiększaj głośności przy ciszy.
APAC i report queued same nie potwierdzają rezerwacji przez BMW.
Do kontroli wszystkich kanałów służy WAV z kolejnością L, R, C, LFE, Ls, Rs.

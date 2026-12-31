# NBT 0146 · upstream 210 · CP103 · pauza na 00FC

Lokalny build z commita `fdae2e23`. Znacznik `+DIRTY` wynika z braku tego commita na zdalnej gałęzi.
Wersja zawiera też oba tryby diagnostyczne F3 z 0145.

## Instalacja na postoju

1. W Settings → About sprawdź oba sloty. Uruchom wersję, którą chcesz zachować.
   Instalator zastąpi zawartość drugiego slotu.
2. Rozpakuj cały ZIP, zostawiając katalog `_internal` obok `NBT-AndroidAuto-Installer.exe`.
   Uruchom instalator przez ENET i poczekaj na zakończenie kontroli stabilności.
3. W Settings → Sound → Playback method wybierz Music Collection (00FC).
   Po zmianie metody uruchom NBT ponownie. Zostaw domyślne opcje przełączania źródła,
   pauzy i wznawiania. Do powrotu do poprzedniego slotu użyj Settings → About przy wybranym 00FC.

## Najpierw sprawdź pauzę

1. Na postoju włącz przez CarPlay jeden długi utwór na 8–10 minut, przy małej głośności.
   Użyj takiego połączenia jak przy usterce. Nie musisz uruchamiać pliku 5.1 w BMW.
2. Jeśli zapadnie cisza, odczekaj 5 sekund. Zapisz czas, stan przycisku na iPhonie
   i czy licznik utworu nadal się przesuwa. Sprawdź, czy dźwięk wrócił sam.
   Jeżeli pojawi się ▶, zapisz logi od razu, najlepiej przed ręcznym wznowieniem.
3. Osobno naciśnij pauzę na telefonie i sprawdź, czy muzyka pozostaje zatrzymana.
   Wznów ją, odczekaj 10 sekund i przełącz BMW na radio. Radio powinno pozostać wybrane.

**Logi** pobierzesz w instalatorze przez Save diagnostic logs. Zachowaj przede wszystkim
`knob.log`, `carplay-*.log` i `native.log`. Sprawdź zawartość przed udostępnieniem.
Wpisy `[FC gap]` pokazują, czy i kiedy zadziałała poprawka.

Po co czekać 5 sekund? Przy pustej tabeli źródeł podczas stabilnego odtwarzania 00FC
program daje BMW 1,6 s na wskazanie następnego źródła. Jeżeli telefon nadal gra,
a tabela pozostaje pusta, program może raz poprosić BMW o powrót na 00FC.
Po 4,5 s od zaniku bez potwierdzenia może wysłać pauzę. Krótka cisza jest nadal możliwa.
Przy celowym wyłączeniu źródła bez wybrania kolejnego ten sam mechanizm może raz przywrócić 00FC.

## Dodatkowy test F3

Użyj na iPhonie pliku `NBT-51-Ls-60s.m4a` z sygnałem tylko w lewym tylnym kanale.
Przy tej samej głośności sprawdź kolejno Music Collection (00FC), F3 (5.1 test)
i F3 (test slots 2-7). Po każdej zmianie uruchom NBT ponownie. Przy ciszy nie zwiększaj głośności.

Przez ENET otwórz http://169.254.199.99:8000/ → Statistics → CarPlay audio.
W razie potrzeby włącz Settings → System → Developer Options → Enable web interface on port 8000.
Sprawdź APAC 5.1, aktywny Left surround, rosnący licznik A2I blocks i brak nowych błędów.
W ostatnim trybie oczekiwane są Slots 0–1 muted i PCM peaks 0 / 0. Podczas każdej próby
po 20–30 s kliknij Save last 30 s (JSON) i dopisz, skąd dochodził dźwięk.
JSON zawiera pomiary miksera. Do wyjaśnienia pauzy potrzebne są również logi.

Jeśli 00FC gra z tyłu, a zwykłe F3 z przodu, cisza po wyciszeniu slotów 0–1 wskazuje
na użycie pary stereo. Dźwięk z przodu mimo zer w 0–1 sugeruje późniejsze miksowanie.
Jeżeli słychać lewy tył, sprawdź pozostałe kanały dołączonym plikiem WAV.
Kolejność co 3 sekundy to L, R, C, LFE, Ls i Rs. Na koniec wróć do 00FC.

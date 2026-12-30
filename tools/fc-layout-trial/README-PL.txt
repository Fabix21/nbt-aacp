NBT 0141 • F32 • CarPlay CP103 • test 5.1 na Music Collection (00FC)
====================================================================

Cel próby
Czy w Twoim F32 da się usłyszeć osobny środek i oba kanały surround
po zmianie samego AUDIO_CHANNEL_0, bez pliku 5.1 odtwarzanego przez BMW?
To wersja eksperymentalna na bazie upstream 203. Nie wymusza 5.1 na stałe.
Instalacja ani zwykłe odtwarzanie nie uruchamiają zapisu testowego.

Przygotowanie
1. Zaparkuj, ustaw małą głośność. Użyj laptopa z Windows i OpenSSH.
   Rozpakuj cały ZIP. Zostaw folder _internal obok instalatora.
   Połącz komputer z NBT przez ENET i uruchom
   NBT-AndroidAuto-Installer\NBT-AndroidAuto-Installer.exe.
   Przy aktualizacji wybierz nieaktywny slot, jeśli chcesz zachować obecny.
   Dotychczasowa zawartość nieaktywnego slotu zostanie zastąpiona.
   Poczekaj na zakończenie sprawdzania stabilności i sprawdź wersję 0141
   w Settings > About. Oznaczenie +DIRTY jest normalne dla lokalnego buildu.
2. Jako źródło audio w ustawieniach wtyczki wybierz Music Collection (00FC).
   Po zmianie zastosuj wymagany restart. Nie wybieraj USB ani Automatic.
   Włącz w BMW ścieżkę stereo 2.0 i pozwól jej grać do przejścia na CarPlay.
   Nie naciskaj wyciszenia. Nie uruchamiaj wcześniej pliku 5.1 z dysku ani USB.
3. Połącz CarPlay jak przy udanym teście. Na iPhonie zapętl w SpeakerCheck
   test 5.1 z rozdzielonymi kanałami. Daj mu przejść pełny cykl przed próbą.
   Jeśli już teraz słyszysz niezależny środek i oba tyły, zanotuj to.
   Jeśli aplikacja zgłasza tylko stereo i test nie wysyła APAC, skrypt
   nie uruchomi zapisu. Nie oceniaj separacji po etykiecie Dolby.

Próba 1 • bezpośrednio na wyjściu
4. Zostaw SpeakerCheck włączony. Uruchom START-TEST.bat i wybierz 1.
   Domyślne połączenie to root@169.254.199.99 na porcie 22. Potwierdź TAK.
   Hasło podaj tylko w monicie SSH. Nie zmieniaj źródła, nie uruchamiaj
   Siri ani nawigacji, nie rozłączaj kabla i nie zamykaj okna podczas próby.
5. BASE trwa 5 s. Przy stabilnym 1, aktywnym 00FC i APAC program próbuje
   jednokrotnie zapisać 12 (0x000C) jako dwa bajty. Jeśli odczyta 12 już
   na początku, przejdzie do samej obserwacji. Inny lub niedostępny odczyt
   zatrzyma próbę bez zapisu. Nie próbuj omijać tej kontroli.
6. Po LISTEN słuchaj osobno środka i obu tyłów. Obserwacja po zapisie
   trwa do 30 s. Po RESTORE i END odsłuchaj jeszcze jeden cykl i wpisz
   wyniki w konsoli. Skrypt zapisuje NBT-FC-Test-*.txt na pulpicie.
   Wpis 5 oznacza prawidłowe rozdzielenie kanałów, 2 stereo, 0 ciszę.

Ograniczenia
To współdzielone wyjście audio BMW. Po zapisie program próbuje przywrócić
1 tylko przy nadal odczytywanym 12 i niezmienionej sesji oraz trasie.
BMW może zmienić stan pomiędzy odczytem i zapisem. Utrata połączenia,
awaria, rozmowa lub zmiana źródła mogą zostawić 12 po zakończeniu próby.
Przy braku potwierdzenia powrotu po zakończeniu testu wybierz w BMW
znaną ścieżkę stereo, sprawdź normalne działanie i zachowaj raport.
Przy nieprawidłowym dźwięku ścisz i zakończ próby. Do poprzedniej wersji
wtyczki można wrócić przez Settings > About, wybierając zachowany slot.

Próba 2 • przez API BMW
7. Jeśli pierwsza próba nie rozstrzyga problemu, odtwórz warunki początkowe
   z punktów 2–3. Uruchom START-TEST.bat ponownie, wybierz 2. Ta próba
   nie zapisuje bezpośrednio do rejestru. W aktywnym strumieniu A2I na
   ok. 200 ms zgłasza stereo, po czym wraca do zwykłej flagi 5.1.
   Obserwacja trwa 10 s. Pozostaw test kanałów włączony również po END.
   Stan wyjścia ustawiony przez router może pozostać po próbie.
   Można wykonać ten wariant także przy braku odczytu rejestru.

Jak czytać wyniki
• DIRECT bytes=2 readback=12 i zmiana 2 → 5 → 2 po RESTORE readback=1
  to mocny argument za tym przełącznikiem. Warto powtórzyć bez zmiany toru.
• ALREADY 0x000C i tylko stereo wskazuje, że sama wartość może nie wystarczać.
• STOP lub brak potwierdzonego odczytu po zapisie nie rozstrzyga hipotezy.
• A2I accepted potwierdza przyjęcie buforów przez klienta. PCM blocks
  to liczba bloków z sygnałem na wejściu do BMW w trakcie całej próby.
  Ani te liczniki, ani END result=0 nie potwierdzają dźwięku w głośnikach.
• Zachowaj osobny raport z każdej próby. Podaj w konsoli, jaki plik
  wybrano wcześniej w BMW. Odsłuch dotyczy kanałów SpeakerCheck.

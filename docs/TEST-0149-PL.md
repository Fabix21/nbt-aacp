# NBT 0149 · upstream 227 · CP103 · F3 (wide init)

Build testowy Windows z lokalnego commita 0a8a44e0. Bazuje na wydaniu testowym
227 (ad47da27) i zawiera zmiany z 0148. Dopisek +DIRTY jest oczekiwany w lokalnej paczce.

## Co sprawdzamy

Czy przy pierwszym uruchomieniu F3 BMW zarezerwuje wejście wielokanałowe
Online Entertainment, jeśli podczas budowania połączenia dostanie selektor 2.
Numer selektora nie jest liczbą kanałów. Nie potrzeba utworu w kolekcji ani pendrive'a.

Próba tymczasowo zmienia w menedżerze audio BMW przypisanie F3 (OE1).
Takie przypisanie może dotyczyć kilku wyjść. Nie zmieniamy nazwy urządzenia,
kodowania, plików BMW ani przypisania 00FC. Program prosi o przywrócenie
pierwotnej mapy. Potwierdzenie wymaga odczytu z auta. Przy błędzie możliwa jest
cisza, stereo albo konieczność ponownego uruchomienia NBT. Nie testuj w czasie jazdy.

## Przygotowanie

1. Na postoju w Settings → About sprawdź wersje w obu slotach. Uruchom wersję,
   którą chcesz zachować. Drugi slot może zostać nadpisany.
2. Rozpakuj cały ZIP na laptopie. Uruchom NBT-AndroidAuto-Installer.exe przez ENET.
   Poczekaj na zakończenie instalacji i kontroli stabilności. Sprawdź w About wersję 0149.
3. W Settings → Sound → Playback method wybierz **F3 (wide init)**.
   To oddzielna pozycja obok poprzednich prób F3. Pozostaw domyślne przełączanie
   audio po rozpoczęciu odtwarzania. Uruchom ponownie NBT i połącz CarPlay.
   W tej próbie nie przełączaj ręcznie na inne źródło.

## Pierwsze odtwarzanie

1. Przy małej głośności puść z iPhone'a NBT-51-Ls-60s.m4a jako pierwszy materiał.
   Jeśli automatycznie ruszy muzyka, próba mogła się już odbyć. Nadal sprawdź Ls.
   Na początku unikaj rozmów, Siri i wskazówek nawigacji.
2. Zanotuj, gdzie słychać sygnał lewego tyłu. Przy ciszy nie zwiększaj głośności.
   Jeśli sygnał jest z tyłu, sprawdź też WAV w kolejności L, R, C, LFE, Ls, Rs.
3. Otwórz Statistics → CarPlay audio po ENET na http://169.254.199.99:8000/
   lub na iPhonie po bezprzewodowym CarPlay na http://192.168.105.1:8000/.
   Jeśli panel jest wyłączony, użyj Settings → System → Developer Options →
   Enable web interface on port 8000. Zmień domyślne hasło.
   Podczas sygnału Ls po 20–30 s wybierz Save last 30 s (JSON).
4. Zaraz po próbie użyj Save diagnostic logs w instalatorze. Zachowaj knob.log,
   carplay-*.log i native.log. Przed przekazaniem logów sprawdź dane prywatne.

## Interpretacja i powrót

W knob.log wyszukaj [F3 wide]. Oczekiwany przebieg obejmuje initial OE1 selector=1,
temporary OE1 selector=2, build 00F3, restore OE1 selector=1 oraz dwa odczyty
readback, najpierw 2, potem 1. Odczyty mogą pojawić się w logu dopiero po wysłaniu
obu żądań. Samo attempted=1, status 0 lub APAC 5.1 w panelu nie potwierdza rezerwacji.
Jeśli ostatni odczyt to 2 lub odczytów brakuje, przywrócenie pozostaje niepotwierdzone.

Próba dotyczy pierwszego kwalifikującego się startu F3 w danym uruchomieniu
nbt_knob. Jeśli BMW ma aktywne F3 od początku, program nie rozłącza go.
Brak zgodnej mapy lub odpowiedzi w oknie próby oznacza zwykły start F3.
Brak wpisów [F3 wide] w knob.log oznacza, że nie ma dowodu wykonania próby.

Po teście, szczególnie przy ciszy albo braku potwierdzenia przywrócenia, wybierz
wcześniejszą metodę odtwarzania i ponownie uruchom NBT. Nie zostawiaj trybu
testowego do codziennej jazdy. Zapisany wybór przetrwa restart.
Do sprawdzenia mapy bez zapisu służy osobne narzędzie NBT-LAPTOP-0146-MAP.zip.
Jeśli chcesz wrócić do poprzedniego buildu, wybierz zachowany slot w Settings → About.

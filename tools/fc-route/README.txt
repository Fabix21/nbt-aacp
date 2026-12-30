NBT F32  •  Music Collection (00FC)  •  test stanu audio przez ENET

1. Rozpakuj cały ZIP na laptopie. Na postoju włącz iDrive, podłącz ENET.
   W ustawieniach naszej wersji CarPlay wybierz Music Collection (00FC).
   Pozostaw tę samą głośność i Logic7. Nie wyciszaj BMW. Nie trzeba instalować nowej wersji.
2. Przełącz BMW na radio i uruchom START.bat przed otwarciem Kolekcji muzyki.
   Domyślne parametry to 169.254.199.99, port 22, root.
   Podaj hasło w oknie na laptopie. Sprawdź odcisk klucza, jeśli pojawi się pytanie.
3. Gdy pojawi się krok A, wybierz utwór stereo w Kolekcji muzyki BMW.
   W CarPlay odtwórz test lewego tyłu (Ls).
   Naciśnij Enter podczas sygnału i zaznacz, co słyszysz. Powtórz po wyborze 5.1
   w BMW i po powrocie do 2.0. Nie rozłączaj CarPlay, jeśli nie jest to konieczne.
   Te trzy stany służą wyłącznie do porównania. Niczego nie usuwaj z kolekcji.
   Jeśli kolekcja jest pusta, zrób tylko pierwszy pomiar i wybierz P, a potem K.
4. Przekaż prywatnie plik FC-Route-*.txt z folderu NBT-Logi w swoim profilu.

Jak działa test
Program na czas pomiaru kopiuje małą sondę do RAM NBT. Sprawdza kopię przed
uruchomieniem i sprząta po zakończeniu. Przy zerwaniu połączenia plik może zostać
w RAM do restartu. Limit jednej sesji wynosi 8 minut. Program nie zmienia kodowania,
nie wysyła poleceń zmiany źródła, nie instaluje aplikacji w slotach i nie zapisuje
rejestru kanałów. Na każde żądanie pomiaru odpytuje Music Collection o stan
odtwarzacza oraz format audio. Pozostałe zdarzenia audio tylko obserwuje.

EQ oznacza tu pole kanałów w informacji odtwarzacza, a nie wynik odsłuchu.
Znak ? oznacza brak rozpoznanej odpowiedzi. PLAYER=1 oznacza odpowiedź na
zapytanie kontrolne. Liczniki FC141 są dostępne tylko w lokalnym buildzie 0141.
Brak liczników w innych wersjach jest spodziewany.
W 0141 sprawdzamy przyrost liczby bloków i format na wyjściu CarPlay. Ten pomiar
nie włącza aktywnego testu rejestru, więc nie podaje energii osobnych kanałów.
FC POS pokazuje kierunek zmian licznika BMW. Brak komunikatu nie oznacza pauzy.
FC NODE i FC SUB zawierają numery urządzeń i zgłoszenia powiadomień o formacie.
Czas t z sondy to milisekundy zegara NBT. Zdarzenia sprzed FC BEGIN mogą pochodzić
z przełączania źródeł. Czas na początku wiersza to moment odbioru na laptopie.

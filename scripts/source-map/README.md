# NBT · odczyt przypisania F3 i 00FC

Na postoju podłącz ENET. Potrzebujesz Windows z klientem OpenSSH i działającego dostępu SSH do swojego NBT.
To osobne narzędzie diagnostyczne. Możesz zostać na obecnej wersji, także 0144.
Nie trzeba włączać odtwarzania ani zmieniać źródła.

1. Rozpakuj cały ZIP. Uruchom `START.bat`. Adres to `root@169.254.199.99`, port 22.
2. Przy pierwszym połączeniu sprawdź klucz hosta. Hasło wpisz tylko w konsoli SSH.
3. Po kilku sekundach zachowaj plik `%USERPROFILE%\NBT-Logi\NBT-MAP-*.txt`.
   Wystarczy jeden odczyt. Do analizy wystarczą obie linie `MAP` i kod `SSH_RC`.

Program kopiuje mały plik wykonywalny do nowego katalogu w pamięci RAM NBT.
Po zakończeniu polecenia powłoka usuwa tę kopię. Nagłe zerwanie połączenia może pozostawić plik w RAM.
Program nasłuchuje odpowiedzi i wysyła po jednym zapytaniu GetSourceMapping dla dwóch źródeł.
Nie zmienia przypisań, nie przejmuje audio, nie wysyła C2A, nie instaluje oprogramowania i nie restartuje NBT.

## Jak odczytać wynik

Poniżej przykład z tabeli referencyjnej BMW z 2014 r. Wynik w Twoim aucie może być inny.

```text
MAP 00F3 ESource=0x88 DSI=AuxInOE1 selector=1
MAP 00FC ESource=0x6C DSI=AuxInHDD1 selector=2
```

- F3 z 1 i 00FC z 2 wspierają hipotezę o innym wejściu dla F3. Numer oznacza wariant wejścia. Nie jest liczbą kanałów.
- Jeśli oba mają 2, porównaj rezerwację audio i odsłuch lewego tyłu w obu trybach F3.
- `MOST`, `tag=0` lub `unknown` nie rozstrzygają liczby kanałów. `attached=0` oznacza brak połączenia z usługą w oknie pomiaru. `rejected` zlicza nierozpoznane odpowiedzi dla danego źródła.
- `SSH_RC=3` oznacza problem z uruchomieniem klienta, 4 oznacza niepełną odpowiedź, 11–14 problem z kopią w RAM, 255 zwykle błąd SSH.

Przypisanie opisuje konfigurację. Do sprawdzenia tego, co słychać na wyjściu, nadal potrzebny jest odsłuch.
Raport nie zawiera surowych wiadomości DSI. Skrypt nie wysyła raportu dalej.

## Lokalna kompilacja

Z katalogu repozytorium z zainstalowanym QNX SDP 6.5 uruchom `python scripts/source-map/build.py MAP.zip`.
W rozpakowanej paczce `powershell -NoProfile -File .\read.ps1 -CheckOnly` sprawdza plik i obecność OpenSSH bez łączenia się z autem.

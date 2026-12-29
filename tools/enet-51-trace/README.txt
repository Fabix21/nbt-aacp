NBT - diagnostyka przelaczania stereo / 5.1 przez ENET

1. Na postoju podlacz laptop przez ENET, wlacz iDrive i podlacz pendrive
   z plikami 2.0 i 5.1. W odtwarzaczu BMW wlacz plik stereo.
2. Uruchom START.bat. Domyslny adres SSH to root@169.254.199.99,
   port 22. Jesli SSH poprosi, potwierdz klucz i wpisz haslo lokalnie.
3. Gdy pojawi sie START TESTU, przelacz w BMW 2.0 -> 5.1 -> 2.0.
   Mozesz powtorzyc. Nagranie trwa 60 sekund.
4. Po sladzie program pobiera systemowy sloginfo (bez filtrowania).
   Zaczekaj do zakonczenia i wyslij plik z folderu Pulpit\NBT-Trace-51.
   Przed publicznym udostepnieniem sprawdz go: moze zawierac nazwy
   utworow, dane telefonu lub inne dane osobiste. Log nie jest anonimizowany.

Wymagany Windows z wbudowanym klientem OpenSSH oraz dzialajacy dostep
SSH do NBT. Narzedzie uruchamia istniejace nbt_knob w trybie --trace,
ze wskazaniem oddzielnego FIFO; nie instaluje plikow w samochodzie.
Slad MOST i sloginfo sa zapisywane bezposrednio na laptopie. Jesli zapis jest niekompletny,
przekaz rowniez ten plik oraz komunikat bledu. Samochod nie byl testowany
podczas przygotowywania narzedzia.

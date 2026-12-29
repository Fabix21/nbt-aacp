NBT 00FC / AUDIO_CHANNEL_0 - test ENET v1

Windows z OpenSSH. Auto na postoju, niska glosnosc, ENET i aktywne SSH.
Zostaw dotychczasowy build CP103 z Music Collection (00FC).
Nie zmieniaj polaczenia iPhone'a, ustawien dzwieku ani nosnikow miedzy probami.
Przygotuj dwa znane pliki w Kolekcji muzyki i SpeakerCheck na iPhonie.

1. Rozpakuj ZIP. Uruchom START.bat. Podaj adres SSH i port albo potwierdz
   domyslne wartosci Enterem. Haslo wpisz tylko w lokalnym monicie SSH.
2. Wykonaj trzy proby A, B, A2. Program pokazuje kolejny krok.
   Przed kazda proba rozlacz CarPlay. Odtworz w BMW kolejno 2.0, 5.1, 2.0.
   Gdy plik gra, wcisnij Enter i poczekaj na komunikat o laczeniu CarPlay.
3. Po polaczeniu uruchom za kazdym razem ten sam test 5.1 w SpeakerCheck.
   Wcisnij Enter w trakcie odtwarzania i pozwol mu grac. Sprawdz, czy
   center, lewy tyl i prawy tyl odzywaja sie osobno we wlasciwych miejscach.
   Wpisz 5, 2, 0 lub ? wedlug monitu. Jesli aplikacja odmawia testu 5.1,
   wpisz ? i dopisz to w wiadomosci. Etykieta Dolby nie rozstrzyga wyniku.
4. Przekaz prywatnie jeden NBT-Layout-*.txt z pulpitu. Gdy PROBE nie dziala,
   przerwij na tym etapie i przekaz czesciowy raport. Nie trzeba testu v2.

Skrypt tylko czyta z NBT. Nie instaluje programu, nie zapisuje rejestru,
nie kasuje logow. Pomiary SWITCH trwaja do Enter lub do 60 s. Po tym
czasie program nadal czeka na Enter i wykona trzy odczyty koncowe.
Zapisuje na laptopie wartosci, wybrane pola logow i wynik odsluchu.
Nie wysyla raportu automatycznie. Czas Windows i czas NBT moga sie roznic.
0x0001 oraz 0x000C to spodziewane kody ukladu, a nie liczby glosnikow.
Potwierdzamy ich znaczenie przez pomiar plikow wzorcowych w tym aucie.
Wpis CC dotyczy wejscia wspoldzielonego. Ostatni wpis CP103 moze byc stary.

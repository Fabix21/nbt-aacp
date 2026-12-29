# Głosowy i wizualny test kanałów 5.1

Test trwa około 63 sekund. Polski głos zapowiada z przednich lewego i prawego kanału, gdzie się wsłuchać. Po krótkiej ciszy trzy sygnały grają wyłącznie w badanym kanale. Podczas sygnałów na filmie świeci odpowiedni symbol; w czasie zapowiedzi symbol ma inny kolor.

Kolejność: przedni lewy, przedni prawy, środkowy, basowy LFE, tylny lewy, tylny prawy. Kanał LFE zawiera niski ton 65 Hz: głośniki basowe i ich położenie zależą od samochodu. Zachowaj umiarkowaną głośność. Ustawienia efektów przestrzennych i zarządzanie basem mogą wpływać na słyszane położenie.

Wersja MP4 ma obraz H.264 i sześciokanałowy dźwięk ALAC; pliki M4A (ALAC) i FLAC zawierają ten sam dźwięk bez obrazu. Pierwsze dwie sekundy są ciche. Zsynchronizowany obraz oglądaj na iPhonie podczas postoju; wyświetlanie wideo na ekranie CarPlay zależy od aplikacji i jednostki.

Przenieś plik do iPhone'a, otwórz go w odtwarzaczu i wyślij dźwięk do CarPlay. Odtwarzacz lub iPhone mogą przekonwertować 5.1 do stereo. Zapisz świeży log po teście i sprawdź, czy daną próbę można powiązać z `[CP103] pcm index=65 codec=APAC channels=6`. Nawet APAC 6ch nie dowodzi izolacji głośników; porównaj go z tym, co faktycznie słychać. Jeśli testowana jest inna aplikacja, odłącz i połącz CarPlay przed kolejną próbą, by rozdzielić logi.

Wygenerowanie na Windows: `python scripts/generate-narrated-5.1.py <katalog-wynikowy> <katalog-roboczy>`. Wymaga Pythona, pakietów Pillow i imageio-ffmpeg, Windows System.Speech oraz głosu Microsoft Paulina Desktop. Plik WAV jest 44,1 kHz / 16-bit, WAVE_FORMAT_EXTENSIBLE, maska 0x3f (FL, FR, C, LFE, BL, BR). Wybór aplikacji odtwarzającej może zmienić wynik.

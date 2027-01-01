#!/bin/sh
# Linux checks, no proprietary inputs. Run from the repository root.
set -eu
d=$(mktemp -d)
trap 'rm -f "$d/menu" "$d/most" "$d/meter" "$d/rate" "$d/loss" "$d/gap" "$d/source" "$d/map"; rmdir "$d"' EXIT
g++ -std=c++11 -O2 -Wall -Wextra -Werror scripts/source-map/test.cpp -o "$d/map"
"$d/map"
knob=src/android_auto/knob
for flags in '' '-DCP103_AUTO_EQ'; do
    g++ -std=c++11 $flags src/idrive/test_audio_source_host.cpp -o "$d/menu"
    "$d/menu"
done
g++ -std=c++11 -O2 -Wall -Wextra -Werror -I"$knob/ref" -pthread "$knob/test_fc_auto_eq_host.cpp" -lrt -o "$d/most"
"$d/most"
g++ -std=c++11 -O2 -Wall -Wextra -Werror "$knob/test_fc_gap_host.cpp" -o "$d/gap"
"$d/gap"
g++ -std=c++11 -O1 -pthread -I"$knob/ref" -ffunction-sections -fdata-sections -Wl,--gc-sections \
    "$knob/test_fc_source_host.cpp" -o "$d/source"
"$d/source"
g++ -std=c++11 -O2 -Wall -Wextra -Werror src/remote/test_surround_stats_host.cpp -lrt -o "$d/meter"
"$d/meter"
for flags in '' '-DCP103_FC_DIAG' '-DCP103_FC_DIAG -DCP103_AUTO_EQ'; do
    gcc -std=gnu99 -O1 $flags -Isrc/carplay src/carplay/test_audio_rate_host.c -lpthread -lrt -ldl -lm -o "$d/rate"
    "$d/rate"
done
gcc -std=gnu99 -O1 -Isrc/carplay src/carplay/test_audio_loss_host.c -lpthread -lrt -ldl -lm -o "$d/loss"
"$d/loss"

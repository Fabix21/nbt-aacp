// Host regression test for the playback-method menu's source mapping.
//   g++ -Wall -Wextra src/idrive/test_audio_source_host.cpp -o /tmp/test_audio_source && /tmp/test_audio_source
#include "settings.hpp"
#include <string>

static int checks, failures;
static void check(const char* label, bool ok) {
    ++checks;
    if (!ok) { ++failures; printf("FAIL: %s\n", label); }
}

int main() {
    char tmp[] = "/tmp/nbt-audio-source-XXXXXX";
    if (!mkdtemp(tmp)) return 2;
    const std::string root(tmp), pkg = root + settings::kPkgDir;
    if (system(("mkdir -p " + pkg).c_str()) != 0) return 2;
    settings::g_top = root.c_str();
    const settings::Choice& source = settings::kChoices[settings::kAudioSourceChoice];
    const char* const values[] = {"f3", "f6", "0123", "0122", "00FC", "0027"
#ifdef CP103_AUTO_EQ
        ,"f3-51","f3-slots","f3-wide"
#endif
    };
    const char* const labels[] = {"Automatic", "Legacy", "USB (0123)", "USB2 (0122)",
                                  "Music Collection (00FC)", "DVD (0027)"
#ifdef CP103_AUTO_EQ
        ,"F3 (5.1 test)","F3 (test slots 2-7)","F3 (wide init)"
#endif
    };
    const int count=sizeof(values)/sizeof(values[0]);
    check("source choice count and default", source.n == count && source.def == 0);
    check("audio source file", !strcmp(source.file, "audio-source"));
    check("layout index", !strcmp(settings::kChoices[settings::kLayoutChoice].file, "mini-screen"));
    check("Bluetooth index", !strcmp(settings::kChoices[settings::kBtChoice].file, "maintain-bt-on"));
    check("overlay index", !strcmp(settings::kChoices[settings::kOverlayChoice].file, "panel-at-start"));
    const std::string path = pkg + "audio-source";
    if (source.n != count) return 1;
    for (int i = 0; i < count; ++i) {
        check("ordered source value", !strcmp(source.values[i], values[i]));
        check("ordered menu label", !strcmp(source.shown[i], labels[i]));
        settings::choiceSet(source, i);
        check("set/get round trip", settings::choiceGet(source) == i);
        if (i == 0) {
            check("default is represented by absent file", access(path.c_str(), F_OK) != 0);
        } else {
            char actual[32] = {};
            FILE* f = fopen(path.c_str(), "rb");
            if (f) { if (!fgets(actual, sizeof(actual), f)) actual[0] = 0; fclose(f); }
            check("source written for native service", std::string(actual) == std::string(values[i]) + "\n");
        }
    }
    FILE* f = fopen(path.c_str(), "wb");
    if (!f) return 2;
    fputs("unknown\n", f); fclose(f);
    check("unknown source uses default", settings::choiceGet(source) == 0);
    settings::choiceSet(source, 0);
    check("returning to default removes file", access(path.c_str(), F_OK) != 0);
    settings::g_top = "";
    if (system(("rm -rf " + root).c_str()) != 0) return 2;
    printf("%d checks, %d failed\n", checks, failures);
    return failures != 0;
}

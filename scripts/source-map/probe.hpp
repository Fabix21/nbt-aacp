// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
#pragma once
#include <stdint.h>
#include <string.h>
#include <vector>

// DMMAudioManagement 1.0 ESource keys. These are NOT connection numbers.
static const uint8_t keys[] = {0x88, 0x6c};
static const uint32_t responseMapping = 0x80000000u;

#include "../../src/android_auto/knob/source_mapping.hpp"
using source_map::word;
using source_map::Mapping;

struct Probe {
    bool started;
    Mapping rows[2];
    unsigned rejected[2];

    Probe() : started(false), rows(), rejected() {}

    template<class Client> void start(Client& c) {
        if (started) return;
        started = true;
        if (!c.setNotification(responseMapping)) return;
        for (unsigned i=0; i<2; ++i) {
            std::vector<uint8_t> payload(4,0);
            payload[0] = keys[i];
            c.sendRequest(6, payload); // GetSourceMapping(ESource), no sink or focus
        }
    }

    bool receive(uint32_t type, uint32_t id, const uint8_t* b, unsigned n) {
        if (!started || type != 0x200 || id != responseMapping || !b || n < 4) return false;
        for (unsigned i=0; i<2; ++i) {
            if (word(b) != keys[i] || rows[i].valid) continue;
            if (!rows[i].decode(b,n)) {
                ++rejected[i];
                return false;
            }
            rows[i].valid = true;
            return rows[0].valid && rows[1].valid;
        }
        return false;
    }
};

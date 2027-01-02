// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
#pragma once
#include <stdint.h>
#include <string.h>
#include <vector>

// DMMAudioManagement 1.0 ESource keys. These are NOT connection numbers.
static const uint8_t keys[] = {0x88, 0x6c};
static const uint32_t responseMapping = 0x80000000u;

static uint32_t word(const uint8_t* b) {
    return b[0] | (uint32_t(b[1]) << 8) | (uint32_t(b[2]) << 16) | (uint32_t(b[3]) << 24);
}

struct Mapping {
    bool valid;
    unsigned kind;
    char name[49];
    uint8_t selector, most[3];

    // Accept packed fields or zero padding to a word boundary. Never guess a
    // selector from a name alone. Only short ASCII resource identifiers belong here.
    bool decode(const uint8_t* b, unsigned n) {
        if (!b || n < 8 || n > 64) return false;
        kind = word(b+4);
        if (!kind) return n == 8;
        if (kind == 1) {
            if (n != 11 && !(n == 12 && !b[11])) return false;
            memcpy(most,b+8,3);
            return true;
        }
        if (kind != 2 || n < 14) return false;
        unsigned size = word(b+8);
        if (!size || size > 48 || 12 + size >= n) return false;
        unsigned len = size - (b[11+size] == 0 ? 1 : 0);
        if (!len) return false;
        for (unsigned i=0; i<len; ++i) {
            unsigned ch = b[12+i];
            if (!((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') ||
                  (ch >= '0' && ch <= '9') || ch == '_' || ch == '-')) return false;
        }
        unsigned pos = 12 + size;
        unsigned aligned = (pos+3) & ~3u;
        if (n > aligned) {
            while (pos < aligned) if (b[pos++] != 0) return false;
        }
        if (n != pos+1 && n != ((pos+4) & ~3u)) return false;
        for (unsigned i=pos+1; i<n; ++i) if (b[i]) return false;
        memcpy(name,b+12,len);
        name[len] = 0;
        selector = b[pos];
        return true;
    }
};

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

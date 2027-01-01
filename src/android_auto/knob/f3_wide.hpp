// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
#pragma once
#include "source_mapping.hpp"

// The request and response use the same (ESource, resource) fields. Only
// reproduce the exact DSI variant observed on this unit. No MOST device writes.
namespace f3wide {
static const unsigned mapping=0x80000000u, status=0x80000002u;
struct Plan {
    std::vector<uint8_t> original;
    unsigned offset;
    bool reference;
    Plan() : offset(0), reference(false) {}
    bool observe(const uint8_t *b,unsigned n) {
        source_map::Mapping row={};
        if(!row.decode(b,n) || row.kind!=2) return false;
        const unsigned key=source_map::word(b);
        if(key==0x6c && !reference && !strcmp(row.name,"AuxInHDD1") && row.selector==2)
            reference=true;
        else if(key==0x88 && original.empty() && !strcmp(row.name,"AuxInOE1") && row.selector==1) {
            original.assign(b,b+n);
            offset=row.selectorOffset;
        } else return false;
        return true;
    }
    bool ready() const { return reference && !original.empty(); }
    std::vector<uint8_t> wide() const {
        if(!ready()) return std::vector<uint8_t>();
        std::vector<uint8_t> v=original;
        v[offset]=2;
        return v;
    }
};
static std::vector<uint8_t> query(uint8_t source) {
    std::vector<uint8_t> v(4,0);
    v[0]=source;
    return v;
}
}

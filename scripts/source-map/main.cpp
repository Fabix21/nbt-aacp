// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
#include "probe.hpp"
#include "dsi_client.hpp"
#include <pthread.h>
#include <stdio.h>
#include <unistd.h>

// Only the connection thread touches live. Publish a snapshot after each callback.
// DsiClient has a detached service thread and no close API. Keep it alive until _exit.
static Probe live, snapshot;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static nbt::DsiClient client;

static void publish() {
    pthread_mutex_lock(&lock);
    snapshot = live;
    pthread_mutex_unlock(&lock);
}

static void attached(nbt::DsiClient* c, void*) {
    live.start(*c);
    publish();
}

static void data(nbt::DsiClient*, uint32_t type, uint32_t id, uint32_t,
                 const uint8_t* b, uint32_t len, void*) {
    live.receive(type,id,b,len);
    publish();
}

int main(int argc, char** argv) {
    if (argc != 2 || strcmp(argv[1],"--read")) return 2;
    alarm(10);
    puts("NBT source map v1 | configured resources only");
    client.setQuiet(true);
    client.setCallbacks(attached,data,NULL);
    if (!client.open("DMMAudioManagement","AudioManagement",1,0)) return 3;
    Probe result;
    for (unsigned i=0; i<100; ++i) {
        usleep(50000);
        pthread_mutex_lock(&lock);
        result = snapshot;
        pthread_mutex_unlock(&lock);
        if (result.rows[0].valid && result.rows[1].valid) break;
    }
    for (unsigned i=0; i<2; ++i) {
        const Mapping& row = result.rows[i];
        printf("MAP %s ESource=0x%02X ",i ? "00FC" : "00F3",keys[i]);
        if (!row.valid) printf("unknown attached=%d rejected=%u\n",result.started,result.rejected[i]);
        else if (row.kind == 2) printf("DSI=%s selector=%u\n",row.name,row.selector);
        else if (row.kind == 1) printf("MOST=%02X/%02X/%02X\n",row.most[0],row.most[1],row.most[2]);
        else puts("tag=0");
    }
    fflush(stdout);
    _exit(result.rows[0].valid && result.rows[1].valid ? 0 : 4);
}

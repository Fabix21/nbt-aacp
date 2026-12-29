/* Peer UDP timestamps use NTP 32.32. RTSP AirTunesTime uses Unix seconds.
 * Anchor comparisons and replies use Unix microseconds.
 * Caller serializes timing RX, TX and render snapshots with g_clock. */
#ifndef CP103_CLOCK_H
#define CP103_CLOCK_H
#include <stdint.h>
struct buffered_clock {
    uint64_t token;
    int64_t sent,offset,best_offset,best_delay,last,previous;
    int picks,locked;
};
static int64_t buffered_us(uint64_t stamp)
{
    int64_t unix_seconds=(int64_t)(stamp>>32)-2208988800LL;
    return unix_seconds*1000000LL+(int64_t)(((stamp&0xffffffffULL)*1000000+0x80000000ULL)>>32);
}
static int buffered_sample(struct buffered_clock *c,uint64_t token,uint64_t t2,uint64_t t3,int64_t received)
{
    int64_t a=buffered_us(t2),b=buffered_us(t3),delay,offset,error,limit;
    if(!token || c->token!=token) return 0;
    c->token=0;
    delay=received-c->sent-(b-a);
    if(!t2 || b<a || received<c->sent || received-c->sent>250000 || delay<0 || delay>80000) return 0;
    offset=((a-c->sent)+(b-received))/2;
    if(c->locked && received-c->last>5000000) c->locked=c->picks=0;
    if(!c->picks || delay<c->best_delay){c->best_offset=offset;c->best_delay=delay;}
    if(++c->picks<2) return 0;
    c->picks=0;
    if(!c->locked) c->offset=c->best_offset;
    else {
        error=c->best_offset-c->offset;
        if(error>128000 || error< -128000) return 0;
        /* Limit phase correction to 250 us per second. */
        limit=(received-c->last)/4000;
        error/=4;
        c->offset+=error>limit?limit:error< -limit?-limit:error;
    }
    c->last=received;
    c->locked=1;
    return 1;
}
static int64_t buffered_now(struct buffered_clock *c,int64_t local)
{
    int64_t now;
    if(!c->locked || local<c->last || local-c->last>5000000) return -1;
    now=local+c->offset;
    if(now<c->previous) return c->previous;
    return c->previous=now;
}
#endif

/* No access to sysregs, shared memory or physical A2I during replay. */
#include "fc_layout.h"
static struct fc_live mock_player;
static uint32_t mock_ms;
static int mock_value, mock_stopped, mock_writes, mock_prev, mock_route;
enum scenario { OKAY, SHORT_WRITE, REFUSED, FLAP, NEW_OWNER, NEW_SESSION,
                OVERRIDE, INTERRUPTED, LOST_APAC, STALL, MISSED_REFRESH, LOST_READ };
static enum scenario mock_case;

static uint32_t fc_now(void) { return mock_ms; }
static int fc_route(void) { return mock_route; }
static int fc_cancelled(void) { return mock_stopped; }
static void fc_note(const char *fmt,...) { (void)fmt; }
static int fc_read(void) { return mock_value; }
static int fc_write(uint16_t value)
{
    mock_writes++;
    if (mock_case==REFUSED) return -1;
    mock_prev=mock_value; mock_value=value;
    return mock_case==SHORT_WRITE && value==12 ? 1 : 2;
}
static void fc_wait(unsigned ms)
{
    struct fc_live *p=&mock_player;
    mock_ms+=ms;
    if (mock_case==STALL) return;
    p->rendered_ms=mock_ms;
    p->blocks++;
    if (mock_case==FLAP && mock_ms>=2500) mock_value=12;
    if (mock_ms>5000) {
        if (mock_case==NEW_OWNER) mock_route=0;
        if (mock_case==NEW_SESSION) p->generation++;
        if (mock_case==OVERRIDE) mock_value=7;
        if (mock_case==LOST_READ) mock_value=-1;
        if (mock_case==INTERRUPTED) mock_stopped=1;
        if (mock_case==LOST_APAC) p->format=23;
    }
    if (mock_case==MISSED_REFRESH) return;
    if (fc_stereo(p,mock_ms,p->format)) p->stereo_writes++;
    else if (p->stereo_writes && !p->return_writes) p->return_writes++;
}
static int mock_run(enum scenario which,int value,unsigned fmt,int refresh)
{
    memset(&mock_player,0,sizeof mock_player);
    mock_player.busy=1; mock_player.format=fmt;
    mock_case=which; mock_value=value; mock_route=1;
    mock_ms=mock_writes=mock_prev=mock_stopped=0;
    return fc_experiment(&mock_player,refresh);
}
static int test_fc_layout(void)
{
    CHECK(!mock_run(OKAY,1,65,0) && mock_writes==2 && mock_prev==12 && mock_value==1 && mock_ms==35000);
    CHECK(!mock_run(OKAY,12,66,0) && !mock_writes && mock_ms==15000);
    CHECK(mock_run(OKAY,-1,65,0)==2 && !mock_writes);
    CHECK(mock_run(OKAY,0,65,0)==2 && !mock_writes);
    CHECK(mock_run(OKAY,1,23,0)==2 && !mock_writes);
    CHECK(mock_run(FLAP,1,65,0)==2 && !mock_writes);
    CHECK(mock_run(STALL,1,65,0)==2 && !mock_writes);
    CHECK(mock_run(REFUSED,1,65,0)==3 && mock_writes==1 && mock_value==1);
    CHECK(mock_run(SHORT_WRITE,1,65,0)==3 && mock_writes==2 && mock_value==1);
    CHECK(mock_run(OVERRIDE,1,65,0)==5 && mock_writes==1 && mock_value==7);
    CHECK(mock_run(NEW_OWNER,1,65,0)==6 && mock_writes==1);
    CHECK(mock_run(NEW_SESSION,1,65,0)==6 && mock_writes==1);
    CHECK(mock_run(LOST_READ,1,65,0)==6 && mock_writes==1);
    CHECK(mock_run(INTERRUPTED,1,65,0)==4 && mock_writes==2 && mock_value==1);
    CHECK(mock_run(LOST_APAC,1,65,0)==4 && mock_writes==2 && mock_value==1);
    CHECK(!mock_run(OKAY,-1,65,1) && !mock_writes && mock_ms==15000);
    CHECK(mock_player.stereo_writes==1 && mock_player.return_writes==1 && !mock_player.stereo_until);
    CHECK(mock_run(MISSED_REFRESH,1,65,1)==7 && !mock_writes && !mock_player.stereo_until);
    mock_player.stereo_until=80;
    CHECK(fc_stereo(&mock_player,UINT32_MAX-119,66));
    CHECK(!fc_stereo(&mock_player,UINT32_MAX-120,66));
    CHECK(!fc_stereo(&mock_player,0,23) && !fc_stereo(&mock_player,80,65));
    mock_player.busy=0;
    CHECK(!fc_stereo(&mock_player,1,65));
    puts("CP103 FC141 direct and A2I guards, cleanup and expiry OK");
    return 0;
}

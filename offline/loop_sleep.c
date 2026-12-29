/* Only linked to the isolated replay. Simulate lwIP's ephemeral port seed.
   No pairing, credentials or session keys are generated in this fixture. */
#include <time.h>
#include <unistd.h>
void sleep_ms(unsigned ms){usleep(ms*1000u);}
unsigned cp_rand32(void){
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC,&t);
    return (unsigned)t.tv_nsec;
}
void deadline_mono(struct timespec *t,unsigned ms){
    clock_gettime(CLOCK_MONOTONIC,t);
    t->tv_sec+=ms/1000;
    t->tv_nsec+=(long)(ms%1000)*1000000L;
    if(t->tv_nsec>=1000000000L){t->tv_nsec-=1000000000L;++t->tv_sec;}
}
#include <pthread.h>
void cond_init_mono(pthread_cond_t* c)
{
    pthread_condattr_t a;
    pthread_condattr_init(&a);
    pthread_condattr_setclock(&a, CLOCK_MONOTONIC);
    pthread_cond_init(c, &a);
    pthread_condattr_destroy(&a);
}
long long ms_now(void){
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC,&t);
    return 1000LL*t.tv_sec+t.tv_nsec/1000000;
}

void put32(unsigned char* p, unsigned v)
{
    p[0] = (unsigned char)(v >> 24);
    p[1] = (unsigned char)(v >> 16);
    p[2] = (unsigned char)(v >> 8);
    p[3] = (unsigned char)v;
}

unsigned get32(const unsigned char* p)
{
    return (unsigned)p[0] << 24 | (unsigned)p[1] << 16 | (unsigned)p[2] << 8 | p[3];
}

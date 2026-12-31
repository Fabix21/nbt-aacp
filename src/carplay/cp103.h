/* Experimental MainBuffered media path. One owner serializes all operations.
 * feed() consumes at most one record. Drain PCM before retrying CP103_FULL.
 * A discontinuity requires flush at a packet boundary and an APAC sync frame. */
#ifndef CP103_H
#define CP103_H
#include <stdint.h>
#include <stddef.h>
#define CP103_BYTES 21168000u
struct cp103;
struct bp;
struct cp103_session;
struct cp103_session *cp103_session_new(void);
uint64_t cp103_stream_id(const struct cp103_session *);
int cp103_start_receiver(struct cp103_session *);
int cp103_status(struct cp103_session *,unsigned *packets,unsigned *decoded);
int cp103_command(struct cp103_session *,const char *,const struct bp *,struct bp *,int64_t);
int cp103_output(struct cp103_session *,int64_t,int16_t *,size_t,unsigned *);
int airplay_buffered_output(int16_t *,size_t,int *,unsigned *);
void cp103_stop(struct cp103_session *);
void cp103_session_free(struct cp103_session *);
int cp103_negotiate(struct cp103_session *,const struct bp *request,struct bp *reply);
int cp103_info(struct cp103_session *,struct bp *info);
int cp103_listen(struct cp103_session *,const struct bp *stream,const uint8_t slots[6],struct bp *reply);
int cp103_receive(struct cp103_session *,int timeout_ms);
struct cp103 *cp103_player(struct cp103_session *);
void cp103_buffered(struct cp103 *);
int cp103_control(struct cp103 *,const char *method,const struct bp *request,struct bp *reply,int64_t now_us);
int cp103_decode_next(struct cp103 *);
int cp103_render(struct cp103 *,int64_t network_us,int16_t *out,size_t frames);
int cp103_render_output(struct cp103 *,int64_t network_us,int16_t *out,size_t frames,unsigned *format);
void cp103_render_fail(struct cp103 *,int error);
size_t cp103_pending(struct cp103 *);
unsigned cp103_switches(struct cp103 *);
struct cp103_stats {unsigned apac,apac8,aac,mask,last,requested; uint64_t late,empty,rendered,wait_total_us,wait_max_us,wait_calls;};
unsigned cp103_decoder_format(const struct cp103 *,unsigned *mask);
struct cp103_stats cp103_stats(const struct cp103 *);
int cp103_partial(struct cp103 *);
struct cp103 *cp103_setup(const struct bp *stream,const uint8_t slots[6]);
enum { CP103_MORE=0, CP103_FRAME=1, CP103_FULL=2, CP103_EOF=3,
       CP103_WIRE=-1, CP103_AUTH=-2, CP103_FORMAT=-3, CP103_DECODE=-4, CP103_STALE=-5 };
struct cp103 *cp103_open(unsigned type,unsigned format,const uint8_t key[32],const uint8_t slots[6]);
int cp103_feed(struct cp103 *,unsigned epoch,const uint8_t *,size_t,size_t *used);
unsigned cp103_epoch(struct cp103 *);
unsigned cp103_flush(struct cp103 *);
size_t cp103_pull(struct cp103 *,int16_t *interleaved8,size_t frames);
void cp103_close(struct cp103 *);
#ifdef CP103_TEST
void cp103_test_pcm(struct cp103 *,const float *,size_t);
void cp103_test_fold(struct cp103 *,const float *,size_t);
const float *cp103_last_pcm(struct cp103 *);
#endif
#endif

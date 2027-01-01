/* Replay-only synthetic prompt and voice signals. No output device. */
int replay_voice(int stage)
{
    static short b[256*8];
    unsigned i,j;
    int speech=0;
    if(stage==0){
        g_rate=MULTI_RATE;
        for(i=0;i<Q_N;i++){
            q_init(&g_q[i],"replay",4096,0);
            if(!g_q[i].buf) return 0;
        }
    }
    if(stage==1 || stage==2){
        /* Test the actual flag passed from modesChanged. */
        airplay_buffered_output(b,0,&speech,NULL);
        if(speech!=(stage==1))return 0;
    }
    if(stage==3 || stage==4){
        struct queue *q=&g_q[stage==3?Q_PROMPT:Q_VOICE];
        for(i=0;i<1024;i++)q_push(q,1000,2000);
    }
    if(stage==5) g_calls=1;
    if(stage==6) g_calls=0;
    for(i=0;i<(stage==2 || stage==6?36:4);i++){
        for(j=0;j<256*8;j++) b[j]=4000;
        mix_buffered(b,256,speech);
    }
    if(stage==6){
        for(i=0;i<Q_N;i++){free(g_q[i].buf);memset(&g_q[i],0,sizeof g_q[i]);}
    }
    for(j=2;j<8;j++){
        int expected=stage==5?0:stage==0 || stage==2 || stage==6?4000:1000;
        if((stage==3 || stage==4) && j<4)
            expected+=(j-1)*(stage==3 && g_opt.aux_source==0xfc ? 500 : 1000);
        if(b[255*8+j]!=expected)return 0;
    }
    return 1;
}

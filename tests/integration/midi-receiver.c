// Isolated ALSA destination for the optional Linux desktop regression.
#include <alsa/asoundlib.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
int main(int argc, char **argv) {
    const char *name = argc > 1 ? argv[1] : "Natterjack capture";
    snd_seq_t *seq = NULL;
    const char *opt = getenv("FB_LOOPBACK_TEST");
    const int loop = opt && strcmp(opt, "1") == 0;
    if (snd_seq_open(&seq, "default", loop ? SND_SEQ_OPEN_DUPLEX : SND_SEQ_OPEN_INPUT, 0) < 0) return 1;
    snd_seq_set_client_name(seq, name);
    int port = snd_seq_create_simple_port(seq, name,
        SND_SEQ_PORT_CAP_WRITE | SND_SEQ_PORT_CAP_SUBS_WRITE |
        (loop ? SND_SEQ_PORT_CAP_READ | SND_SEQ_PORT_CAP_SUBS_READ : 0), SND_SEQ_PORT_TYPE_APPLICATION);
    if (port < 0) return 2;
    setbuf(stdout, NULL);
    printf("destination %d:%d\n",snd_seq_client_id(seq),port);
    snd_seq_client_info_t *info;
    snd_seq_client_info_alloca(&info);
    snd_seq_event_t *e = NULL;
    while (snd_seq_event_input(seq,&e) >= 0) {
        if (loop && (e->type == SND_SEQ_EVENT_CLOCK || e->type == SND_SEQ_EVENT_START ||
                     e->type == SND_SEQ_EVENT_STOP)) {
            snd_seq_event_t out;
            snd_seq_ev_clear(&out);
            out.type = e->type;
            snd_seq_ev_set_source(&out,port);
            snd_seq_ev_set_subs(&out);
            snd_seq_ev_set_direct(&out);
            snd_seq_event_output_direct(seq,&out);
        }
        switch (e->type) {
            case SND_SEQ_EVENT_PORT_SUBSCRIBED:
                if (e->data.connect.dest.client != snd_seq_client_id(seq)) break;
                if (snd_seq_get_any_client_info(seq,e->data.connect.sender.client,info)<0) return 3;
                printf("connected %d\n",snd_seq_client_info_get_pid(info));
                break;
            case SND_SEQ_EVENT_START: puts("start"); break;
            case SND_SEQ_EVENT_STOP: puts("stop"); break;
            case SND_SEQ_EVENT_CLOCK: {
                struct timespec now;
                clock_gettime(CLOCK_MONOTONIC, &now);
                printf("clock %lld\n",(long long)now.tv_sec*1000000+now.tv_nsec/1000);
                break;
            }
            case SND_SEQ_EVENT_NOTEOFF:
            case SND_SEQ_EVENT_NOTEON:
                printf("%s %d %d %d\n",e->type==SND_SEQ_EVENT_NOTEON ? "on" : "off",
                    e->data.note.channel+1,e->data.note.note,e->data.note.velocity);
                break;
        }
    }
    snd_seq_close(seq);
}

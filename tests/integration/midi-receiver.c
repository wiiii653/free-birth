// Isolated ALSA destination for the optional Linux desktop regression.
#include <alsa/asoundlib.h>
#include <stdio.h>
#include <time.h>
int main(int argc, char **argv) {
    const char *name = argc > 1 ? argv[1] : "FreeBirth capture";
    snd_seq_t *seq = NULL;
    if (snd_seq_open(&seq, "default", SND_SEQ_OPEN_INPUT, 0) < 0) return 1;
    snd_seq_set_client_name(seq, name);
    int port = snd_seq_create_simple_port(seq, name,
        SND_SEQ_PORT_CAP_WRITE | SND_SEQ_PORT_CAP_SUBS_WRITE, SND_SEQ_PORT_TYPE_APPLICATION);
    if (port < 0) return 2;
    setbuf(stdout, NULL);
    printf("destination %d:%d\n",snd_seq_client_id(seq),port);
    snd_seq_client_info_t *info;
    snd_seq_client_info_alloca(&info);
    snd_seq_event_t *e = NULL;
    while (snd_seq_event_input(seq,&e) >= 0) {
        switch (e->type) {
            case SND_SEQ_EVENT_PORT_SUBSCRIBED:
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

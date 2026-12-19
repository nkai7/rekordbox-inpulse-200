// Stream probe --listen output through the production translator offline.
#define main platterMain
#include "../wheels.c"
#undef main

int main(void) {
    char line[4096];
    testing = 1;
    feedbackWord(0x20900d7f);
    feedbackWord(0x20910d7f);
    uint64_t now=0, due=stepAt(0);
    long distance[2] = {0}, output[2] = {0}, strokes[2] = {0};
    long residual[2] = {0};
    int down[2]={0};
    int n = 0;
    while (fgets(line,sizeof line,stdin)) {
        unsigned status, note, value;
        unsigned long long stamp;
        char tag[8];
        if (sscanf(line,"%llu %7s %x %x %x",&stamp,tag,&status,&note,&value)==5) {
            if (strcmp(tag,"in")) continue;
            now=stamp*1000ULL;
        } else if(sscanf(line,"%llu %x %x %x",&stamp,&status,&note,&value)==4) {
            now=stamp*1000ULL;
        } else if(sscanf(line,"%x %x %x",&status,&note,&value)==3) {
            now+=REPORT_NS;
        } else continue;
        if (status>255 || note>127 || value>127) continue;
        if(due<now && (decks[0].ticks || decks[1].ticks)) due=stepAt(due);
        if ((status==0xb1 || status==0xb2) && note==10) {
            n++;
            int d=status-0xb1;
            int delta=value<64 ? (int)value : (int)value-128;
            distance[d]+=delta;
            if(decks[d].finger) residual[d]+=7*delta;
        }
        if ((status==0x91 || status==0x92) && note==8 && value) strokes[status-0x91]++;
        if ((status==0x91 || status==0x92) && note==3) continue;
        receive(0x20000000|(status<<16)|(note<<8)|value);
        due=stepAt(now);
        for(int i=0;i<packetCount;i++) {
            Byte *p=packets[i];
            if (p[0]==0xb0 || p[0]==0xb1) {
                assert(p[2]<=127);
                if(p[1]==0x22) {
                    int d=p[0]-0xb0;
                    assert(down[d]);
                    output[d]+=(int)p[2]-64;
                    residual[d]-=4*((int)p[2]-64);
                }
            } else {
                assert((p[0]==0x90 || p[0]==0x91) &&
                       (p[1]==0x36 || p[1]==0x11 || p[1]==0x4d));
                if (p[1]==0x36) down[p[0]-0x90]=!!p[2];
            }
        }
        for(int d=0;d<2;d++) {
            // The fraction is reset on switching between bend, search and scratch.
            if (decks[d].cc!=0x22 || !decks[d].ticks) assert(labs(residual[d])<=2);
            if (decks[d].cc!=0x22) residual[d]=0;
            assert(down[d]==decks[d].touching);
        }
        packetCount=0;
    }
    for(int d=0;d<2;d++) {
        printf("Deck %d: %ld strokes, %+ld net input, %+ld net scratch, touch %d\n",d+1,strokes[d],distance[d],output[d],decks[d].touching);
        release(d);
        assert(!decks[d].touching);
    }
    assert(n>0);
    printf("%d face ticks replayed without audio output.\n",n);
    return 0;
}

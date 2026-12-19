// MIDI monitor. Startup only sets cue monitoring when both decks are idle.
#include <CoreFoundation/CoreFoundation.h>
#include <CoreMIDI/CoreMIDI.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <poll.h>
#include <assert.h>

static atomic_int cue[3], playing[2];
static MIDIEndpointRef source;
static void feedback(const MIDIPacketList *list, void *ctx, void *ref) {
    (void)ctx; (void)ref;
    const MIDIPacket *p=list->packet;
    for(UInt32 i=0;i<list->numPackets;i++,p=MIDIPacketNext(p)) {
        for(unsigned j=0;j+2<p->length;j+=3) {
            const Byte *m=p->data+j;
            int ch=m[0]&15, type=m[0]>>4, on=type==9 && m[2];
            if(type==9 || type==8) {
                if(ch<2 && m[1]==0x54) cue[ch]=on;
                if(ch==6 && m[1]==0x63) cue[2]=on;
                if(ch<2 && m[1]==0x6e) playing[ch]=on;
            }
            printf("feedback %02x %02x %02x\n",m[0],m[1],m[2]);
        }
    }
    fflush(stdout);
}

static void sendValue(Byte status,Byte param,Byte value) {
    MIDIPacketList packets;
    MIDIPacket *p=MIDIPacketListInit(&packets);
    Byte data[3]={status,param,value};
    if(!MIDIPacketListAdd(&packets,sizeof packets,p,0,3,data) || MIDIReceived(source,&packets))
        fprintf(stderr,"MIDI send failed\n");
    CFRunLoopRunInMode(kCFRunLoopDefaultMode,.09,false);
}
static void selectCue(int i, int target) {
    if(cue[i]<0 || cue[i]==target) return;
    Byte status=i<2?0x90+i:0x96, param=i<2?0x54:0x63;
    sendValue(status,param,127);
    sendValue(status,param,0);
}
static int ready(void) {
    return cue[0]>=0 && cue[1]>=0 && cue[2]>=0 && playing[0]>=0 && playing[1]>=0;
}
static int maySetCue(void) {
    return ready() && !playing[0] && !playing[1];
}
static int setupCue(void) {
    if (!maySetCue()) return 0;
    sendValue(0xb6,0x0c,0);
    if (maySetCue()) selectCue(2,0);
    for (int i=0; i<20 && cue[2]; i++)
        CFRunLoopRunInMode(kCFRunLoopDefaultMode,.05,false);
    return cue[2] ? 2 : 0;
}
static int simulate(void) {
    assert(!maySetCue());
    // Feed the messages received on connection, in their observed order.
    Byte initial[]={0x90,0x6e,0, 0x91,0x6e,0, 0x90,0x54,0, 0x91,0x54,0, 0x96,0x63,127};
    MIDIPacketList packets;
    MIDIPacket *p=MIDIPacketListInit(&packets);
    assert(MIDIPacketListAdd(&packets,sizeof packets,p,0,sizeof initial,initial));
    feedback(&packets,NULL,NULL);
    assert(maySetCue() && cue[2]==1);
    for(int i=0;i<2;i++) {
        playing[i]=1;
        assert(!maySetCue());
        playing[i]=0;
    }
    cue[2]=0;
    selectCue(2,0);
    assert(cue[2]==0);
    return 0;
}
int main(int argc, char **argv) {
    MIDIClientRef client;
    MIDIEndpointRef dest;
    for(int i=0;i<3;i++) cue[i]=-1;
    playing[0]=playing[1]=-1;
    if(argc==2 && !strcmp(argv[1],"--test")) return simulate();
    CFStringRef name=CFSTR("Inpulse Monitor");
    if(MIDIClientCreate(name,NULL,NULL,&client) ||
       MIDIDestinationCreate(client,name,feedback,NULL,&dest) ||
       MIDISourceCreate(client,name,&source)) return 1;
    if(argc==2 && (!strcmp(argv[1],"--startup") || !strcmp(argv[1],"--status"))) {
        for(int i=0;i<400 && !ready();i++) CFRunLoopRunInMode(kCFRunLoopDefaultMode,.1,false);
        CFRunLoopRunInMode(kCFRunLoopDefaultMode,.4,false);
        int result=ready()?0:2;
        if(!result && !strcmp(argv[1],"--startup")) result=setupCue();
        printf("Cue L=%d R=%d master=%d, playback L=%d R=%d\n",
               cue[0],cue[1],cue[2],playing[0],playing[1]);
        MIDIClientDispose(client);
        return result;
    }
    char cmd[40];
    struct pollfd fd={.fd=0,.events=POLLIN};
    for(int i=0;i<1200;i++) {
        CFRunLoopRunInMode(kCFRunLoopDefaultMode,.1,false);
        if(poll(&fd,1,0)<=0) continue;
        if(!fgets(cmd,sizeof cmd,stdin) || !strcmp(cmd,"quit\n")) break;
        if(!strcmp(cmd,"cue\n") && cue[0]>=0 && cue[1]>=0) {
            sendValue(0xb6,0x0c,0);
            selectCue(2,0);
        }
        if(!strcmp(cmd,"right\n") && cue[0]>=0 && cue[1]>=0) {
            selectCue(0,0);
            selectCue(1,1);
        }
        if(!strcmp(cmd,"low\n") && cue[0]>=0 && cue[1]>=0)
            sendValue(0xb6,0x0d,32);
        printf("Cue L=%d R=%d master=%d, playback L=%d R=%d\n",
            cue[0],cue[1],cue[2],playing[0],playing[1]);
        fflush(stdout);
    }
    MIDIClientDispose(client);
    return 0;
}

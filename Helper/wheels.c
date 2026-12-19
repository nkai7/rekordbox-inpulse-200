// Hercules Inpulse 200 -> rekordbox's built-in SX platter protocol.
// No deck transport, audio processing, license checks or controller drivers.
#include "device.h"
#include <signal.h>
#include <stdatomic.h>
#include <stdint.h>
#include <unistd.h>
#include <assert.h>
#include <time.h>

static volatile sig_atomic_t stopping;
static MIDIEndpointRef bridge, lights;
static MIDIPortRef leds;
static int trace, testing;
static int sensitivity = 100;  // percentage of nominal scratch travel
// The two full turns measured 506 and 504 net ticks. Match hand travel
// near the edge: (2048 / 505) * (90 / 206) ~= 1.77 SX ticks per tick.
// Scratch is distance based. A nudge is a temporary speed correction.
// At one message per hardware tick, rekordbox can be processing old
// movements long after release. Aggregate distance at 250 Hz per deck.
enum { SCALE=400, BEND_STEP=16*SCALE, MAX_BEND=28, REPORT_NS=4000000 };
static void stop(int sig) { (void)sig; stopping = 1; }

typedef struct {
    int vinyl, finger, touching, key, shift;
    int cc, ticks, fraction;
    int outNote, direction, coasting;
    uint64_t lastTurn, nextReport;
} Deck;
static Deck decks[2];
static atomic_int feedback[2], feedbackCount, looping[2], loopLamp[2];
static atomic_int overflow;
static atomic_uint head, tail;
static CFRunLoopRef worker;
static CFRunLoopSourceRef pending;

// Keep the CoreMIDI callback short. The run loop owns deck state and sending.
static void ready(void *info) { (void)info; }
static void wakeWorker(void) {
    CFRunLoopSourceSignal(pending);
    CFRunLoopWakeUp(worker);
}
enum { SIZE = 4096 };
static UInt32 queue[SIZE];
static int packetCount, lampCount;
static Byte packets[256][3], lamps[64][3];

static void send3(int lamp, Byte status, Byte number, Byte value) {
    Byte message[] = {status,number,value};
    if (testing) {
        if (lamp) {
            assert(lampCount < 64);
            memcpy(lamps[lampCount++],message,3);
        } else {
            assert(packetCount < 256);
            memcpy(packets[packetCount++],message,3);
        }
        return;
    }
    MIDIPacketList list;
    MIDIPacket *p = MIDIPacketListInit(&list);
    if (!MIDIPacketListAdd(&list,sizeof list,p,0,3,message)) exit(1);
    OSStatus statusCode = lamp ? MIDISend(leds,lights,&list) : MIDIReceived(bridge,&list);
    if (statusCode) {
        fprintf(stderr, "MIDI error %d\n", (int)statusCode);
        stopping = 1;
    }
}

static void lamp(int d) {
    send3(1,0x91+d,3,decks[d].vinyl ? 127 : 0);
    if (trace) fprintf(stderr,"Deck %d: Vinyl %s\n",d+1,decks[d].vinyl ? "on":"off");
}

// Accumulate physical ticks, retaining fractional movement independently on each
// deck. A short stroke followed by its reverse must cancel without drift.
static void flush(int d) {
    Deck *deck = &decks[d];
    int total = deck->fraction + deck->ticks;
    // Nearest tick, with a consistent tie rule in either direction. Retain
    // [-0.5, 0.5) so even one rim tick registers and reversals cancel exactly.
    int centered = total + SCALE/2;
    int amount = centered<0 ? (centered-(SCALE-1))/SCALE : centered/SCALE;
    deck->fraction = total - amount*SCALE;
    deck->ticks = 0;
    // A single tick needs a usable bend at slow hand speeds. On this
    // setup +/-1 barely moved the beat and +/-16 gave about +/-10%.
    // Fast turns saturate in one report. Never queue the excess as travel.
    if (deck->cc==0x21 || deck->cc==0x23) {
        if (amount>MAX_BEND) amount=MAX_BEND;
        if (amount< -MAX_BEND) amount=-MAX_BEND;
    }
    while (amount) {
        int chunk = amount > 63 ? 63 : (amount < -63 ? -63 : amount);
        send3(0,0xb0+d,deck->cc,64+chunk);
        amount -= chunk;
    }
}

static void touch(int d, int active) {
    Deck *deck = &decks[d];
    if (active == deck->touching) return;
    flush(d);
    // End the final scratch with a zero-speed sample, then lift the needle.
    if (!active) send3(0,0xb0+d,0x22,64);
    deck->touching = active;
    send3(0,0x90+d,0x36,active ? 127 : 0);
    if (trace) fprintf(stderr,"Deck %d: %s\n",d+1,active ? "touch":"release");
}
static void setMode(int d,int enabled) {
    Deck *deck = &decks[d];
    if (enabled != deck->vinyl) {
        flush(d);
        deck->vinyl = enabled;
        touch(d,enabled && deck->finger && !deck->shift);
    }
    lamp(d);
}

static void process(UInt32 msg, uint64_t now) {
    unsigned status = (msg >> 16) & 255;
    unsigned key = (msg >> 8) & 255, value = msg & 255;
    unsigned channel = status & 15, kind = status >> 4;
    if ((msg >> 28) != 2 || value > 127) return;
    if (channel != 1 && channel != 2 && channel != 4 && channel != 5) return;
    int shifted = channel >= 4;
    int d = channel - (shifted ? 4 : 1);
    Deck *deck = &decks[d];
    if (kind == 8 || kind == 9) {
        int pressed = kind == 9 && value;
        if (key == 10 && (!shifted || !pressed)) {
            // Remember the selected command until up, even if feedback changes.
            if (pressed && !deck->outNote) {
                deck->outNote = looping[d] ? 0x4d : 0x11;
                send3(0,0x90+d,deck->outNote,127);
            } else if (!pressed && deck->outNote) {
                send3(0,0x90+d,deck->outNote,0);
                deck->outNote=0;
            }
        } else if (key == 3 && (!shifted || !pressed)) {
            if (pressed == deck->key) return;
            deck->key = pressed;
            if (pressed) {
                flush(d);
                touch(d,0);
                send3(0,0x90+d,0x17,127);
                setMode(d,!deck->vinyl);
            } else send3(0,0x90+d,0x17,0);
        } else if (key == 8) {
            deck->coasting = !pressed && deck->touching ? deck->direction : 0;
            if (pressed) deck->direction=0;
            deck->finger = pressed;
            touch(d,pressed && deck->vinyl && !shifted && !deck->shift);
        } else if (key == 4) {
            deck->shift = pressed;
            touch(d,!pressed && deck->finger && deck->vinyl);
        }
        return;
    }
    if (kind != 11 || (key != 9 && key != 10) || !value) return;
    int delta = value < 64 ? (int)value : (int)value - 128;
    int face = key == 10;
    // After a finger lifts, the same physical motion continues as rim CC 09.
    // Drop that uninterrupted tail only. Any new touch, reversal or fresh rim
    // stroke takes effect immediately, without delaying a new gesture.
    int direction=delta>0 ? 1 : -1;
    if (!shifted && deck->vinyl && !deck->finger) {
        if (face) return;
        if (deck->coasting==direction && now-deck->lastTurn<20000000ULL) {
            deck->lastTurn=now;
            return;
        }
    }
    deck->coasting=0;
    deck->lastTurn=now;
    deck->direction=direction;
    // Shift also uses a distance-based message, never a held fast-forward button.
    int cc = shifted ? 0x1f : !face ? 0x21 : deck->vinyl ? 0x22 : 0x23;
    if (cc != deck->cc) {
        flush(d);
        deck->fraction = 0;
        deck->nextReport = 0;
    }
    deck->cc = cc;
    if (deck->touching && cc != 0x22) touch(d,0);
    if (cc == 0x22 && deck->finger) touch(d,1);
    // Shift search has a much higher gain in rekordbox. Keep it at half scale.
    if(cc==0x21 || cc==0x23) {
        deck->ticks += delta*BEND_STEP;
    } else {
        deck->ticks += delta*(cc==0x22 ? 7*sensitivity : 2*sensitivity);
    }
}

static void receive(UInt32 msg) {
    unsigned h = head;
    if (h-tail == SIZE) { overflow = 1; return; }
    queue[h % SIZE] = msg;
    head = h+1;
}
static void feedbackWord(UInt32 msg) {
    if ((msg >> 28) != 2) return;
    feedbackCount++;
    unsigned status = (msg >> 16) & 255, key = (msg >> 8) & 255;
    if ((status & 15)>1) return;
    if (key==0x14 && (status & 0xe0)==0x80) {
        // AutoLoop lights for manual and automatic loops. ReloopExit stays
        // illuminated after exit, so it cannot tell us whether a loop is active.
        int d=status&1;
        looping[d]=((status & 0xf0)==0x90 && (msg&127)) ? 1 : 0;
        loopLamp[d]=1;
        return;
    }
    if (key != 0x0d) return;
    if ((status & 0xf0) == 0x80 || (status & 0xf0) == 0x90)
        feedback[status & 1] = ((status & 0xf0) == 0x90 && (msg & 127)) ? 2 : 1;
}
static void unpack(const MIDIEventList *list, void (*fn)(UInt32)) {
    static const Byte words[] = {1,1,1,2,2,4,1,1,2,2,2,3,3,4,4,4};
    const MIDIEventPacket *p = list->packet;
    for (UInt32 i = 0; i < list->numPackets; ++i,p=MIDIEventPacketNext(p))
        for (UInt32 j=0; j<p->wordCount; j+=words[p->words[j]>>28]) fn(p->words[j]);
}

static void release(int d) {
    touch(d,0);
    if (decks[d].key) send3(0,0x90+d,0x17,0);
    if (decks[d].outNote) send3(0,0x90+d,decks[d].outNote,0);
    decks[d].outNote=decks[d].coasting=0;
    decks[d].key = decks[d].finger = decks[d].shift = 0;
    decks[d].fraction = decks[d].ticks = 0;
}

// Touch and release still bypass the clock. A release flushes the final
// distance before the zero and note-off, leaving no queued motion behind.
static uint64_t stepAt(uint64_t now) {
    if (atomic_exchange(&overflow,0)) {
        tail=head;
        release(0); release(1);
    }
    for (int d=0;d<2;d++) {
        if (atomic_exchange(&loopLamp[d],0))
            send3(1,0x91+d,0x0a,looping[d]?127:0);
        int state = atomic_exchange(&feedback[d],0);
        if (state) setMode(d,state==2);
    }
    unsigned h=head;
    while (tail != h) {
        process(queue[tail%SIZE], now);
        ++tail;
    }
    uint64_t next=now+50000000ULL;
    for (int d=0; d<2; ++d) {
        Deck *deck=&decks[d];
        if (!deck->ticks) continue;
        if (now>=deck->nextReport) {
            flush(d);
            deck->nextReport=now+REPORT_NS;
        } else if (deck->nextReport<next) next=deck->nextReport;
    }
    return next;
}

static uint64_t step(void) {
    return stepAt(clock_gettime_nsec_np(CLOCK_UPTIME_RAW));
}

static int hasPort(CFStringRef name) {
    for (ItemCount i=0;i<MIDIGetNumberOfSources();i++) {
        CFStringRef other = NULL;
        if (MIDIObjectGetStringProperty(MIDIGetSource(i),kMIDIPropertyName,&other) || !other) continue;
        int same = CFEqual(name,other);
        CFRelease(other);
        if (same) return 1;
    }
    return 0;
}

#ifdef TEST_PLATTER
#include "tests/platter.h"
#endif

int main(int argc, char **argv) {
#ifdef TEST_PLATTER
    if (argc==2 && !strcmp(argv[1],"--test")) return runTests();
#endif
    trace = argc==2 && !strcmp(argv[1],"--trace");
    const char *gain=getenv("INPULSE_SCRATCH_PERCENT");
    if (gain) {
        char *end;
        long ratio=strtol(gain,&end,10);
        if (*end || ratio<10 || ratio>300) {
            fprintf(stderr,"Set scratch sensitivity between 10 and 300.\n");
            return 1;
        }
        sensitivity=(int)ratio;
    }
    signal(SIGINT,stop); signal(SIGTERM,stop); signal(SIGHUP,stop);
    MIDIClientRef client;
    MIDIEndpointRef dst;
    MIDIPortRef input;
    CFStringRef name=CFSTR("PIONEER DDJ-SX");
    check(MIDIClientCreate(CFSTR("Inpulse platter bridge"),NULL,NULL,&client),"CoreMIDI");
    if (hasPort(name)) {
        fprintf(stderr,"An SX port is already active. Close the other helper or disconnect that unit first.\n");
        return 1;
    }
    MIDIEndpointRef src=endpoint(0);
    lights=endpoint(1);
    if (!src || !lights) {
        fprintf(stderr,"Plug in the Inpulse 200 first.\n");
        return 1;
    }
    check(MIDIOutputPortCreate(client,CFSTR("Vinyl LEDs"),&leds),"LED port");
    worker=CFRunLoopGetCurrent();
    CFRunLoopSourceContext context={.perform=ready};
    pending=CFRunLoopSourceCreate(NULL,0,&context);
    if(!pending) return 1;
    CFRunLoopAddSource(worker,pending,kCFRunLoopDefaultMode);
    check(MIDIDestinationCreateWithProtocol(client,name,kMIDIProtocol_1_0,&dst,
        ^(const MIDIEventList *list,void *conn){
            (void)conn;
            unpack(list,feedbackWord);
            if(feedback[0]||feedback[1]||loopLamp[0]||loopLamp[1]) wakeWorker();
        }),"Feedback");
    check(MIDISourceCreate(client,name,&bridge),"Platter output");
    check(MIDIInputPortCreateWithProtocol(client,CFSTR("Wheel input"),kMIDIProtocol_1_0,&input,
        ^(const MIDIEventList *list,void *conn){(void)conn;unpack(list,receive);wakeWorker();}),"Wheel input");
    check(MIDIPortConnectSource(input,src,NULL),"Inpulse connection");
    printf("Inpulse 200 connected. Vinyl on for scratch (%d%%), off for nudge.\n", sensitivity);
    fflush(stdout);
    lamp(0); lamp(1);
    int reported=0;
    uint64_t nextCheck=0;
    while (!stopping) {
        uint64_t next=step();
        if (!reported && feedbackCount) {
            puts("Received rekordbox feedback.");
            fflush(stdout);
            reported=1;
        }
        uint64_t now=clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
        if (now>=nextCheck) {
            if (endpoint(0)!=src || endpoint(1)!=lights) break;
            nextCheck=now+500000000ULL;
        }
        // A pending signal also wakes a wait if it arrived between step() and here.
        now=clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
        if (next>now) CFRunLoopRunInMode(kCFRunLoopDefaultMode,(next-now)*1e-9,true);
    }
    MIDIPortDisconnectSource(input,src);
    release(0); release(1);
    if (endpoint(1)==lights) {setMode(0,0);setMode(1,0);}
    usleep(20000);
    MIDIClientDispose(client);
    CFRunLoopRemoveSource(worker,pending,kCFRunLoopDefaultMode);
    CFRelease(pending);
    return 0;
}

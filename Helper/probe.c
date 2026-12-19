// Ask the attached controller for its identity or its current slider positions.
// No changes to firmware, LEDs, audio levels or rekordbox files.
#include "device.h"
#include <stdatomic.h>
#include <unistd.h>
#include <time.h>
static int timing;

static atomic_int identified;
static atomic_uint statusCount;
static void readPackets(const MIDIPacketList *list, void *ctx, void *source) {
    (void)ctx;
    (void)source;
    static const Byte id[] = {0xf0,0x7e,0x7f,0x06,0x02,0x00,0x01,0x4e,0x02,0x00,0x19,0x00};
    const MIDIPacket *p = &list->packet[0];
    for (UInt32 i = 0; i < list->numPackets; i++, p = MIDIPacketNext(p)) {
        if (timing) printf("%llu ",clock_gettime_nsec_np(CLOCK_UPTIME_RAW)/1000ULL);
        if (p->length >= sizeof(id) && !memcmp(p->data, id, sizeof(id))) identified = 1;
        for (unsigned j = 0; j < p->length; j++) {
            if ((p->data[j] & 0xf0) == 0xb0) statusCount++;
            printf("%02X%c", p->data[j], (j+1 == p->length) ? '\n' : ' ');
        }
    }
    fflush(stdout);
}

static void query(MIDIPortRef port, MIDIEndpointRef device, const Byte *msg, int size) {
    MIDIPacketList packets;
    MIDIPacket *start = MIDIPacketListInit(&packets);
    if (!MIDIPacketListAdd(&packets, sizeof packets, start, 0, size, msg)) exit(1);
    check(MIDISend(port, device, &packets), "Sending query");
}

int main(int argc, char **argv) {
    timing = argc>1 && !strcmp(argv[1],"--timing");
    MIDIClientRef client;
    MIDIPortRef input, output;
    check(MIDIClientCreate(CFSTR("Inpulse check"), NULL, NULL, &client), "Opening CoreMIDI");
    MIDIEndpointRef src = endpoint(0), dst = endpoint(1);
    if (!src || !dst) {
        fprintf(stderr, "No online MIDI pair for %s. Check USB.\n", controller);
        return 1;
    }
    check(MIDIInputPortCreate(client, CFSTR("Read"), readPackets, NULL, &input), "Input port");
    check(MIDIOutputPortCreate(client, CFSTR("Ask"), &output), "Output port");
    check(MIDIPortConnectSource(input, src, NULL), "Connecting");
    printf("%s connected\n", controller);
    const Byte identity[] = {0xf0,0x7e,0x7f,0x06,0x01,0xf7};
    query(output, dst, identity, sizeof identity);
    for (int n = 0; n < 100 && !identified; n++) usleep(10000);
    if (!identified) {
        fprintf(stderr, "No matching Hercules identity reply.\n");
        return 2;
    }
    if (argc > 1 && !strcmp(argv[1], "--state")) {
        const Byte state[] = {0xb0,0x7f,0x7f};
        query(output, dst, state, sizeof state);
        usleep(400000);
        if (!statusCount) return 3;
    }
    if (argc > 1 && !strcmp(argv[1], "--listen")) sleep(30);
    if(timing) sleep(240);
    MIDIClientDispose(client);
    return 0;
}

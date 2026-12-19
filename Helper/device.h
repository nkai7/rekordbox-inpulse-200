#pragma once
#include <CoreMIDI/CoreMIDI.h>
#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *const controller = "DJControl Inpulse 200";

static void check(OSStatus result, const char *what) {
    if (result) {
        fprintf(stderr, "%s failed (CoreMIDI %d).\n", what, (int)result);
        exit(1);
    }
}

// Match the original model exactly. Only use the physical USB entity.
static MIDIEndpointRef endpoint(int output) {
    MIDIEndpointRef found = 0;
    ItemCount n = output ? MIDIGetNumberOfDestinations() : MIDIGetNumberOfSources();
    for (ItemCount i = 0; i < n; i++) {
        MIDIEndpointRef ep = output ? MIDIGetDestination(i) : MIDIGetSource(i);
        MIDIEntityRef entity = 0;
        MIDIDeviceRef device = 0;
        SInt32 offline = 0;
        if (MIDIEndpointGetEntity(ep, &entity) || !entity ||
            MIDIEntityGetDevice(entity, &device) || !device) continue;
        MIDIObjectGetIntegerProperty(device, kMIDIPropertyOffline, &offline);
        if (offline) continue;
        CFStringRef name = NULL;
        if (MIDIObjectGetStringProperty(device, kMIDIPropertyName, &name) || !name) continue;
        char buf[256];
        int matches = CFStringGetCString(name, buf, sizeof buf, kCFStringEncodingUTF8)
                      && strcmp(buf, controller) == 0;
        CFRelease(name);
        if (matches) {
            if (found) {
                fprintf(stderr, "Connect just one Inpulse 200.\n");
                exit(1);
            }
            found = ep;
        }
    }
    return found;
}

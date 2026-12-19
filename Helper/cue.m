// A selectable Core Audio aggregate. No routing changes to the default output.
#import <Foundation/Foundation.h>
#import <CoreAudio/CoreAudio.h>

static NSString *const profile = @"Inpulse Cue";
static NSString *const profileID = @"local.inpulse200.mac-and-cue.v1";

static NSData *property(AudioObjectID device, AudioObjectPropertySelector key, AudioObjectPropertyScope scope) {
    AudioObjectPropertyAddress address={key,scope,kAudioObjectPropertyElementMain};
    UInt32 size=0;
    if (AudioObjectGetPropertyDataSize(device,&address,0,NULL,&size) || !size) return nil;
    NSMutableData *storage=[NSMutableData dataWithLength:size];
    if (AudioObjectGetPropertyData(device,&address,0,NULL,&size,storage.mutableBytes)) return nil;
    return storage;
}
static NSString *stringValue(AudioObjectID device, AudioObjectPropertySelector key) {
    CFStringRef value=NULL;
    NSData *data=property(device,key,kAudioObjectPropertyScopeGlobal);
    if (data.length != sizeof(value)) return nil;
    [data getBytes:&value length:sizeof(value)];
    return CFBridgingRelease(value);
}
static UInt32 number(AudioObjectID device,AudioObjectPropertySelector key) {
    UInt32 value=0;
    NSData *data=property(device,key,kAudioObjectPropertyScopeGlobal);
    if (data.length==sizeof(value)) [data getBytes:&value length:sizeof(value)];
    return value;
}
static double rate(AudioObjectID device) {
    double value=0;
    NSData *data=property(device,kAudioDevicePropertyNominalSampleRate,kAudioObjectPropertyScopeGlobal);
    if (data.length==sizeof(value)) [data getBytes:&value length:sizeof(value)];
    return value;
}
static int outputs(AudioObjectID device) {
    NSData *data=property(device,kAudioDevicePropertyStreamConfiguration,kAudioObjectPropertyScopeOutput);
    const AudioBufferList *list=data.bytes;
    if (!list) return 0;
    int count=0;
    for(UInt32 i=0;i<list->mNumberBuffers;i++) count+=list->mBuffers[i].mNumberChannels;
    return count;
}
// Read only the routing metadata of the requested process, never its audio.
static int activeOutput(AudioDeviceID aggregate, int pid) {
    if (@available(macOS 14.2, *)) {
        NSData *data=property(kAudioObjectSystemObject,kAudioHardwarePropertyProcessObjectList,kAudioObjectPropertyScopeGlobal);
        const AudioObjectID *objects=data.bytes;
        for (size_t i=0;i<data.length/sizeof(*objects);++i) {
            AudioObjectID p=objects[i];
            if ((int)number(p,kAudioProcessPropertyPID)!=pid) continue;
            UInt32 running=number(p,kAudioProcessPropertyIsRunningOutput);
            NSData *out=property(p,kAudioProcessPropertyDevices,kAudioObjectPropertyScopeOutput);
            const AudioDeviceID *ids=out.bytes;
            // Core Audio may list an aggregate's physical members for this PID.
            NSData *parts=property(aggregate,kAudioAggregateDevicePropertyActiveSubDeviceList,kAudioObjectPropertyScopeGlobal);
            const AudioDeviceID *members=parts.bytes;
            unsigned matched=0;
            int found=0;
            for (size_t j=0;j<out.length/sizeof(*ids);++j) {
                printf("PID %d output: %s (active=%u)\n",pid,stringValue(ids[j],kAudioObjectPropertyName).UTF8String,running);
                if(ids[j]==aggregate) found=1;
                if(parts.length==2*sizeof(*members)) {
                    if(ids[j]==members[0]) matched|=1;
                    if(ids[j]==members[1]) matched|=2;
                }
            }
            if (found && running) return 0;
            if (matched==3 && running) {
                printf("Both output devices active for PID %d. Aggregate running: %u\n",
                       pid,number(aggregate,kAudioDevicePropertyDeviceIsRunningSomewhere));
                return 0;
            }
        }
    }
    fprintf(stderr,"No active Inpulse Cue output for this process.\n");
    return 3;
}
static int verify(AudioDeviceID device, NSString *mac, NSString *deck) {
    if (outputs(device)!=6) return 0;
    NSData *data=property(device,kAudioAggregateDevicePropertyActiveSubDeviceList,kAudioObjectPropertyScopeGlobal);
    if(data.length!=2*sizeof(AudioDeviceID)) return 0;
    const AudioDeviceID *ids=data.bytes;
    if(![stringValue(ids[0],kAudioDevicePropertyDeviceUID) isEqual:mac] ||
       ![stringValue(ids[1],kAudioDevicePropertyDeviceUID) isEqual:deck]) return 0;
    if (![stringValue(device,kAudioAggregateDevicePropertyMainSubDevice) isEqual:mac]) return 0;
    if (outputs(ids[0])!=2 || outputs(ids[1])!=4) return 0;
    NSData *desc=property(device,kAudioAggregateDevicePropertyComposition,kAudioObjectPropertyScopeGlobal);
    if (desc.length!=sizeof(CFDictionaryRef)) return 0;
    NSDictionary *spec=CFBridgingRelease(*(CFDictionaryRef *)desc.bytes);
    NSArray *parts=spec[@kAudioAggregateDeviceSubDeviceListKey];
    if(parts.count!=2 || ![parts[1][@"drift"] intValue] || ![parts[1][@"uid"] isEqual:deck]) return 0;
    AudioObjectPropertyAddress drift={kAudioSubDevicePropertyDriftCompensation,kAudioObjectPropertyScopeGlobal,0};
    if(number(ids[1],kAudioObjectPropertyClass)==kAudioSubDeviceClassID &&
        AudioObjectHasProperty(ids[1],&drift) && !number(ids[1],drift.mSelector)) return 0;
    return 1;
}

int main(int argc,char **argv) {
    @autoreleasepool {
        AudioDeviceID speakers=0,controller=0,aggregate=0;
        const AudioObjectID sys=kAudioObjectSystemObject;
        AudioDeviceID initial=number(sys,kAudioHardwarePropertyDefaultOutputDevice);
        NSData *list=property(sys,kAudioHardwarePropertyDevices,kAudioObjectPropertyScopeGlobal);
        const AudioDeviceID *devices=list.bytes;
        for(size_t i=0;i<list.length/sizeof(AudioDeviceID);i++) {
            AudioDeviceID d=devices[i];
            NSString *name=stringValue(d,kAudioObjectPropertyName);
            if ([stringValue(d,kAudioDevicePropertyDeviceUID) isEqual:profileID]) aggregate=d;
            else if ([name isEqual:profile]) {
                fprintf(stderr,"A different Inpulse Cue already exists. Leaving it alone.\n");
                return 1;
            }
            if ([name isEqual:@"DJControl Inpulse 200"] && outputs(d)==4) controller=d;
            if (number(d,kAudioDevicePropertyTransportType)==kAudioDeviceTransportTypeBuiltIn &&
                outputs(d)==2 && [name containsString:@"MacBook"] &&
                ([name containsString:@"Lautsprecher"] || [name containsString:@"Speakers"])) speakers=d;
        }
        if(!controller || !speakers || !rate(speakers) || rate(controller)!=rate(speakers)) {
            fprintf(stderr,"Connect the Inpulse 200 and use the same sample rate as the built-in speakers.\n");
            return 1;
        }
        NSString *mac=stringValue(speakers,kAudioDevicePropertyDeviceUID);
        NSString *deck=stringValue(controller,kAudioDevicePropertyDeviceUID);
        if(!mac || !deck) return 1;
        printf("MacBook speakers 2 channels, Inpulse 200 4 channels, %.0f Hz\n",rate(speakers));
        if (!aggregate && argc==2 && !strcmp(argv[1],"--create")) {
            NSDictionary *spec=@{
                @kAudioAggregateDeviceNameKey:profile,
                @kAudioAggregateDeviceUIDKey:profileID,
                @kAudioAggregateDeviceMainSubDeviceKey:mac,
                @kAudioAggregateDeviceIsStackedKey:@0,
                @kAudioAggregateDeviceIsPrivateKey:@0,
                @kAudioAggregateDeviceSubDeviceListKey:@[
                    @{@kAudioSubDeviceUIDKey:mac,@kAudioSubDeviceDriftCompensationKey:@0},
                    @{@kAudioSubDeviceUIDKey:deck,@kAudioSubDeviceDriftCompensationKey:@1}
                ]
            };
            OSStatus result=AudioHardwareCreateAggregateDevice((__bridge CFDictionaryRef)spec,&aggregate);
            if(result) {fprintf(stderr,"Could not create audio device (%d).\n",(int)result); return 1;}
        }
        if (!aggregate) {puts("Inpulse Cue is not installed.");return 2;}
        NSData *subs=property(aggregate,kAudioAggregateDevicePropertyActiveSubDeviceList,kAudioObjectPropertyScopeGlobal);
        const AudioDeviceID *ids=subs.bytes;
        if(subs.length==2*sizeof(AudioDeviceID)) {
            AudioObjectPropertyAddress drift={kAudioSubDevicePropertyDriftCompensation,kAudioObjectPropertyScopeGlobal,0};
            printf("Mac clock: %d, subdevice object: %d, drift property: %d\n",
                [stringValue(aggregate,kAudioAggregateDevicePropertyMainSubDevice) isEqual:mac],
                number(ids[1],kAudioObjectPropertyClass)==kAudioSubDeviceClassID, AudioObjectHasProperty(ids[1],&drift));
            if(argc==2 && !strcmp(argv[1],"--create") &&
               number(ids[1],kAudioObjectPropertyClass)==kAudioSubDeviceClassID &&
               [stringValue(ids[1],kAudioDevicePropertyDeviceUID) isEqual:deck] &&
               !number(ids[1],drift.mSelector) && AudioObjectHasProperty(ids[1],&drift)) {
                UInt32 one=1;
                OSStatus err=AudioObjectSetPropertyData(ids[1],&drift,0,NULL,sizeof(one),&one);
                if(err) fprintf(stderr,"Drift correction (%d)\n",(int)err);
            }
        }
        for(int i=0;i<30 && !verify(aggregate,mac,deck);i++)
            [NSThread sleepForTimeInterval:0.1];
        if(!verify(aggregate,mac,deck)) {
            fprintf(stderr,"Could not verify channel order or drift correction (%d outputs).\n",outputs(aggregate));return 1;
        }
        if(initial!=number(sys,kAudioHardwarePropertyDefaultOutputDevice)) {
            fprintf(stderr,"Default device changed during setup. Check current output.\n");return 1;
        }
        puts("Verified Inpulse Cue: 1/2 Mac speakers, 3/4 RCA, 5/6 headphones. Drift correction configured. Default unchanged.");
        if (argc==3 && !strcmp(argv[1],"--pid")) return activeOutput(aggregate,atoi(argv[2]));
    }
    return 0;
}

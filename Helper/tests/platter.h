// Each original test frame represents a complete wheel report.
static uint64_t testTime=1000000000ULL;
static void frame(void) { stepAt(testTime+=REPORT_NS); }

static void testNudges(void) {
    for(int d=0;d<2;d++) {
        for(int vinyl=0;vinyl<=1;vinyl++) {
            for(int face=0;face<=1;face++) {
                if(face && vinyl) continue;
                memset(decks,0,sizeof decks);
                packetCount=0;
                decks[d].vinyl=vinyl;
                if(face) receive(0x2091087f+(d<<16));
                UInt32 cc=0x20b10900+(d<<16)+(face<<8);
                receive(cc|1); frame();
                receive(cc|127); frame();
                receive(cc|63); frame();
                receive(cc|65); frame();
                if(face) receive(0x20910800+(d<<16));
                frame(); frame();
                const int values[]={80,48,92,36};
                assert(packetCount==4 && !decks[d].touching);
                for(int n=0;n<4;n++) {
                    assert(packets[n][0]==0xb0+d && packets[n][1]==(face?0x23:0x21));
                    assert(packets[n][2]==values[n]);
                }
            }
        }
    }
    memset(decks,0,sizeof decks);
    packetCount=0;
    puts("PASS: both rims, Vinyl-off tops, both directions, capped bend, no scratch or transport.");
}

// Replay the 108-tick gesture used for the release measurements.
// Exercise both decks without opening a MIDI port or playing audio.
static void testReleaseGesture(void) {
    for (int deck = 0; deck < 2; ++deck) {
        for (int direction = -1; direction <= 1; direction += 2) {
            memset(decks, 0, sizeof decks);
            packetCount = 0;
            decks[deck].vinyl = 1;
            const UInt32 channel = (UInt32)deck << 16;
            const UInt32 touchNote = 0x20910800 + channel;
            const UInt32 turn = (0x20b10a00 + channel) | (direction > 0 ? 1 : 127);
            uint64_t now = 1000000000ULL;
            receive(touchNote | 127);
            stepAt(now);
            for (int tick = 0; tick < 108; ++tick) {
                receive(turn);
                now += 1100000;
                stepAt(now);
            }
            receive(touchNote);
            stepAt(now);

            // First and last packets bracket the entire motion. A neutral
            // report must directly precede release, even between deadlines.
            int count = packetCount;
            assert(count >= 4 && count <= 34);
            assert(!memcmp(packets[0], (Byte[]){0x90 + deck, 0x36, 127}, 3));
            assert(!memcmp(packets[count-1], (Byte[]){0x90 + deck, 0x36, 0}, 3));
            assert(packets[count-2][2] == 64);
            int distance = 0;
            for (int i = 1; i < count-1; ++i) {
                assert(packets[i][0] == 0xb0 + deck && packets[i][1] == 0x22);
                distance += (int)packets[i][2] - 64;
            }
            assert(distance == direction * 189); // 108 * 7/4
            stepAt(now + REPORT_NS);
            stepAt(now + 1000000000ULL);
            assert(packetCount == count && !decks[deck].touching);
        }
    }
    memset(decks, 0, sizeof decks);
    packetCount = 0;
    puts("PASS: measured gesture on both decks, full travel and no delayed scratch reports.");
}

static void testPacing(void) {
    // Feed both wheels at 2000 ticks/second, including a mid-frame lift.
    // The older helper would have sent ~1600 reports for this 400ms test.
    for(int face=0;face<=1;face++) {
        memset(decks,0,sizeof decks);
        packetCount=lampCount=0;
        int count[2]={0}, net[2]={0}, released[2]={0};
        for(int d=0;d<2;d++) {
            decks[d].vinyl=1;
            if(face) receive(0x2091087f+(d<<16));
        }
        uint64_t t=100000000000ULL;
        for(int i=0;i<800;i++) {
            receive(0x20b10901+(face<<8));
            receive(0x20b2097f+(face<<8));
            stepAt(t);
            t+=500000;
        }
        if(face) {
            receive(0x20910800); receive(0x20920800);
            stepAt(t-100);
        } else stepAt(t);
        for(int i=0;i<packetCount;i++) {
            Byte *p=packets[i];
            int d=p[0]&1;
            assert(!released[d]);
            if(p[0]==0x90+d) {
                assert(face && p[1]==0x36);
                released[d]=!p[2];
            } else {
                assert(p[0]==0xb0+d && p[1]==0x21+face);
                count[d]++;
                net[d]+=p[2]-64;
            }
        }
        assert(net[0]==(face?1400:16+100*28) && net[1]==-net[0]);
        assert(count[0]<=102 && count[1]<=102 && released[0]==face && released[1]==face);
        int up=packetCount;
        stepAt(t+1000000000);
        assert(packetCount==up && !decks[0].ticks && !decks[1].ticks);
    }
    memset(decks,0,sizeof decks);
    packetCount=lampCount=0;
    // No second USB message is needed to flush a slow final rim movement.
    receive(0x20b10901); stepAt(0);
    receive(0x20b10901); assert(stepAt(1000)==REPORT_NS);
    assert(packetCount==1);
    stepAt(REPORT_NS); assert(packetCount==2);
    // A held top is active again after releasing Shift.
    feedbackWord(0x20900d7f); receive(0x2091087f); frame();
    receive(0x2091047f); frame(); assert(!decks[0].touching);
    receive(0x20910400); frame(); assert(decks[0].touching);
    receive(0x20910800); frame(); assert(!decks[0].touching);
    memset(decks,0,sizeof decks);
    packetCount=lampCount=0;
    puts("PASS: both decks at 2000 ticks/s, exact distance, last nudge, no queued motion, Shift release.");
}

static int runTests(void) {
    testing=1;
    testNudges();
    testReleaseGesture();
    testPacing();
    // The original controller sends 0A/01 and 0A/7F under a touched top.
    receive(0x2091037f); receive(0x20910300);
    receive(0x2091087f); receive(0x20b10a01); receive(0x20b10a01); frame();
    receive(0x20b10a7f); receive(0x20b10a7f); receive(0x20910800);
    frame();
    const Byte stroke[][3]={{0x90,0x17,127},{0x90,0x17,0},{0x90,0x36,127},
                            {0xb0,0x22,68},{0xb0,0x22,60},{0xb0,0x22,64},{0x90,0x36,0}};
    assert(packetCount==7 && !memcmp(stroke,packets,sizeof stroke));
    assert(lampCount==1 && !memcmp(lamps[0],(Byte[]){0x91,3,127},3));
    receive(0x20b1097f); receive(0x20b10a7f); frame();
    assert(packetCount==7);
    // Holding a stationary platter never advances the playhead.
    for(int i=0;i<1000;i++) frame();
    assert(packetCount==7);
    // Independent decks. Off means bend on the face. Rim always bends.
    receive(0x2092087f); receive(0x20b20a7f); receive(0x20b10901);
    receive(0x20920800); frame();
    assert(packetCount==9);
    assert(!memcmp(packets[7],(Byte[]){0xb0,0x21,80},3));
    assert(!memcmp(packets[8],(Byte[]){0xb1,0x23,48},3));
    feedbackWord(0x20910d7f); frame();
    assert(decks[1].vinyl && lamps[lampCount-1][0]==0x92);
    receive(0x2092087f); receive(0x20b20a01); frame();
    assert(decks[1].touching);
    feedbackWord(0x20910d00); frame();
    assert(!decks[1].touching && !decks[1].vinyl && decks[0].vinyl);
    // Both a shift touch and an ordinary release use the same deck.
    receive(0x2094087f); receive(0x20b40a7f); receive(0x20b40a7f); receive(0x20910800); frame();
    assert(!memcmp(packets[packetCount-1],(Byte[]){0xb0,0x1f,63},3));
    packetCount=0;
    receive(0x20910a7f); frame();
    feedbackWord(0x2090147f); frame();
    receive(0x20910a00); receive(0x20910a7f); frame();
    feedbackWord(0x20901400); frame();
    receive(0x20910a00); frame();
    const Byte loop[][3]={{0x90,0x11,127},{0x90,0x11,0},{0x90,0x4d,127},{0x90,0x4d,0}};
    assert(packetCount==4 && !memcmp(packets,loop,sizeof loop));
    // Both types of nudge must be audible, bounded and never send a touch.
    for (int d=0;d<2;d++) {
        setMode(d,0);
        for(int face=0;face<=1;face++) {
            UInt32 msg=0x20b10900+(d<<16)+(face<<8);
            decks[d].fraction=0;
            packetCount=0;
            for (int k=0;k<4;k++) {receive(msg|1);frame();}
            assert(packetCount==4);
            for(int k=0;k<4;k++)
                assert(!memcmp(packets[k],(Byte[]){0xb0+d,face?0x23:0x21,80},3));
            receive(msg|124);frame();
            assert(packetCount==5 && packets[4][2]==36 && !decks[d].fraction);
            receive(msg|127);frame();
            assert(packetCount==6 && packets[5][2]==48);
            receive(msg|1);frame();
            assert(packetCount==7 && packets[6][2]==80 && !decks[d].fraction);
        }
    }
    // Opposite turns must cancel regardless of the number of MIDI callbacks.
    for (int channel=1;channel<=2;channel++) {
        setMode(channel-1,1); decks[channel-1].finger=1; touch(channel-1,1);
        for(int v=1;v<=63;v++) {
            packetCount=0;
            for(int i=0;i<9;i++) {
                receive(0x20b00a00 | (channel<<16) | v);
                if (i%3==0) frame();
            }
            for(int i=0;i<9;i++) {
                receive(0x20b00a00 | (channel<<16) | (128-v));
                if(i%2==0) frame();
            }
            frame();
            int net=0;
            for (int n=0;n<packetCount;n++) {
                assert(packets[n][0]==0xaf+channel && packets[n][1]==0x22);
                net+=(int)packets[n][2]-64;
            }
            assert(net==0);
        }
    }
    for(int gain=10;gain<=300;gain++) {
        sensitivity=gain;
        packetCount=0;
        decks[0].fraction=0;
        for(int i=0;i<SCALE;i++) receive(0x20b10a01);
        frame();
        int sum=0;
        for(int i=0;i<packetCount;i++) sum+=packets[i][2]-64;
        assert(sum==7*gain);
    }
    sensitivity=100;
    packetCount=0;
    receive(0x2091087f); frame();
    for(int i=0;i<SIZE+1;i++) receive(0x20b10a01);
    frame();
    assert(!decks[0].touching && !decks[1].touching);
    puts("PASS: touch, scratch, release, Vinyl LEDs, fine bends, loop exit, Shift, reversals and overload.");
    return 0;
}

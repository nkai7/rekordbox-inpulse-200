CFLAGS = -std=c11 -O2 -Wall -Wextra -Werror -Wno-deprecated-declarations
LDLIBS = -framework CoreFoundation -framework CoreMIDI
probe: probe.c device.h
	$(CC) $(CFLAGS) $< $(LDLIBS) -o $@

wheels: wheels.c device.h
	$(CC) $(CFLAGS) -fblocks $< $(LDLIBS) -o $@

tests/platter: wheels.c device.h tests/platter.h
	$(CC) $(CFLAGS) -fblocks -DTEST_PLATTER $< $(LDLIBS) -o $@

tests/replay: tests/replay.c wheels.c device.h
	$(CC) $(CFLAGS) -fblocks $< $(LDLIBS) -o $@

monitor: tests/diagnostics/monitor.c
	$(CC) $(CFLAGS) $< $(LDLIBS) -o $@

test: wheels probe tests/platter tests/replay monitor
	python3 -B -m unittest -v
	./tests/platter --test
	./monitor --test

cue: cue.m
	$(CC) -O2 -Wall -Wextra -Werror -fobjc-arc $< -framework CoreAudio -framework Foundation -o $@

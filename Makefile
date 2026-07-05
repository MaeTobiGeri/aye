CC      = gcc
CFLAGS  = -Wall -Wextra -O2
LDFLAGS = -lcurl
TARGET  = aye
SRCS    = src/main.c src/aur.c src/deps.c src/build.c src/sandbox.c src/proc.c

$(TARGET): $(SRCS)
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)

clean:
	rm -f $(TARGET) sandbox_selftest

check: sandbox_selftest
	./sandbox_selftest

sandbox_selftest: src/sandbox.c src/sandbox.h
	$(CC) $(CFLAGS) -DSANDBOX_SELFTEST -o $@ src/sandbox.c src/proc.c

install: $(TARGET)
	install -Dm755 $(TARGET) /usr/local/bin/$(TARGET)

.PHONY: clean install check

CC ?= gcc
CFLAGS ?= -Wall -Wextra -O2 -I../../driver/include
TARGET = kp-cli
SRCS = kernelpulse_cli.c

all: $(TARGET)

$(TARGET): $(SRCS)
	$(CC) $(CFLAGS) -o $(TARGET) $(SRCS)

clean:
	rm -f $(TARGET) *.o

.PHONY: all clean

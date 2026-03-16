CC = gcc
CFLAGS = -Wall -O2 -pthread
LDFLAGS = -lpthread -lasound -lavformat -lavcodec -lavutil -lswresample -lm

OBJS = main.o queue.o capture_video.o capture_audio.o encoder.o

all: streamer

streamer: $(OBJS)
	$(CC) -o $@ $^ $(LDFLAGS)

%.o: %.c common.h
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -f *.o streamer
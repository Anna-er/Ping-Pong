CC=gcc
CFLAGS=-Wall -Wextra -Werror -O2 -g

all: pingpong

pingpong: pingpong.c
	$(CC) $(CFLAGS) pingpong.c -o pingpong

clean:
	rm -f pingpong /tmp/pingpong_*.sock

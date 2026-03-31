CC = gcc
CFLAGS = -Wall -Wextra -DTRACE -g
LDFLAGS = -lreadline

all: biceps

biceps: biceps.o creme.o
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)

biceps.o: biceps.c creme.h
	$(CC) $(CFLAGS) -c $<

creme.o: creme.c creme.h
	$(CC) $(CFLAGS) -c $<

clean:
	rm -f *.o biceps
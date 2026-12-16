CC = gcc
CFLAGS = -Wall -Wextra

planets: planets.c
	$(CC) $(CFLAGS) -o planets planets.c -pthread

run: planets
	./planets

# The unsafe run is expected to finish with a wrong result
unsafe: planets
	-./planets 100000 unsafe

test: planets
	bash test.sh

clean:
	rm -f planets

.PHONY: run unsafe test clean

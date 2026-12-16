CC      = gcc
# No -O on purpose: with optimisation the compiler may turn the
# read/change/write in take_energy() into a single subtraction,
# and then the race in "unsafe" mode would disappear.
CFLAGS  = -Wall -Wextra
TARGET  = planets

all: $(TARGET)

$(TARGET): planets.c
	$(CC) $(CFLAGS) -o $(TARGET) planets.c -pthread

run: $(TARGET)
	./planets -d 100000 -t 4 -m safe

# The unsafe run is expected to finish with a wrong result
unsafe: $(TARGET)
	-./planets -d 1000000 -t 8 -m unsafe

test: $(TARGET)
	bash test.sh

clean:
	rm -f $(TARGET)

.PHONY: all run unsafe test clean

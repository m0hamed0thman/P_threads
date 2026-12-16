program: program.c
	gcc -Wall -Wextra -pthread -o program program.c -lm

# Same input with and without the mutex ("-" = a wrong result is expected)
demo: program
	./program 1000000 4 lock
	-./program 1000000 4 nolock

test: program
	bash test.sh

clean:
	rm -f program

.PHONY: demo test clean

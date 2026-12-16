# Planet Shield

Thousands of meteors fly near a planet, and gravity bends their paths. Threads
share the work of simulating them. Every meteor that hits the planet damages
one shield, which all threads share.

## The four main questions

**What is the shared data?**
`shield_damage` and `hit_count`. Every thread writes to them. The `meteors`
array is also visible to all threads, but they only read it, so it is safe.

**What is the critical section?**
The two lines in `defend()` that update `shield_damage` and `hit_count`. They
are marked with `CRITICAL SECTION` and `END CRITICAL SECTION`.

**Why is the mutex needed?**
`shield_damage = shield_damage + power` is three steps: read, add, write. If two
threads read the same old value, the second write erases the first one and that
damage is lost. The mutex lets only one thread do the three steps at a time.

**How is the workload divided?**
For `n` meteors and `t` threads, `base = n / t` and `remainder = n % t`. Every
thread gets `base` meteors, and the first `remainder` threads get one extra. So
two threads never differ by more than one meteor. Example: 10 meteors on 3
threads gives 4, 3, 3. The program prints the division on every run.

## Build

    make

or

    gcc -Wall -Wextra -pthread -o program program.c -lm

## Run

    ./program <meteors> <threads> [lock|nolock]

| Command | What it does |
|---|---|
| `./program 10 3` | Small run, easy to follow |
| `./program 1000000 4 lock` | Mutex on (the default) |
| `./program 1000000 4 nolock` | Mutex off, shows the race condition |
| `make demo` | Runs the last two, one after the other |
| `make test` | Runs all the tests |

## What the results mean

`correct` is the sum of the private results of the threads. Private results
cannot have a race, so this sum is always right.

- **CORRECT**: the shared values equal the correct ones.
- **WRONG (race condition)**: some updates were lost.

Example with 1,000,000 meteors and 4 threads:

| Mutex | Hits | Shield damage | Result |
|---|---|---|---|
| ON | 440751 | 2427303 | CORRECT |
| OFF | 438384 | 2413993 | WRONG, different on each run |

Time for the same 1,000,000 meteors with the mutex on, one run each on a
computer with 8 logical cores:

| Threads | Time | Speedup |
|---|---|---|
| 1 | 5285 ms | 1.0 |
| 2 | 2702 ms | 2.0 |
| 4 | 1417 ms | 3.7 |
| 8 | 1062 ms | 5.0 |

The simulation of each meteor is private and runs outside the lock. Only the
short update is locked, so the threads rarely wait.

## Notes

- The program never asks for the number of cores. The result with the mutex is
  correct on any machine; only the time changes.
- The race depends on timing. With `nolock`, use many meteors. On a single core
  it may not appear at all, but the code is still unsafe.
- The random seed is fixed, so the same input gives the same meteors and runs
  can be compared. Another system may create different meteors.
- Every thread gets a fair number of meteors, but a meteor that hits early needs
  fewer steps, so the threads may not finish at exactly the same moment.

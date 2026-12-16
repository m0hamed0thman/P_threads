/*
 * Planet Shield: a parallel meteor shower simulation with Pthreads
 *
 * Many meteors fly near a planet. Gravity bends their paths.
 * Each thread simulates its own group of meteors. When a meteor hits the
 * planet, the thread adds the damage to ONE shield shared by all threads.
 *
 * Build:  gcc -Wall -Wextra -pthread -o program program.c -lm
 * Run:    ./program <meteors> <threads> [lock|nolock]
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>
#include <pthread.h>

/* Rules of the simulation (not the size of the data) */
#define PLANET_RADIUS  1.0
#define START_DISTANCE 10.0
#define GRAVITY        0.5
#define TIME_STEP      0.1
#define MAX_STEPS      200
#define PI             3.14159265358979

typedef struct {
    double x, y;      /* position, the planet is at (0, 0)  */
    double vx, vy;    /* speed                              */
    int    power;     /* damage if it hits the shield       */
} Meteor;

typedef struct {
    int  id;          /* thread number                      */
    long first;       /* index of its first meteor          */
    long count;       /* how many meteors it must simulate  */
    long my_damage;   /* private result, used for checking  */
    long my_hits;
} ThreadData;

/* ---------- Shared data ---------- */
Meteor *meteors;             /* each thread uses only its own part     */
long    shield_damage = 0;   /* SHARED: every thread writes to it      */
long    hit_count     = 0;   /* SHARED: every thread writes to it      */
int     use_lock      = 1;   /* 1 = mutex on, 0 = mutex off (the race) */
pthread_mutex_t shield_lock = PTHREAD_MUTEX_INITIALIZER;

/* Random number between low and high. Only main uses it. */
double random_between(double low, double high) {
    return low + (high - low) * rand() / RAND_MAX;
}

/* Put every meteor on a circle around the planet, flying roughly inwards. */
void create_meteors(long n) {
    srand(42);   /* fixed seed: the same input always gives the same meteors */
    for (long i = 0; i < n; i++) {
        double place     = random_between(0, 2 * PI);
        double direction = place + PI + random_between(-0.3, 0.3);
        double speed     = random_between(0.8, 1.5);

        meteors[i].x     = START_DISTANCE * cos(place);
        meteors[i].y     = START_DISTANCE * sin(place);
        meteors[i].vx    = speed * cos(direction);
        meteors[i].vy    = speed * sin(direction);
        meteors[i].power = 1 + rand() % 10;
    }
}

/* Move one meteor step by step. Return 1 if it hits the planet, else 0. */
int simulate(Meteor m) {   /* m is a copy, so this is private work */
    for (int step = 0; step < MAX_STEPS; step++) {
        double distance = sqrt(m.x * m.x + m.y * m.y);
        if (distance <= PLANET_RADIUS) return 1;

        /* gravity pulls the meteor towards the planet */
        double pull = GRAVITY / (distance * distance * distance);
        m.vx -= pull * m.x * TIME_STEP;
        m.vy -= pull * m.y * TIME_STEP;
        m.x  += m.vx * TIME_STEP;
        m.y  += m.vy * TIME_STEP;
    }
    return 0;
}

/* ---------- Thread function ---------- */
void *defend(void *arg) {
    ThreadData *data = (ThreadData *)arg;
    long damage = 0, hits = 0;   /* private to this thread */

    for (long i = data->first; i < data->first + data->count; i++) {
        if (!simulate(meteors[i])) continue;   /* missed the planet */

        damage += meteors[i].power;
        hits++;

        if (use_lock) pthread_mutex_lock(&shield_lock);
        /* ===== CRITICAL SECTION ===== */
        shield_damage = shield_damage + meteors[i].power;
        hit_count     = hit_count + 1;
        /* ===== END CRITICAL SECTION ===== */
        if (use_lock) pthread_mutex_unlock(&shield_lock);
    }

    data->my_damage = damage;
    data->my_hits   = hits;
    return NULL;
}

/* Read a whole number >= 1. Return -1 if the text is not valid. */
long read_number(const char *text) {
    char *end;
    long value = strtol(text, &end, 10);
    if (*text == '\0' || *end != '\0' || value < 1) return -1;
    return value;
}

int main(int argc, char *argv[]) {
    /* ---------- 1. Read the input ---------- */
    long n = -1, t = -1;
    if (argc == 3 || argc == 4) {
        n = read_number(argv[1]);
        t = read_number(argv[2]);
    }
    if (argc == 4) {
        if (strcmp(argv[3], "nolock") == 0)    use_lock = 0;
        else if (strcmp(argv[3], "lock") != 0) n = -1;   /* unknown word */
    }
    if (n < 1 || n > 100000000 || t < 1 || t > 1024) {
        fprintf(stderr, "Usage: %s <meteors 1-100000000> <threads 1-1024> "
                        "[lock|nolock]\n", argv[0]);
        return 2;
    }

    /* ---------- 2. Create the data ---------- */
    meteors = malloc(n * sizeof(Meteor));
    pthread_t  *threads = malloc(t * sizeof(pthread_t));
    ThreadData *data    = malloc(t * sizeof(ThreadData));
    if (meteors == NULL || threads == NULL || data == NULL) {
        fprintf(stderr, "Not enough memory\n");
        return 2;
    }
    create_meteors(n);
    printf("Meteors: %ld | Threads: %ld | Mutex: %s\n\n",
           n, t, use_lock ? "ON" : "OFF");

    /* ---------- 3. Divide the work: base + remainder ---------- */
    long base      = n / t;   /* every thread gets at least this many    */
    long remainder = n % t;   /* the first threads take one extra each   */
    long next      = 0;       /* first meteor that has no owner yet      */

    printf("Workload division (base = %ld, remainder = %ld):\n",
           base, remainder);
    for (long i = 0; i < t; i++) {
        data[i].id    = (int)i;
        data[i].first = next;
        data[i].count = base + (i < remainder ? 1 : 0);
        next += data[i].count;
        printf("  Thread %d: %ld meteors, starting at index %ld\n",
               data[i].id, data[i].count, data[i].first);
    }

    /* ---------- 4. Run the threads and measure the time ---------- */
    struct timespec start, stop;
    clock_gettime(CLOCK_MONOTONIC, &start);

    for (long i = 0; i < t; i++) {
        if (pthread_create(&threads[i], NULL, defend, &data[i]) != 0) {
            fprintf(stderr, "Could not create thread %ld\n", i);
            return 2;
        }
    }
    for (long i = 0; i < t; i++)
        pthread_join(threads[i], NULL);

    clock_gettime(CLOCK_MONOTONIC, &stop);
    double ms = (stop.tv_sec - start.tv_sec) * 1000.0
              + (stop.tv_nsec - start.tv_nsec) / 1000000.0;

    /* ---------- 5. Compare the shared result with the correct one ----- */
    /* The private results cannot have a race, so their sum is correct.    */
    long correct_damage = 0, correct_hits = 0;
    for (long i = 0; i < t; i++) {
        correct_damage += data[i].my_damage;
        correct_hits   += data[i].my_hits;
    }

    printf("\nHits:          %ld (correct: %ld)\n", hit_count, correct_hits);
    printf("Shield damage: %ld (correct: %ld)\n", shield_damage, correct_damage);
    printf("Time:          %.1f ms\n", ms);

    int ok = (shield_damage == correct_damage && hit_count == correct_hits);
    if (ok) printf("Result:        CORRECT\n");
    else    printf("Result:        WRONG (race condition)\n");

    /* ---------- 6. Clean up ---------- */
    pthread_mutex_destroy(&shield_lock);
    free(meteors);
    free(threads);
    free(data);
    return ok ? 0 : 1;
}

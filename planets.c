/*
 * Solar Energy: a tiny space simulation with Pthreads
 *
 *   Every planet moves along its orbit, and every day each planet takes
 *   1 unit of energy from the Sun.
 *   The Sun's energy is SHARED, so taking energy is a CRITICAL SECTION
 *   (protected by a mutex).
 *
 *   The days are the DATA of this program. They are not fixed in the code:
 *   they come from the command line or from an input file.
 *   The days are split fairly over the worker threads:
 *       base = days / threads        (every thread gets this many)
 *       remainder = days % threads   (the first `remainder` threads get 1 more)
 *
 *   The workers greet each other in a ring using SEMAPHORES.
 *
 * Build:  make          (or: gcc -Wall -Wextra -o planets planets.c -pthread)
 * Run:    ./planets -d 100000 -t 4 -m safe
 *         ./planets -f input.txt
 *         ./planets 100000 safe        (old style, still works)
 */
#include <errno.h>
#include <pthread.h>
#include <semaphore.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---------- 1. Shared data (all threads can see it) ---------- */
#define PLANETS     8
#define MAX_THREADS 64
#define MSG_MAX     100

const char  *name[PLANETS] = {"Mercury", "Venus",  "Earth",  "Mars",
                              "Jupiter", "Saturn", "Uranus", "Neptune"};
const double year[PLANETS] = {88, 225, 365, 687, 4333, 10759, 30687, 60190};

/* The data: how many days to simulate, and over how many threads.
   Both values are read from the command line or from an input file. */
long days          = 100000;   /* size of the data                     */
long threads_count = 8;        /* number of worker threads             */
int  safe          = 1;        /* 1 = use the mutex, 0 = no protection */

long            sun_energy;    /* THE shared variable                  */
pthread_mutex_t sun_lock = PTHREAD_MUTEX_INITIALIZER;

char  messages[MAX_THREADS][MSG_MAX];
sem_t semaphores[MAX_THREADS];

/* Everything one worker needs. While the work runs, every field here
   belongs to one thread only, so it needs no lock. main reads them
   after pthread_join, when no thread is running any more. */
typedef struct {
    long   id;                 /* 0 .. threads_count-1                */
    long   first_day;          /* first day of this worker's slice    */
    long   count;              /* how many days it got                */
    double angle[PLANETS];     /* how far it moved each planet        */
} worker_t;

/* ---------- 2. Critical section ---------- */
/* ====================== CRITICAL SECTION ====================== */
/* Only one thread may be inside this function at a time.         */
/* Read the Sun, change it, write it back: three steps that must  */
/* not be mixed with another thread's three steps.                */
void take_energy(void) {
    if (safe) pthread_mutex_lock(&sun_lock);

    long energy = sun_energy;   /* read   */
    energy = energy - 1;        /* change */
    sun_energy = energy;        /* write  */

    if (safe) pthread_mutex_unlock(&sun_lock);
}
/* ==================== END CRITICAL SECTION ==================== */

/* ---------- 3. The life of one worker (thread function) ---------- */
void *planet(void *arg) {
    worker_t *w    = (worker_t *)arg;
    long      next = (w->id + 1) % threads_count;   /* the ring: last -> first */

    /* Only this worker's own slice of the data. */
    for (long d = w->first_day; d < w->first_day + w->count; d++) {
        for (int p = 0; p < PLANETS; p++) {
            w->angle[p] += 360.0 / year[p];   /* private: no lock needed */
            if (w->angle[p] >= 360.0) w->angle[p] -= 360.0;
            take_energy();                    /* shared: needs the lock  */
        }
    }

    /* ---------- 4. Greet the next worker (semaphores) ---------- */
    snprintf(messages[next], MSG_MAX, "Hello thread %ld, I am thread %ld with %ld day%s",
             next, w->id, w->count, w->count == 1 ? "" : "s");
    sem_post(&semaphores[next]);    /* "my message for you is ready"  */

    sem_wait(&semaphores[w->id]);   /* wait until my own message is ready */
    printf("thread %-3ld received > %s\n", w->id, messages[w->id]);
    return NULL;
}

/* ---------- 5. Reading the data (command line or input file) ---------- */
/* A whole number, or nothing: "100000" yes, "12abc" no. */
static int parse_long(const char *text, long *value) {
    char *end = NULL;
    errno = 0;
    long v = strtol(text, &end, 10);
    if (errno != 0 || end == text || *end != '\0') return 0;
    *value = v;
    return 1;
}

static int set_mode(const char *text) {
    if (strcmp(text, "safe") == 0)   { safe = 1; return 1; }
    if (strcmp(text, "unsafe") == 0) { safe = 0; return 1; }
    return 0;
}

/* One setting of the input file: "days 500", "days = 500" or a bare "500". */
static int apply_setting(const char *key, const char *value) {
    long v;

    if (strcmp(key, "days") == 0) {
        if (!parse_long(value, &v)) return 0;
        days = v;
        return 1;
    }
    if (strcmp(key, "threads") == 0) {
        if (!parse_long(value, &v)) return 0;
        threads_count = v;
        return 1;
    }
    if (strcmp(key, "mode") == 0) return set_mode(value);
    return 0;
}

/* input.txt looks like this (the # part is a comment):
 *
 *   days    200000
 *   threads 4
 *   mode    safe
 */
static int load_input_file(const char *path) {
    FILE *file = fopen(path, "r");
    if (file == NULL) {
        fprintf(stderr, "planets: cannot open input file '%s'\n", path);
        return 0;
    }

    char line[256];
    int  ok = 1;

    while (ok && fgets(line, sizeof line, file) != NULL) {
        char *comment = strchr(line, '#');       /* drop the comment part */
        if (comment != NULL) *comment = '\0';

        char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (*p == '\0' || *p == '\n' || *p == '\r') continue;   /* empty line */

        char key[64] = {0}, value[64] = {0};
        int  i = 0;
        while (*p != '\0' && *p != ' ' && *p != '\t' && *p != '=' &&
               *p != '\n' && *p != '\r' && i < 63)
            key[i++] = *p++;
        while (*p == ' ' || *p == '\t') p++;
        if (*p == '=') { p++; while (*p == ' ' || *p == '\t') p++; }
        i = 0;
        while (*p != '\0' && *p != ' ' && *p != '\t' &&
               *p != '\n' && *p != '\r' && i < 63)
            value[i++] = *p++;

        int good;
        if (value[0] == '\0')                    /* a bare number means "days N" */
            good = apply_setting("days", key);
        else
            good = apply_setting(key, value);

        if (!good) {
            fprintf(stderr, "planets: bad line in '%s': %s %s\n", path, key, value);
            ok = 0;
        }
    }

    fclose(file);
    return ok;
}

static void usage(const char *program) {
    fprintf(stderr,
            "Usage: %s [-d days] [-t threads] [-m safe|unsafe] [-f inputfile]\n"
            "       %s [days] [safe|unsafe]      (old style)\n"
            "  -d days     how much data: days to simulate (1-10000000)\n"
            "  -t threads  how many worker threads (1-%d)\n"
            "  -m mode     safe (mutex) or unsafe (no mutex)\n"
            "  -f file     read days, threads and mode from a file\n"
            "  -h          show this help\n",
            program, program, MAX_THREADS);
}

/* ---------- 6. main: split the data, start the workers, check the Sun ---------- */
int main(int argc, char *argv[]) {
    const char *program = argv[0];

    for (int i = 1; i < argc; i++) {
        const char *arg = argv[i];

        if (strcmp(arg, "-h") == 0 || strcmp(arg, "--help") == 0) {
            usage(program);
            return 0;
        }
        if (strcmp(arg, "-d") == 0 || strcmp(arg, "-t") == 0 ||
            strcmp(arg, "-m") == 0 || strcmp(arg, "-f") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "planets: option %s needs a value\n", arg);
                usage(program);
                return 2;
            }
        }

        if (strcmp(arg, "-d") == 0) {
            if (!parse_long(argv[++i], &days)) {
                fprintf(stderr, "planets: -d needs a whole number\n");
                return 2;
            }
        } else if (strcmp(arg, "-t") == 0) {
            if (!parse_long(argv[++i], &threads_count)) {
                fprintf(stderr, "planets: -t needs a whole number\n");
                return 2;
            }
        } else if (strcmp(arg, "-m") == 0) {
            if (!set_mode(argv[++i])) {
                fprintf(stderr, "planets: -m must be safe or unsafe\n");
                return 2;
            }
        } else if (strcmp(arg, "-f") == 0) {
            if (!load_input_file(argv[++i])) return 2;
        } else if (strcmp(arg, "safe") == 0 || strcmp(arg, "unsafe") == 0) {
            set_mode(arg);                       /* old style: ./planets 1000 unsafe */
        } else if (!parse_long(arg, &days)) {    /* old style: ./planets 100000      */
            fprintf(stderr, "planets: unknown option '%s'\n", arg);
            usage(program);
            return 2;
        }
    }

    if (days < 1 || days > 10000000) {
        fprintf(stderr, "planets: days must be between 1 and 10000000\n");
        return 2;
    }
    if (threads_count < 1 || threads_count > MAX_THREADS) {
        fprintf(stderr, "planets: threads must be between 1 and %d\n", MAX_THREADS);
        return 2;
    }

    /* ---------- workload division: base + remainder ---------- */
    long base      = days / threads_count;   /* every thread gets this much */
    long remainder = days % threads_count;   /* the rest, one day each     */

    worker_t  workers[MAX_THREADS];
    pthread_t threads[MAX_THREADS];
    long      first = 0;

    for (long i = 0; i < threads_count; i++) {
        long count = base + (i < remainder ? 1 : 0);
        workers[i].id        = i;
        workers[i].first_day = first;
        workers[i].count     = count;
        for (int p = 0; p < PLANETS; p++) workers[i].angle[p] = 0.0;
        first += count;
    }

    long start = days * PLANETS + 1000;   /* 1000 units must remain */
    sun_energy = start;

    printf("Mode: %s | Threads: %ld | Days: %ld | Sun energy: %ld\n\n",
           safe ? "SAFE (mutex)" : "UNSAFE (no mutex)", threads_count, days, start);

    printf("Work division: base = days / threads = %ld, remainder = days %% threads = %ld\n",
           base, remainder);
    for (long i = 0; i < threads_count; i++)
        printf("  thread %ld: %ld day%s, days [%ld, %ld)\n", workers[i].id,
               workers[i].count, workers[i].count == 1 ? "" : "s",
               workers[i].first_day, workers[i].first_day + workers[i].count);
    printf("\n");

    for (long i = 0; i < threads_count; i++)
        sem_init(&semaphores[i], 0, 0);

    for (long i = 0; i < threads_count; i++)
        if (pthread_create(&threads[i], NULL, planet, &workers[i]) != 0) {
            fprintf(stderr, "Could not create thread %ld\n", i);
            return 2;
        }

    for (long i = 0; i < threads_count; i++)
        pthread_join(threads[i], NULL);

    for (long i = 0; i < threads_count; i++)
        sem_destroy(&semaphores[i]);
    pthread_mutex_destroy(&sun_lock);

    /* No thread is running now, so adding up the parts needs no lock. */
    double angle[PLANETS] = {0};
    for (long i = 0; i < threads_count; i++)
        for (int p = 0; p < PLANETS; p++) angle[p] += workers[i].angle[p];

    printf("\nFinal angles:");
    for (int p = 0; p < PLANETS; p++) {
        double a = angle[p];
        while (a >= 360.0) a -= 360.0;
        printf(" %s=%.0f", name[p], a);
    }
    printf("\n");

    long expected = start - days * PLANETS;
    printf("\nSun energy left: %ld (expected %ld)\n", sun_energy, expected);
    if (sun_energy == expected) {
        printf("Result: CORRECT\n");
        return 0;
    }
    printf("Result: WRONG, %ld updates were lost (race condition)\n",
           sun_energy - expected);
    return 1;
}

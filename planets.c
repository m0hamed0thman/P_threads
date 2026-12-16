/*
 * Solar Energy: a tiny space simulation with Pthreads
 *
 *   Every planet is a THREAD.
 *   The Sun's energy is SHARED, so using it is a CRITICAL SECTION (mutex).
 *   Planets greet their neighbour in a ring using SEMAPHORES.
 *
 * Build:  gcc -Wall -o planets planets.c -pthread
 * Run:    ./planets [days] [safe|unsafe]
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <semaphore.h>

/* ---------- 1. Shared data (all threads can see it) ---------- */
#define PLANETS 8
#define MSG_MAX 100

const char  *name[PLANETS] = {"Mercury", "Venus",  "Earth",  "Mars",
                              "Jupiter", "Saturn", "Uranus", "Neptune"};
const double year[PLANETS] = {88, 225, 365, 687, 4333, 10759, 30687, 60190};

long days = 100000;          /* how many days to simulate            */
int  safe = 1;               /* 1 = use the mutex, 0 = no protection */

long            sun_energy;  /* THE shared variable                  */
pthread_mutex_t sun_lock = PTHREAD_MUTEX_INITIALIZER;

char  messages[PLANETS][MSG_MAX];
sem_t semaphores[PLANETS];

/* ---------- 2. Critical section ---------- */
void take_energy(void) {
    if (safe) pthread_mutex_lock(&sun_lock);

    long energy = sun_energy;   /* read   */
    energy = energy - 1;        /* change */
    sun_energy = energy;        /* write  */

    if (safe) pthread_mutex_unlock(&sun_lock);
}

/* ---------- 3. The life of one planet (thread function) ---------- */
void *planet(void *rank) {
    long   me    = (long)rank;
    long   next  = (me + 1) % PLANETS;
    double angle = 0;           /* private: every thread has its own */

    for (long d = 0; d < days; d++) {
        angle += 360.0 / year[me];
        if (angle >= 360.0) angle -= 360.0;
        take_energy();
    }

    /* ---------- 4. Greet the next planet (semaphores) ---------- */
    snprintf(messages[next], MSG_MAX, "Hello %s, I am %s at %.0f degrees",
             name[next], name[me], angle);
    sem_post(&semaphores[next]);    /* "your message is ready"     */

    sem_wait(&semaphores[me]);      /* wait until mine is ready    */
    printf("%-8s received > %s\n", name[me], messages[me]);
    return NULL;
}

/* ---------- 5. main: create the planets, wait, check the Sun ---------- */
int main(int argc, char *argv[]) {
    pthread_t threads[PLANETS];

    if (argc > 1) days = strtol(argv[1], NULL, 10);
    if (argc > 2) safe = strcmp(argv[2], "unsafe") != 0;
    if (days < 1 || days > 10000000) {
        fprintf(stderr, "Usage: %s [days 1-10000000] [safe|unsafe]\n", argv[0]);
        return 2;
    }

    long start = PLANETS * days + 1000;   /* 1000 units must remain */
    sun_energy = start;
    printf("Mode: %s | Planets: %d | Days: %ld | Sun energy: %ld\n\n",
           safe ? "SAFE (mutex)" : "UNSAFE (no mutex)", PLANETS, days, start);

    for (long i = 0; i < PLANETS; i++)
        sem_init(&semaphores[i], 0, 0);

    for (long i = 0; i < PLANETS; i++)
        if (pthread_create(&threads[i], NULL, planet, (void *)i) != 0) {
            fprintf(stderr, "Could not create thread %ld\n", i);
            return 2;
        }

    for (long i = 0; i < PLANETS; i++)
        pthread_join(threads[i], NULL);

    for (long i = 0; i < PLANETS; i++)
        sem_destroy(&semaphores[i]);
    pthread_mutex_destroy(&sun_lock);

    long expected = start - PLANETS * days;
    printf("\nSun energy left: %ld (expected %ld)\n", sun_energy, expected);
    if (sun_energy == expected) {
        printf("Result: CORRECT\n");
        return 0;
    }
    printf("Result: WRONG, %ld updates were lost (race condition)\n",
           sun_energy - expected);
    return 1;
}

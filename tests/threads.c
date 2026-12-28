#include <pthread.h>
void *increment(void *);
int check_results(void);
int main(void) {
    pthread_t threads[4];
    for (int i = 0; i < 4; i++)
        if (pthread_create(&threads[i], 0, increment, 0))
            return 10;
    for (int i = 0; i < 4; i++)
        if (pthread_join(threads[i], 0))
            return 11;
    return check_results();
}

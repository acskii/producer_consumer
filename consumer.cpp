#include <stdio.h>
#include <semaphore.h>

#define SHM_NAME "/prod_con_shared"

// The struct definition is the same in both consumer and producer
typedef struct {
    char commidity[11];     // 11 characters for 10 + EOF
    double price;
    bool marked;            // Shows whether slot was written by producer or not    
} (BufferSlot);

typedef struct {
    sem_t empty;
    sem_t full;
    sem_t mutex;
    
    BufferSlot slots[];
} (SharedMemory);

int main() {
    printf("CONSUMER\n");
    return 0;
}
#include <iostream>
#include <stdio.h>
#include <semaphore.h>
#include <fcntl.h>      // For O_CREAT, O_RDWR
#include <sys/mman.h>   // For shm_open, mmap, munmap, shm_unlink
#include <sys/wait.h>
#include <unistd.h>
#include <semaphore.h>
#include <string>
#include <time.h>

#define SHM_NAME "/prod_con_shared"

// The struct definition is the same in both consumer and producer
typedef struct {
    char commodity[11];     // 11 characters for 10 + EOF
    double price;
    bool marked;            // Shows whether slot was written by producer or not    
} (BufferSlot);

typedef struct {
    sem_t empty;
    sem_t full;
    sem_t mutex;
    bool initial;           // Helps determine if a process initialising the shared memory has finished

    BufferSlot slots[];
} (SharedMemory);

SharedMemory* reserve_mem(int buffer_size) {
    // Referencing EX2
    // Added O_EXCL to give an errno of EEXIST if the shared memory was created by another producer or consumer
    bool creator = false;   // Identify if this process created shared memory, initialise semaphores and empty buffer if true
    int mem_size = sizeof(SharedMemory) + (sizeof(BufferSlot) * buffer_size);

    int shm_fd = shm_open(SHM_NAME, O_CREAT | O_RDWR | O_EXCL, 0666);
    if (shm_fd != -1) {
        creator = true;
        if (ftruncate(shm_fd, mem_size) == -1) {
            perror("ftruncate failed");
            exit(1);
        }
    } else if (errno == EEXIST) {
        shm_fd = shm_open(SHM_NAME, O_RDWR, 0666);
        if (shm_fd == -1) {
            perror("shm_open failed");
            exit(1);
        }
    } else {
        perror("shm_open failed");
        exit(1);
    }

    SharedMemory *mem = (SharedMemory*) mmap(NULL, mem_size, PROT_READ | PROT_WRITE, MAP_SHARED, shm_fd, 0);
    if (mem == MAP_FAILED) {
        perror("mmap failed");
        exit(1);  
    }
    close(shm_fd);

    if (creator) {
        // Initialise semaphores for the first time
        sem_init(&mem->empty, 1, buffer_size);
        sem_init(&mem->full, 1, 0);
        sem_init(&mem->mutex, 1, 1);
        for (int i = 0; i < buffer_size; i++) {
            mem->slots[i].marked = false; 
        }
        mem->initial = true;
    } else {
        // Wait until the creator of shared memory initialises it for use
        while (mem->initial == false) {
            usleep(1000);
        }
    }

    return mem;
}

int main(int argc, char* argv[]) {
    if (argc < 2) {
        std::cerr << "Missing " << 1-argc << " arguments, got " << argc - 1 << "\n";
        return 1;
    }

    int buffer_size = std::stoi(argv[1]);

    SharedMemory *mem = reserve_mem(buffer_size);

    return 0;
}
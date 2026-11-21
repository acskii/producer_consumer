#include <iostream>
#include <fcntl.h>      // For O_CREAT, O_RDWR
#include <sys/mman.h>   // For shm_open, mmap, munmap, shm_unlink
#include <sys/wait.h>
#include <semaphore.h>

#define SHM_NAME "/prod_con_shared"

using namespace std;

// Plan for the program logic
// Need logging to stderr (follow similar message structure for the test cases :p)
// [1] Obtain arguments
// [2] Based on size of buffer, create a buffer in shared memory between consumer and producers
// [2.5] Either can set up the buffer, and both should have access to same shared memory (?)
// [3] Store the semaphores someplace shared between consumer and producers (empty, full, mutex)
// While true:
// [4] Have the producer wait on empty then wait on mutex to add one item to buffer
// [5] Add only to marked location in buffer, then mark it, then let go of mutex and signal full for consumer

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

int main(int argc, char* argv[]) {
    if (argc < 6) {
        std::cerr << "Missing " << 5-argc << " arguments, got " << argc - 1 << "\n";
        return 1;
    }

    // Obtain arguments
    std::string item = argv[1];

    // Cast arguments to doubles
    double mean = std::stof(argv[2]);
    double sigma = std::stof(argv[3]);

    // Cast arguments to integers
    int period = std::stoi(argv[4]);
    int buffer_size = std::stoi(argv[5]);

    // Create buffer shared memory
    // Create semaphores shared memory
    // sem_open()

    // Buffer block must have both data and mark to indicate data or not
    // mmap()

    return 0;
}
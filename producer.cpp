#include <iostream>
#include <fcntl.h>      // For O_CREAT, O_RDWR
#include <sys/mman.h>   // For shm_open, mmap, munmap, shm_unlink
#include <sys/wait.h>
#include <semaphore.h>
#include <unistd.h>
#include <cerrno>
#include <random>
#include <string>
#include <time.h>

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
    char commodity[11];     // 11 characters for 10 + EOF
    double price;
} (BufferSlot);

typedef struct {
    sem_t empty;
    sem_t full;
    sem_t mutex;
    bool initial;           // Helps determine if a process initialising the shared memory has finished

    // Setting up queue
    int start;
    int end;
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
            shm_unlink(SHM_NAME);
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
        mem->initial = true;
        mem->start = 0;
        mem->end = 0;
    } else {
        // Wait until the creator of shared memory initialises it for use
        while (mem->initial == false) {
            usleep(1000);
        }
    }

    return mem;
} 

// Print out logs to stderr
void log(const string& item, const string& msg) {
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);

    // Converts timestamp to calender time (for the date in log message example)
    struct tm info;
    localtime_r(&ts.tv_sec, &info);

    // Create the date string
    char date_buffer[32];
    strftime(date_buffer, sizeof(date_buffer), "%m/%d/%Y %H:%M:%S", &info);

    std::cerr << date_buffer << " " << item << ": " << msg << "\n";
}

// Flag to check whether CTRL+C was pressed or not
// Uses sig_atomic_t for atomic operation without interruption
// Uses volatile for insurance of value change on signal, not to give a cached value
// References Google Search AI
volatile sig_atomic_t stop = 0;

void on_signal(int sig) { stop = 1; }

void setup_handler() {
    struct sigaction sigact;
    sigact.sa_handler = on_signal;
    sigemptyset(&sigact.sa_mask);
    sigact.sa_flags = 0;    // No SA_RESTART
    sigaction(SIGINT, &sigact, NULL);       // runs handler on_signal on CTRL+C press
}

int main(int argc, char* argv[]) {
    if (argc < 6) {
        std::cerr << "Missing " << 6-argc << " arguments, got " << argc - 1 << "\n";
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

    SharedMemory *mem = reserve_mem(buffer_size);

    // Construct normal distribution
    // Copied from: https://cplusplus.com/reference/random/normal_distribution/
    std::default_random_engine generator;
    std::normal_distribution<double> distribution(mean, sigma);

    // Main loop
    while (!stop) {
        // Generate price
        double price = distribution(generator);
        log(item, "generating a new value " + std::to_string(price));

        // Wait until buffer can receive an item
        sem_wait(&mem->empty);

        // Get mutex
        log(item, "trying to get mutex on shared buffer");
        sem_wait(&mem->mutex);

        // Write to end of queue
        // Copy item string to slot character array
        // Referenced from: https://www.geeksforgeeks.org/cpp/convert-string-char-array-cpp/
        std::copy(item.begin(), item.end(), mem->slots[mem->end].commodity);
        mem->slots[mem->end].commodity[item.size()] = '\0';

        // Add price and mark slot
        mem->slots[mem->end].price = price;
        mem->end = (mem->end + 1) % buffer_size;
        log(item, "placing " + std::to_string(price) + " on shared buffer");
        
        // Release mutex
        sem_post(&mem->mutex);

        // Signal to consumer
        sem_post(&mem->full);

        // sleep for interval
        log(item, "sleeping for " + std::to_string(period) + " ms");
        usleep(period * 1000);
    }

    // Cleanup of shared memory and semaphores
    munmap(mem, sizeof(SharedMemory) + (sizeof(BufferSlot) * buffer_size));
    return 0;
}
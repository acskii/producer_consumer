#include <iostream>
#include <stdio.h>
#include <semaphore.h>
#include <fcntl.h>      // For O_CREAT, O_RDWR
#include <sys/mman.h>   // For shm_open, mmap, munmap, shm_unlink
#include <cstring>
#include <unistd.h>
#include <string>
#include <cerrno>
#include <time.h>
#include <signal.h>
#include <algorithm>

#define SHM_NAME "/prod_con_shared"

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

struct Commodity {
    char name[11];
    double current_price = 0.0;
    double prev_price = 0.0;
    double avg_price = 0.0;
    double prev_avg_price = 0.0;

    // Record 4 past readings for average with current_price
    double history[4] = {0.0, 0.0, 0.0, 0.0};
    int history_index = 0;
    int count = 0;          // Number of readings recorded in history
};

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
        mem->initial = false;
        // Initialise semaphores for the first time
        sem_init(&mem->empty, 1, buffer_size);
        sem_init(&mem->full, 1, 0);
        sem_init(&mem->mutex, 1, 1);
        mem->start = 0;
        mem->end = 0;
        mem->initial = true;
    } else {
        // Wait until the creator of shared memory initialises it for use
        while (mem->initial == false) {
            usleep(1000);
        }
    }

    return mem;
}

// Function to display the price board here
void print_board(Commodity* const commodities[]) {
    const char* border = "+--------------------------------------+";

    // Clear screen
    // From assignment sheet
    printf("\033[1;1H\033[2J");   
    printf("%s\n", border);
    printf("| %-14s|  %-7s|  %-10s|\n", "Currency", "Price", "AvgPrice");
    printf("%s\n", border);

    // 11 is the number of commodities
    for (int i = 0; i < 11; i++) {
        double current = commodities[i]->current_price;
        double avg = commodities[i]->avg_price;
        double prev_avg = commodities[i]->prev_avg_price;
        double prev = commodities[i]->prev_price;

        // No price has been set before
        bool initial = prev == 0.0;

        // Has recorded a previous value in history or not
        bool has_prev = prev > 0.0;
        bool has_prev_avg = prev_avg > 0.0;
        
        // Calculations to determine which arrows to show
        bool down = has_prev && current < prev;
        bool up = has_prev && current > prev;
        bool avg_down = has_prev_avg && avg < prev_avg;
        bool avg_up = has_prev_avg && avg > prev_avg;

        // Prepare arrows
        const char* current_arrow = initial ? " " : (up ? "\xE2\x86\x91" : (down ? "\xE2\x86\x93" : " "));
        const char* avg_arrow = initial ? " " : (avg_up ? "\xE2\x86\x91" : (avg_down ? "\xE2\x86\x93" : " "));
        
        // Prepare colors
        const char* current_color = initial ? "\033[36m" : (down ? "\033[1;31m" : (up ? "\033[;32m" : "\033[36m"));
        const char* avg_color = initial ? "\033[36m" : (avg_down ? "\033[1;31m" : (avg_up ? "\033[;32m" : "\033[36m"));
        
        // RESET COLOR: \033[0m
        printf("| %-14s| %s%7.2lf%s%s|  %s%7.2lf%s%s  |\n", commodities[i]->name, current_color, current, current_arrow, "\033[0m", avg_color, avg, avg_arrow, "\033[0m");
    }

    printf("%s\n", border);
}

void update_commodity(Commodity* c, double new_price) {
    // Save prior price before updating
    if (c->count > 0) {
        c->prev_price = c->current_price;
        c->prev_avg_price = c->avg_price;
    }

    // Update price
    c->current_price = new_price;

    // Get average price
    // From past 4 readings and new price
    double sum = new_price;
    int total_count = std::min(c->count, 4);
    for (int i = 0; i < total_count; i++) {
        sum += c->history[(c->history_index - 1 - i + 4) % 4];
    }
    c->avg_price = sum / (1 + total_count);

    // Update history
    c->history[c->history_index] = new_price;
    c->history_index = (c->history_index + 1) % 4;
    c->count++;
}

// Flag to check whether CTRL+C was pressed or not
// Uses sig_atomic_t for atomic operation without interruption
// Uses volatile for insurance of value change on signal, not to give a cached value
// References Google Search AI
volatile sig_atomic_t stop = 0;

void on_signal(int) { stop = 1; }

void setup_handler() {
    struct sigaction sigact;
    sigact.sa_handler = on_signal;
    sigemptyset(&sigact.sa_mask);
    sigact.sa_flags = 0;    // No SA_RESTART
    sigaction(SIGINT, &sigact, NULL);       // runs handler on_signal on CTRL+C press
}

int main(int argc, char* argv[]) {
    if (argc < 2) {
        std::cerr << "Missing " << 2-argc << " arguments, got " << argc - 1 << "\n";
        return 1;
    }

    int buffer_size = std::stoi(argv[1]);

    if (buffer_size <= 0) {
        std::cerr << "Buffer size must be a positive integer\n";
        return 1;
    }

    SharedMemory *mem = reserve_mem(buffer_size);

    // Setup handlers
    setup_handler();

    // Setup commodities
    std::string commodity_names[11] = {"ALUMINIUM", "COPPER", "COTTON", "CRUDEOIL", "GOLD", "LEAD", "MENTHAOIL", "NATURALGAS", "NICKEL", "SILVER", "ZINC"};
    Commodity* commodities[11];

    for (int i = 0; i < 11; i++) {
        commodities[i] = new Commodity();
        
        copy(commodity_names[i].begin(), commodity_names[i].end(), commodities[i]->name);
        commodities[i]->name[commodity_names[i].size()] = '\0';
    }

    // Print initial board
    print_board(commodities);

    while (!stop) {
        // Wait until buffer can receive an item
        // break if CTRL + C was pressed
        if (sem_wait(&mem->full) == -1) break;

        // Get mutex
        sem_wait(&mem->mutex);

        // Consume one item
        // Save it to later display on board
        BufferSlot slot = mem->slots[mem->start];
        mem->start = (mem->start + 1) % buffer_size;
    
        // Release mutex
        sem_post(&mem->mutex);

        // Signal to producer
        sem_post(&mem->empty);

        // Find commodity in records and update it for display
        for (int i = 0; i < 11; i++) {
            if (strcmp(commodities[i]->name, slot.commodity) == 0) {
                // Update board
                update_commodity(commodities[i], slot.price);

                // Display new board
                print_board(commodities);
                break;
            }
        }
    }

    // Cleanup of shared memory and commodities
    munmap(mem, sizeof(SharedMemory) + (sizeof(BufferSlot) * buffer_size));
    shm_unlink(SHM_NAME);
    for (int i = 0; i < 11; i++) {
        delete commodities[i];
    }
    return 0;
}
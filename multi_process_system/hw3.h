#ifndef HW3_H
#define HW3_H

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <pthread.h>
#include <semaphore.h>
#include <stdbool.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/wait.h>

#define MAX_WORD_LEN 64
#define MAX_WORDS_TOTAL 1000
#define MAX_FLOORS 50
#define MAX_ELEVATOR_CAPACITY 100

/*
 * Word structure. All flags and arrays requested in the assignment are defined here.
 * Each word has its own mutex (So only one sorting process can operate on it).
 */
typedef struct {
    int word_id;
    char original_word[MAX_WORD_LEN];
    int sorting_floor;
    int arrival_floor;
    int word_length;
    
    char sorting_area[MAX_WORD_LEN];
    int occupied[MAX_WORD_LEN];
    int fixed[MAX_WORD_LEN];
    
    int claimed;
    int admitted;
    int completed;
    
    pthread_mutex_t word_mutex;
} Word;

/*
 * Metadata carried by the character to be transported.
 * Original index, source and destination floor information are kept.
 */
typedef struct {
    int word_id;
    char character;
    int original_index;
    int source_floor;
    int dest_floor;
    int is_active;
} CharacterTask;

/*
 * Floor structure. Active words and character tasks on the floor are kept here.
 * A floor-specific mutex is used for floor capacity checks.
 */
typedef struct {
    int active_words_count;
    int character_tasks_count;
    CharacterTask tasks[MAX_WORDS_TOTAL]; 
    pthread_mutex_t floor_mutex;
} Floor;

/*
 * Elevator structure (Can be shared for Delivery and Reposition).
 * The direction, current floor, and elements inside the elevator are tracked.
 */
typedef struct {
    int current_floor;
    int direction; /* 1 for UP, -1 for DOWN, 0 for IDLE */
    int current_load;
    pthread_mutex_t elevator_mutex;
    pthread_cond_t elevator_cond;
} Elevator;

/*
  * The main Shared Memory structure containing all data across the system.
 * Limits from arguments, word list, and process statistics are located here.
 */
typedef struct {
    int num_floors;
    int max_words_per_floor;
    int total_words_in_file;
    int completed_words_count;
    int total_retries;
    int total_chars_transported;
    
    int max_delivery_capacity;
    int max_reposition_capacity;
    int lc_arg_count; 
    int lc_count_per_floor[MAX_FLOORS]; 
    int delivery_requests[MAX_FLOORS];
    int reposition_requests[MAX_FLOORS];

    Word words[MAX_WORDS_TOTAL];
    Floor floors[MAX_FLOORS];
    
    Elevator delivery_elevator;
    Elevator reposition_elevator;
    
    int shutdown_flag;
    pthread_mutex_t system_mutex;
} SystemState;

#endif /* HW3_H */

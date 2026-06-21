#include "hw3.h"
pid_t parent_pid;
/*
 * Global pointer representing the system state. To be used in the signal handler (Ctrl+C).
 * Required for cleanup operations to prevent memory leaks and zombie processes.
 * shm_fd is the shared memory file descriptor and initialized with a unique name.
 */
SystemState *system_state = NULL;
int shm_fd = -1;
const char *SHM_NAME = "/hw3_shmem_yener";

/*
 * Prototypes of worker processes (Child Processes).
 * These routines will be written in detail in separate files or further in the code.
 * They are declared here to maintain the modular structure of the system.
 */
void word_carrier_routine(int floor_id, int proc_id);
void letter_carrier_routine(int floor_id, int proc_id);
void sorting_routine(int floor_id, int proc_id);
void delivery_elevator_routine();
void reposition_elevator_routine();

/*
 * Signal handler function (for Ctrl+C).
 * Sets the shutdown flag to 1 for a graceful termination of the system.
 */
void handle_sigint(int sig) {
    (void)sig; 
    
    if (system_state != NULL) {
        system_state->shutdown_flag = 1;
        
        /*
         * We ensure that only the Parent process prints this message to the terminal.
         */
        if (getpid() == parent_pid) {
            if (write(STDOUT_FILENO, "\n[Parent] Ctrl+C caught. Initiating graceful shutdown...\n", 57) < 0) {}
        }
    }
}

/*
 * Function that parses and validates command-line arguments.
 * Uses getopt to assign all capacity and limit parameters to variables.
 * Terminates the program with an error code if missing or invalid arguments are entered.
 */
void parse_arguments(int argc, char *argv[], int *f, int *w, int *l, int *s, int *c, int *d, int *r, char **input, char **output) {
    int opt;
    while ((opt = getopt(argc, argv, "f:w:l:s:c:d:r:i:o:")) != -1) {
        switch (opt) {
            case 'f': *f = atoi(optarg); break;
            case 'w': *w = atoi(optarg); break;
            case 'l': *l = atoi(optarg); break;
            case 's': *s = atoi(optarg); break;
            case 'c': *c = atoi(optarg); break;
            case 'd': *d = atoi(optarg); break;
            case 'r': *r = atoi(optarg); break;
            case 'i': *input = optarg; break;
            case 'o': *output = optarg; break;
            default:
                fprintf(stderr, "Kullanim / Usage: %s -f <floors> -w <wc> -l <lc> -s <sp> -c <cap> -d <del> -r <rep> -i <in> -o <out>\n", argv[0]);
                exit(EXIT_FAILURE);
        }
    }

    if (*f < 1 || *w < 1 || *l < 1 || *s < 1 || *c < 1 || *d < 1 || *r < 1) {
        fprintf(stderr, "Hata: Tum sayisal parametreler >= 1 olmalidir.\n");
        fprintf(stderr, "Error: All numerical parameters must be >= 1.\n");
        exit(EXIT_FAILURE);
    }

    if (*input == NULL || *output == NULL) {
        fprintf(stderr, "Hata: Giris ve cikis dosyalari belirtilmelidir.\n");
        fprintf(stderr, "Error: Input and output files must be specified.\n");
        exit(EXIT_FAILURE);
    }
    
    if (access(*input, R_OK) == -1) {
        perror("Hata: Giris dosyasi okunamiyor / Error: Cannot read input file");
        exit(EXIT_FAILURE);
    }
}

/*
 * Function that initializes and sets up the Shared Memory.
 * Memory space is mapped to the system using POSIX shm_open and mmap.
 * Initially, the entire memory space is filled with zeros (memset).
 */
void init_shared_memory() {
    shm_fd = shm_open(SHM_NAME, O_CREAT | O_RDWR, 0666);
    if (shm_fd == -1) {
        perror("shm_open failed");
        exit(EXIT_FAILURE);
    }

    if (ftruncate(shm_fd, sizeof(SystemState)) == -1) {
        perror("ftruncate failed");
        exit(EXIT_FAILURE);
    }

    system_state = mmap(NULL, sizeof(SystemState), PROT_READ | PROT_WRITE, MAP_SHARED, shm_fd, 0);
    if (system_state == MAP_FAILED) {
        perror("mmap failed");
        exit(EXIT_FAILURE);
    }

    memset(system_state, 0, sizeof(SystemState));
}

/*
 * Function that initializes Inter-process synchronization tools.
 * Mutex attributes must be set to PTHREAD_PROCESS_SHARED.
 * Locks are created for the system globally, floors, words, and elevators.
 */
void init_sync_primitives(int num_floors) {
    pthread_mutexattr_t mutex_attr;
    pthread_condattr_t cond_attr;

    pthread_mutexattr_init(&mutex_attr);
    pthread_mutexattr_setpshared(&mutex_attr, PTHREAD_PROCESS_SHARED);
    
    pthread_condattr_init(&cond_attr);
    pthread_condattr_setpshared(&cond_attr, PTHREAD_PROCESS_SHARED);

    pthread_mutex_init(&system_state->system_mutex, &mutex_attr);
    
    for (int i = 0; i < num_floors; i++) {
        pthread_mutex_init(&system_state->floors[i].floor_mutex, &mutex_attr);
    }
    
    for (int i = 0; i < MAX_WORDS_TOTAL; i++) {
        pthread_mutex_init(&system_state->words[i].word_mutex, &mutex_attr);
    }

    pthread_mutex_init(&system_state->delivery_elevator.elevator_mutex, &mutex_attr);
    pthread_cond_init(&system_state->delivery_elevator.elevator_cond, &cond_attr);
    
    pthread_mutex_init(&system_state->reposition_elevator.elevator_mutex, &mutex_attr);
    pthread_cond_init(&system_state->reposition_elevator.elevator_cond, &cond_attr);

    pthread_mutexattr_destroy(&mutex_attr);
    pthread_condattr_destroy(&cond_attr);
}

/*
 * Function that reads the input file and loads it into shared memory (SystemState).
 * Each line in the file is read, converted to a word structure, and initial values are assigned.
 * In case of an error (file not found, etc.), the program is terminated.
 */
void read_input_file(const char *filename) {
    FILE *file = fopen(filename, "r");
    if (!file) {
        perror("Giris dosyasi acilamadi / Could not open input file");
        exit(EXIT_FAILURE);
    }

    int id, sort_floor;
    char word_str[MAX_WORD_LEN];
    int count = 0;

    while (fscanf(file, "%d %s %d", &id, word_str, &sort_floor) == 3) {
        system_state->words[count].word_id = id;
        strcpy(system_state->words[count].original_word, word_str);
        system_state->words[count].sorting_floor = sort_floor;
        system_state->words[count].word_length = strlen(word_str);
        
        system_state->words[count].claimed = 0;
        system_state->words[count].admitted = 0;
        system_state->words[count].completed = 0;
        
        memset(system_state->words[count].sorting_area, 0, MAX_WORD_LEN);
        memset(system_state->words[count].occupied, 0, sizeof(int) * MAX_WORD_LEN);
        memset(system_state->words[count].fixed, 0, sizeof(int) * MAX_WORD_LEN);
        
        count++;
        if (count >= MAX_WORDS_TOTAL) break;
    }
    
    system_state->total_words_in_file = count;
    fclose(file);
    printf("Input file is being read...\n");
}

/*
 * Helper function that sorts words first by destination floor, then by ID.
 * Designed to be used with the qsort algorithm.
 * This sorting is essential for the output file to be in the desired format.
 */
int compare_words(const void *a, const void *b) {
    Word *w1 = (Word *)a;
    Word *w2 = (Word *)b;
    if (w1->sorting_floor != w2->sorting_floor) {
        return w1->sorting_floor - w2->sorting_floor;
    }
    return w1->word_id - w2->word_id;
}

/*
 * Function to generate the output when all words are completed.
 * Words in memory are copied to a temporary array and sorted.
 * Sorted data is written to the output file in a formatted way.
 */
void generate_output_file(const char *filename) {
    printf("Output file is being created...\n");
    FILE *file = fopen(filename, "w");
    if (!file) {
        perror("Cikis dosyasi olusturulamadi / Could not create output file");
        return;
    }

    Word temp_words[MAX_WORDS_TOTAL];
    memcpy(temp_words, system_state->words, sizeof(Word) * system_state->total_words_in_file);
    
    qsort(temp_words, system_state->total_words_in_file, sizeof(Word), compare_words);

    for (int i = 0; i < system_state->total_words_in_file; i++) {
        fprintf(file, "%d %s %d\n", temp_words[i].word_id, temp_words[i].original_word, temp_words[i].sorting_floor);
    }
    fclose(file);
}

/*
 * The function that creates all child processes (fork).
 * Creates floor-based workers and the two system-wide elevators.
 * Only the Parent process can fork; children break the loop and go to their routines.
 */
void spawn_processes(int num_floors, int w_count, int l_count, int s_count) {
    printf("Processes are being created...\n");
    pid_t pid;

    for (int i = 0; i < num_floors; i++) {
        printf("Initializing Floor %d\n", i);
        
        for (int j = 0; j < w_count; j++) {
            pid = fork();
            if (pid == 0) { word_carrier_routine(i, j); exit(0); }
        }
        
        for (int j = 0; j < l_count; j++) {
            pid = fork();
            if (pid == 0) { letter_carrier_routine(i, j); exit(0); }
        }
        
        for (int j = 0; j < s_count; j++) {
            pid = fork();
            if (pid == 0) { sorting_routine(i, j); exit(0); }
        }
    }

    pid = fork();
    if (pid == 0) { delivery_elevator_routine(); exit(0); }

    pid = fork();
    if (pid == 0) { reposition_elevator_routine(); exit(0); }
}

/*
 * The function where the Parent process monitors and terminates the system.
 * Continuously checks the number of completed words.
 * UPDATED: Spawns new LCs if a floor becomes empty as per PDF rules.
 * Sends a shutdown signal to child processes when all words are done.
 */
void monitor_system(const char *output_file) {
    while (1) {
        pthread_mutex_lock(&system_state->system_mutex);
        int completed = system_state->completed_words_count;
        int total = system_state->total_words_in_file;
        int shutdown = system_state->shutdown_flag;
        
        
        for (int i = 0; i < system_state->num_floors; i++) {
            if (system_state->lc_count_per_floor[i] == 0 && !shutdown) {
                system_state->lc_count_per_floor[i] = system_state->lc_arg_count;
                for (int j = 0; j < system_state->lc_arg_count; j++) {
                    if (fork() == 0) { 
                        letter_carrier_routine(i, j + 100); 
                        exit(0); 
                    }
                }
                printf("[PID:%d] Parent process noticed floor %d is empty. Spawning %d new Letter-Carriers.\n", getpid(), i, system_state->lc_arg_count);
            }
        }
        pthread_mutex_unlock(&system_state->system_mutex);

        if (completed == total || shutdown == 1) break;
        usleep(100000); 
    }

    system_state->shutdown_flag = 1;
    
    pthread_cond_broadcast(&system_state->delivery_elevator.elevator_cond);
    pthread_cond_broadcast(&system_state->reposition_elevator.elevator_cond);

    printf("All words have been transported and sorted...\n");
    generate_output_file(output_file);
    
    printf("System Summary:\n");
    printf("Total words: %d\n", system_state->total_words_in_file);
    printf("Completed words: %d\n", system_state->completed_words_count);
    printf("Retries: %d\n", system_state->total_retries);
    printf("Characters transported: %d\n", system_state->total_chars_transported);
    
    while (wait(NULL) > 0);
    printf("Program terminated successfully.\n");
}

/*
 * Main function of the program. Calls setup operations in order.
 * Signal listener is set to properly manage operating system resources.
 * Shared memory is unlinked from memory when all operations are complete.
 */
int main(int argc, char *argv[]) {
	parent_pid = getpid();
    int num_floors = 0, word_carriers = 0, letter_carriers = 0, sorting_procs = 0;
    int floor_cap = 0, del_cap = 0, rep_cap = 0;
    char *input_file = NULL;
    char *output_file = NULL;

    signal(SIGINT, handle_sigint);

    parse_arguments(argc, argv, &num_floors, &word_carriers, &letter_carriers, 
                    &sorting_procs, &floor_cap, &del_cap, &rep_cap, &input_file, &output_file);

    printf("Program is starting...\n");
    init_shared_memory();
    
    system_state->num_floors = num_floors;
    system_state->max_words_per_floor = floor_cap;
    
    
    system_state->max_delivery_capacity = del_cap;
    system_state->max_reposition_capacity = rep_cap;
    system_state->lc_arg_count = letter_carriers;
    for (int i = 0; i < num_floors; i++) {
        system_state->lc_count_per_floor[i] = letter_carriers;
    }

    printf("Shared memory is initialized...\n");
    init_sync_primitives(num_floors);
    
    printf("Synchronization primitives are created...\n");
    printf("[PID:%d] Parent process started\n", getpid());

    read_input_file(input_file);
    spawn_processes(num_floors, word_carriers, letter_carriers, sorting_procs);
    monitor_system(output_file);

    shm_unlink(SHM_NAME);
    return 0;
}

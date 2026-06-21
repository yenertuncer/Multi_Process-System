#include "hw3.h"

extern SystemState *system_state;

extern void lock_floors(int floor1, int floor2);
extern void unlock_floors(int floor1, int floor2);

void sorting_routine(int floor_id, int proc_id) {
    while (1) {
        pthread_mutex_lock(&system_state->system_mutex);
        if (system_state->shutdown_flag || system_state->completed_words_count == system_state->total_words_in_file) {
            pthread_mutex_unlock(&system_state->system_mutex);
            break;
        }
        pthread_mutex_unlock(&system_state->system_mutex);

        int worked = 0; 

        for (int w = 0; w < system_state->total_words_in_file; w++) {
            Word *word = &system_state->words[w];
            
            if (word->sorting_floor != floor_id || word->admitted == 0 || word->completed == 1) {
                continue;
            }

            if (pthread_mutex_trylock(&word->word_mutex) == 0) {
                if (word->sorting_floor == floor_id && word->admitted == 1 && word->completed == 0) {
                    worked = 1;
                    
                    for (int i = 0; i < word->word_length; i++) {
                        if (word->occupied[i] == 0 || word->fixed[i] == 1) continue;
                        
                        char c = word->sorting_area[i];
                        
                        if (c == word->original_word[i]) {
                            word->fixed[i] = 1;
                            printf("[PID:%d] Sorting-process_%d fixed char '%c' of word %d on floor %d\n", 
                                   getpid(), proc_id, c, word->word_id, floor_id);
                        } 
                        else {
                            int target_idx = -1;
                            
                            for (int j = 0; j < word->word_length; j++) {
                                if (word->original_word[j] == c && word->fixed[j] == 0) {
                                    target_idx = j;
                                    if (word->occupied[j] == 0) break; 
                                }
                            }

                            if (target_idx != -1) {
                                if (word->occupied[target_idx] == 0) {
                                    word->sorting_area[target_idx] = c;
                                    word->occupied[target_idx] = 1;
                                    
                                    word->sorting_area[i] = 0;
                                    word->occupied[i] = 0; 
                                    
                                    printf("[PID:%d] Sorting-process_%d moved char '%c' to correct index\n", getpid(), proc_id, c);
                                } 
                                else if (word->fixed[target_idx] == 0) {
                                    char temp = word->sorting_area[target_idx];
                                    word->sorting_area[target_idx] = c;
                                    word->sorting_area[i] = temp;
                                    
                                    printf("[PID:%d] Sorting-process_%d swapped char '%c' with another non-fixed char\n", getpid(), proc_id, c);
                                }
                            }
                        }
                    }

                    int all_fixed = 1;
                    for (int k = 0; k < word->word_length; k++) {
                        if (word->fixed[k] == 0) {
                            all_fixed = 0; 
                            break;
                        }
                    }

                    if (all_fixed) {
                        word->completed = 1;
                        printf("[PID:%d] Word %d COMPLETED\n", getpid(), word->word_id);
                        
                        lock_floors(word->arrival_floor, word->sorting_floor);
                        
                        system_state->floors[word->arrival_floor].active_words_count--;
                        if (word->arrival_floor != word->sorting_floor) {
                            system_state->floors[word->sorting_floor].active_words_count--;
                        }
                        
                        unlock_floors(word->arrival_floor, word->sorting_floor);

                        pthread_mutex_lock(&system_state->system_mutex);
                        system_state->completed_words_count++;
                        pthread_mutex_unlock(&system_state->system_mutex);
                    }
                }
                pthread_mutex_unlock(&word->word_mutex);
            }
        }
        
        if (!worked) {
            usleep(50000); 
        }
    }
}

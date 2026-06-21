#include "hw3.h"

extern SystemState *system_state;

void lock_floors(int floor1, int floor2) {
    if (floor1 == floor2) {
        pthread_mutex_lock(&system_state->floors[floor1].floor_mutex);
    } else if (floor1 < floor2) {
        pthread_mutex_lock(&system_state->floors[floor1].floor_mutex);
        pthread_mutex_lock(&system_state->floors[floor2].floor_mutex);
    } else {
        pthread_mutex_lock(&system_state->floors[floor2].floor_mutex);
        pthread_mutex_lock(&system_state->floors[floor1].floor_mutex);
    }
}

void unlock_floors(int floor1, int floor2) {
    if (floor1 == floor2) {
        pthread_mutex_unlock(&system_state->floors[floor1].floor_mutex);
    } else {
        pthread_mutex_unlock(&system_state->floors[floor1].floor_mutex);
        pthread_mutex_unlock(&system_state->floors[floor2].floor_mutex);
    }
}


void word_carrier_routine(int floor_id, int proc_id) {
    (void)proc_id;
	int current_word_index = 0;

    while (1) {
        pthread_mutex_lock(&system_state->system_mutex);
        if (system_state->shutdown_flag || system_state->completed_words_count == system_state->total_words_in_file) {
            pthread_mutex_unlock(&system_state->system_mutex);
            break;
        }
        pthread_mutex_unlock(&system_state->system_mutex);

        Word *word = &system_state->words[current_word_index];
        int sorting_floor = word->sorting_floor;

        pthread_mutex_lock(&word->word_mutex);
        if (word->claimed == 0 && word->admitted == 0 && word->completed == 0) {
            word->claimed = 1;
            pthread_mutex_unlock(&word->word_mutex);
            
            lock_floors(floor_id, sorting_floor);

            if (system_state->floors[floor_id].active_words_count < system_state->max_words_per_floor &&
                system_state->floors[sorting_floor].active_words_count < system_state->max_words_per_floor) {
                
                system_state->floors[floor_id].active_words_count++;
                if (floor_id != sorting_floor) {
                    system_state->floors[sorting_floor].active_words_count++;
                }

                pthread_mutex_lock(&word->word_mutex);
                word->admitted = 1;
                word->arrival_floor = floor_id;
                pthread_mutex_unlock(&word->word_mutex);

                printf("[PID:%d] Word %d admitted to floor %d (sorting floor: %d)\n", getpid(), word->word_id, floor_id, sorting_floor);

                for (int i = 0; i < word->word_length; i++) {
                    
                    int task_idx = -1;
                    for (int j = 0; j < MAX_WORDS_TOTAL; j++) {
                        if (system_state->floors[floor_id].tasks[j].is_active == 0) {
                            task_idx = j;
                            break;
                        }
                    }
                    
                    if (task_idx != -1) {
                        system_state->floors[floor_id].tasks[task_idx].word_id = word->word_id;
                        system_state->floors[floor_id].tasks[task_idx].character = word->original_word[i];
                        system_state->floors[floor_id].tasks[task_idx].original_index = i;
                        system_state->floors[floor_id].tasks[task_idx].source_floor = floor_id;
                        system_state->floors[floor_id].tasks[task_idx].dest_floor = sorting_floor;
                        system_state->floors[floor_id].tasks[task_idx].is_active = 1;
                        system_state->floors[floor_id].character_tasks_count++;
                    }
                }
            } else {
                pthread_mutex_lock(&word->word_mutex);
                word->claimed = 0;
                pthread_mutex_unlock(&word->word_mutex);

                pthread_mutex_lock(&system_state->system_mutex);
                system_state->total_retries++;
                pthread_mutex_unlock(&system_state->system_mutex);
            }
            unlock_floors(floor_id, sorting_floor);
        } else {
            pthread_mutex_unlock(&word->word_mutex);
        }

        current_word_index = (current_word_index + 1) % system_state->total_words_in_file;
        usleep(50000); 
    }
}

/*
 * The main execution loop of the Letter-Carrier process.
 * Actual Elevator Synchronization, Capacity and Waiting Mechanism Added
 */
void letter_carrier_routine(int initial_floor_id, int proc_id) {
    int current_floor = initial_floor_id;

    while (1) {
        pthread_mutex_lock(&system_state->system_mutex);
        if (system_state->shutdown_flag || system_state->completed_words_count == system_state->total_words_in_file) {
            pthread_mutex_unlock(&system_state->system_mutex);
            break;
        }
        pthread_mutex_unlock(&system_state->system_mutex);

        int found_task = 0;
        CharacterTask my_task;

        pthread_mutex_lock(&system_state->floors[current_floor].floor_mutex);
        
        for (int i = 0; i < MAX_WORDS_TOTAL; i++) {
            if (system_state->floors[current_floor].tasks[i].is_active == 1) {
                my_task = system_state->floors[current_floor].tasks[i];
                system_state->floors[current_floor].tasks[i].is_active = 0; 
                found_task = 1;
                break;
            }
        }
        pthread_mutex_unlock(&system_state->floors[current_floor].floor_mutex);

        if (found_task) {
            /* If target floor and current floor are different, wait for Delivery elevator */
            if (my_task.dest_floor != current_floor) {
                printf("[PID:%d] Letter-carrier_%d requested delivery elevator from floor %d to floor %d\n", 
                       getpid(), proc_id, current_floor, my_task.dest_floor);
                
                
                pthread_mutex_lock(&system_state->system_mutex);
                system_state->delivery_requests[current_floor]++;
                pthread_mutex_unlock(&system_state->system_mutex);

                pthread_mutex_lock(&system_state->delivery_elevator.elevator_mutex);
                
                
                // Wait for elevator to arrive at current floor and check CAPACITY
                while ((system_state->delivery_elevator.current_floor != current_floor || 
                        system_state->delivery_elevator.current_load >= system_state->max_delivery_capacity) 
                        && !system_state->shutdown_flag) {
                    pthread_cond_wait(&system_state->delivery_elevator.elevator_cond, &system_state->delivery_elevator.elevator_mutex);
                }
                
                
                if (!system_state->shutdown_flag) {
                    system_state->delivery_elevator.current_load++;
                    pthread_mutex_lock(&system_state->system_mutex);
                    system_state->delivery_requests[current_floor]--;
                    pthread_mutex_unlock(&system_state->system_mutex);
                }
                
                // Boarded, wait to reach destination floor
                while (system_state->delivery_elevator.current_floor != my_task.dest_floor && !system_state->shutdown_flag) {
                    pthread_cond_wait(&system_state->delivery_elevator.elevator_cond, &system_state->delivery_elevator.elevator_mutex);
                }
                
                
                if (!system_state->shutdown_flag) {
                    system_state->delivery_elevator.current_load--;
                }
                pthread_mutex_unlock(&system_state->delivery_elevator.elevator_mutex);
                
                
                pthread_mutex_lock(&system_state->system_mutex);
                system_state->lc_count_per_floor[current_floor]--;
                current_floor = my_task.dest_floor; 
                system_state->lc_count_per_floor[current_floor]++;
                pthread_mutex_unlock(&system_state->system_mutex);
            }

            
            if (!system_state->shutdown_flag) {
                int target_word_index = -1;
                for (int i = 0; i < system_state->total_words_in_file; i++) {
                    if (system_state->words[i].word_id == my_task.word_id) {
                        target_word_index = i;
                        break;
                    }
                }

                if (target_word_index != -1) {
                    Word *w = &system_state->words[target_word_index];
                    pthread_mutex_lock(&w->word_mutex);
                    for (int k = 0; k < w->word_length; k++) {
                        if (w->occupied[k] == 0 && w->fixed[k] == 0) {
                            w->sorting_area[k] = my_task.character;
                            w->occupied[k] = 1;
                            break;
                        }
                    }
                    pthread_mutex_unlock(&w->word_mutex);
                    
                    pthread_mutex_lock(&system_state->system_mutex);
                    system_state->total_chars_transported++;
                    pthread_mutex_unlock(&system_state->system_mutex);
                }
            }
        } else {
            /* 
             * If no letter found (Idle state), wait for Reposition elevator 
             */
            
            int target_floor = rand() % system_state->num_floors;
            while(target_floor == current_floor && system_state->num_floors > 1) {
                target_floor = rand() % system_state->num_floors;
            }

            pthread_mutex_lock(&system_state->system_mutex);
            system_state->reposition_requests[current_floor]++;
            pthread_mutex_unlock(&system_state->system_mutex);

            pthread_mutex_lock(&system_state->reposition_elevator.elevator_mutex);
            
            // Wait for elevator and capacity
            while ((system_state->reposition_elevator.current_floor != current_floor || 
                    system_state->reposition_elevator.current_load >= system_state->max_reposition_capacity) 
                    && !system_state->shutdown_flag) {
                pthread_cond_wait(&system_state->reposition_elevator.elevator_cond, &system_state->reposition_elevator.elevator_mutex);
            }
            
            if (!system_state->shutdown_flag) {
                system_state->reposition_elevator.current_load++;
                pthread_mutex_lock(&system_state->system_mutex);
                system_state->reposition_requests[current_floor]--;
                pthread_mutex_unlock(&system_state->system_mutex);
            }
            
            
            // Boarded, wait for elevator to reach random target
            while (system_state->reposition_elevator.current_floor != target_floor && !system_state->shutdown_flag) {
                pthread_cond_wait(&system_state->reposition_elevator.elevator_cond, &system_state->reposition_elevator.elevator_mutex);
            }
            
            if (!system_state->shutdown_flag) {
                system_state->reposition_elevator.current_load--;
            }
            pthread_mutex_unlock(&system_state->reposition_elevator.elevator_mutex);
            
            
            pthread_mutex_lock(&system_state->system_mutex);
            system_state->lc_count_per_floor[current_floor]--;
            current_floor = target_floor;
            system_state->lc_count_per_floor[current_floor]++;
            pthread_mutex_unlock(&system_state->system_mutex);
        }
    }
}

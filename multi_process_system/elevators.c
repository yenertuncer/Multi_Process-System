#include "hw3.h"

extern SystemState *system_state;

/*
 * The main execution loop of the Delivery Elevator process.
 * Serves only Letter-Carrier processes transporting characters.
 * ( Works with Smart SCAN algorithm, waits IDLE if no requests.)
 */
void delivery_elevator_routine() {
    printf("[PID:%d] Delivery elevator process started\n", getpid());
    
    Elevator *elev = &system_state->delivery_elevator;
    elev->current_floor = 0;
    elev->direction = 0; /* Initially IDLE */
    elev->current_load = 0;

    while (1) {
        
        pthread_mutex_lock(&system_state->system_mutex);
        if (system_state->shutdown_flag || system_state->completed_words_count == system_state->total_words_in_file) {
            pthread_mutex_unlock(&system_state->system_mutex);
            break;
        }
        
        /* Environment analysis for Smart SCAN */
        int requests_above = 0, requests_below = 0;
        for(int i = elev->current_floor + 1; i < system_state->num_floors; i++) {
            if(system_state->delivery_requests[i] > 0) requests_above = 1;
        }
        for(int i = 0; i < elev->current_floor; i++) {
            if(system_state->delivery_requests[i] > 0) requests_below = 1;
        }
        int req_here = system_state->delivery_requests[elev->current_floor] > 0;
        pthread_mutex_unlock(&system_state->system_mutex);

        pthread_mutex_lock(&elev->elevator_mutex);

      
        if (elev->current_load == 0 && !requests_above && !requests_below && !req_here) {
            elev->direction = 0; 
        } else {
            
            if (elev->direction == 0) {
                if (requests_above) elev->direction = 1;
                else if (requests_below) elev->direction = -1;
                else elev->direction = 1; 
            }

            
            if (elev->direction == 1) {
                if (elev->current_floor < system_state->num_floors - 1 && (requests_above || elev->current_load > 0)) {
                    elev->current_floor++;
                } else {
                    elev->direction = -1; /* Top reached, direction DOWN */
                    if (elev->current_floor > 0) elev->current_floor--;
                }
            } else if (elev->direction == -1) {
                if (elev->current_floor > 0 && (requests_below || elev->current_load > 0)) {
                    elev->current_floor--;
                } else {
                    elev->direction = 1; /* Bottom reached, direction UP */
                    if (elev->current_floor < system_state->num_floors - 1) elev->current_floor++;
                }
            }
        }

        
        pthread_cond_broadcast(&elev->elevator_cond);
        pthread_mutex_unlock(&elev->elevator_mutex);

        
        usleep(50000); 
    }
}


void reposition_elevator_routine() {
    printf("[PID:%d] Reposition elevator process started\n", getpid());
    
    Elevator *elev = &system_state->reposition_elevator;
    
    elev->current_floor = system_state->num_floors > 0 ? system_state->num_floors - 1 : 0; 
    elev->direction = 0; 
    elev->current_load = 0;

    while (1) {
        
        pthread_mutex_lock(&system_state->system_mutex);
        if (system_state->shutdown_flag || system_state->completed_words_count == system_state->total_words_in_file) {
            pthread_mutex_unlock(&system_state->system_mutex);
            break;
        }
        
        int requests_above = 0, requests_below = 0;
        for(int i = elev->current_floor + 1; i < system_state->num_floors; i++) {
            if(system_state->reposition_requests[i] > 0) requests_above = 1;
        }
        for(int i = 0; i < elev->current_floor; i++) {
            if(system_state->reposition_requests[i] > 0) requests_below = 1;
        }
        int req_here = system_state->reposition_requests[elev->current_floor] > 0;
        pthread_mutex_unlock(&system_state->system_mutex);

        pthread_mutex_lock(&elev->elevator_mutex);

        
        if (elev->current_load == 0 && !requests_above && !requests_below && !req_here) {
            elev->direction = 0; 
        } else {
            if (elev->direction == 0) {
                if (requests_above) elev->direction = 1;
                else if (requests_below) elev->direction = -1;
                else elev->direction = -1; 
            }

            if (elev->direction == 1) {
                if (elev->current_floor < system_state->num_floors - 1 && (requests_above || elev->current_load > 0)) {
                    elev->current_floor++;
                } else {
                    elev->direction = -1; 
                    if (elev->current_floor > 0) elev->current_floor--;
                }
            } else if (elev->direction == -1) {
                if (elev->current_floor > 0 && (requests_below || elev->current_load > 0)) {
                    elev->current_floor--;
                } else {
                    elev->direction = 1; 
                    if (elev->current_floor < system_state->num_floors - 1) elev->current_floor++;
                }
            }
        }

        
        pthread_cond_broadcast(&elev->elevator_cond);
        pthread_mutex_unlock(&elev->elevator_mutex);

        
        usleep(70000); 
    }
}

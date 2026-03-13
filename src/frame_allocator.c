#include "frame_allocator.h"
#include <stdlib.h>
#include <string.h>

/**
 * Crea e inicializa el allocator de frames
 */
frame_allocator_t* create_frame_allocator(int num_frames, int safe_mode) {
    frame_allocator_t *allocator = (frame_allocator_t*)malloc(sizeof(frame_allocator_t));
    if (!allocator) {
        return NULL;
    }
    
    allocator->total_frames = num_frames;
    allocator->free_frames = (int*)malloc(num_frames * sizeof(int));
    if (!allocator->free_frames) {
        free(allocator);
        return NULL;
    }
    
    // Inicialmente todos los frames están libres
    for (int i = 0; i < num_frames; i++) {
        allocator->free_frames[i] = i;
    }
    allocator->num_free = num_frames;
    
    // Inicializar cola FIFO vacía
    allocator->fifo_head = NULL;
    allocator->fifo_tail = NULL;
    
    // Inicializar mutex si estamos en modo SAFE
    if (safe_mode) {
        pthread_mutex_init(&allocator->lock, NULL);
    }
    
    return allocator;
}

/**
 * Libera memoria del allocator
 */
void destroy_frame_allocator(frame_allocator_t *allocator) {
    if (!allocator) {
        return;
    }
    
    // Liberar cola FIFO
    page_info_t *current = allocator->fifo_head;
    while (current) {
        page_info_t *next = current->next;
        free(current);
        current = next;
    }
    
    if (allocator->free_frames) {
        free(allocator->free_frames);
    }
    
    pthread_mutex_destroy(&allocator->lock);
    free(allocator);
}

/**
 * Agrega una página a la cola FIFO (al final)
 */
static void fifo_enqueue(frame_allocator_t *allocator, int thread_id, uint64_t vpn) {
    page_info_t *page = (page_info_t*)malloc(sizeof(page_info_t));
    if (!page) {
        return;  // Error de memoria, no deberíamos llegar aquí
    }
    
    page->thread_id = thread_id;
    page->vpn = vpn;
    page->next = NULL;
    
    if (allocator->fifo_tail == NULL) {
        // Cola vacía
        allocator->fifo_head = page;
        allocator->fifo_tail = page;
    } else {
        // Agregar al final
        allocator->fifo_tail->next = page;
        allocator->fifo_tail = page;
    }
}

/**
 * Remueve y retorna la página más antigua de la cola FIFO (del inicio)
 */
static page_info_t* fifo_dequeue(frame_allocator_t *allocator) {
    if (allocator->fifo_head == NULL) {
        return NULL;  // Cola vacía
    }
    
    page_info_t *page = allocator->fifo_head;
    allocator->fifo_head = page->next;
    
    if (allocator->fifo_head == NULL) {
        // Cola quedó vacía
        allocator->fifo_tail = NULL;
    }
    
    return page;
}

/**
 * Remueve una página específica de la cola FIFO
 */
static void fifo_remove(frame_allocator_t *allocator, int thread_id, uint64_t vpn) {
    if (allocator->fifo_head == NULL) {
        return;
    }
    
    page_info_t *prev = NULL;
    page_info_t *current = allocator->fifo_head;
    
    while (current) {
        if (current->thread_id == thread_id && current->vpn == vpn) {
            // Encontramos la página a remover
            if (prev == NULL) {
                // Es el primer elemento
                allocator->fifo_head = current->next;
                if (allocator->fifo_head == NULL) {
                    allocator->fifo_tail = NULL;
                }
            } else {
                prev->next = current->next;
                if (current->next == NULL) {
                    // Era el último elemento
                    allocator->fifo_tail = prev;
                }
            }
            free(current);
            return;
        }
        prev = current;
        current = current->next;
    }
}

/**
 * Asigna un frame libre
 * Si no hay frames libres, evicta usando FIFO
 * Retorna el número de frame asignado
 */
uint64_t allocate_frame(frame_allocator_t *allocator, int thread_id, uint64_t vpn,
                        int *evicted, int *evicted_thread_id, uint64_t *evicted_vpn) {
    *evicted = 0;
    uint64_t frame_number;
    
    // pthread_mutex_lock(&allocator->lock); se maneja en el caller si necesario
    
    if (allocator->num_free > 0) {
        // Hay frames libres, asignar uno
        allocator->num_free--;
        frame_number = allocator->free_frames[allocator->num_free];
        
        // Agregar a la cola FIFO
        fifo_enqueue(allocator, thread_id, vpn);
    } else {
        // No hay frames libres, evictar usando FIFO
        page_info_t *victim = fifo_dequeue(allocator);
        
        if (!victim) {
            // No deberíamos llegar aquí si el sistema está bien implementado
            return INVALID_FRAME;
        }
        
        frame_number = 0;  // Usaremos el primer frame disponible tras eviction
        *evicted = 1;
        *evicted_thread_id = victim->thread_id;
        *evicted_vpn = victim->vpn;
        
        free(victim);
        
        // Agregar la nueva página a la cola FIFO
        fifo_enqueue(allocator, thread_id, vpn);
    }
    
    // pthread_mutex_unlock(&allocator->lock); se maneja en el caller si necesario
    
    return frame_number;
}

/**
 * Libera un frame específico
 */
void free_frame(frame_allocator_t *allocator, uint64_t frame_number, 
                int thread_id, uint64_t vpn) {
    // pthread_mutex_lock(&allocator->lock); se maneja en el caller si necesario
    
    if (allocator->num_free < allocator->total_frames) {
        allocator->free_frames[allocator->num_free] = frame_number;
        allocator->num_free++;
        
        // Remover de la cola FIFO
        fifo_remove(allocator, thread_id, vpn);
    }
    
    // pthread_mutex_unlock(&allocator->lock); se maneja en el caller si necesario
}

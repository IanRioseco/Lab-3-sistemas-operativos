#ifndef FRAME_ALLOCATOR_H
#define FRAME_ALLOCATOR_H

#include <stdint.h>
#include <pthread.h>

#define INVALID_FRAME UINT64_MAX

// Información de una página en memoria
typedef struct page_info {
    int thread_id;
    uint64_t vpn;
    struct page_info *next;  // Para implementar cola FIFO
} page_info_t;

// Administrador de frames con política FIFO
typedef struct {
    int total_frames;
    int *free_frames;        // Array de frames libres
    int num_free;            // Número de frames libres
    
    // Cola FIFO para eviction
    page_info_t *fifo_head;  // Primer elemento (más antiguo)
    page_info_t *fifo_tail;  // Último elemento (más reciente)
    
    pthread_mutex_t lock;
} frame_allocator_t;

/**
 * Crea e inicializa el allocator de frames
 */
frame_allocator_t* create_frame_allocator(int num_frames, int safe_mode);

/**
 * Libera memoria del allocator
 */
void destroy_frame_allocator(frame_allocator_t *allocator);

/**
 * Asigna un frame libre
 * Si no hay frames libres, evicta usando FIFO
 * Retorna el número de frame asignado
 */
uint64_t allocate_frame(frame_allocator_t *allocator, int thread_id, uint64_t vpn,
                        int *evicted, int *evicted_thread_id, uint64_t *evicted_vpn);

/**
 * Libera un frame específico
 */
void free_frame(frame_allocator_t *allocator, uint64_t frame_number, 
                int thread_id, uint64_t vpn);

#endif // FRAME_ALLOCATOR_H

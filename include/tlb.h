#ifndef TLB_H
#define TLB_H

#include <stdint.h>

// Entrada de TLB
typedef struct {
    uint64_t vpn;           // Virtual Page Number
    uint64_t frame_number;  // Frame físico correspondiente
    int valid;              // 1 si la entrada es válida, 0 si está vacía
} tlb_entry_t;

// Estructura TLB con política FIFO
typedef struct {
    tlb_entry_t *entries;   // Arreglo circular para FIFO
    int size;               // Tamaño máximo de la TLB
    int next_index;         // Índice para la próxima inserción (FIFO)
    int count;              // Número de entradas válidas actuales
} tlb_t;

/**
 * Crea e inicializa una TLB
 */
tlb_t* create_tlb(int size);

/**
 * Libera memoria de TLB
 */
void destroy_tlb(tlb_t *tlb);

/**
 * Busca una traducción en la TLB
 * Retorna 1 si encuentra (hit), 0 si no encuentra (miss)
 */
int tlb_lookup(tlb_t *tlb, uint64_t vpn, uint64_t *frame_number);

/**
 * Inserta o actualiza una entrada en la TLB usando política FIFO
 */
void tlb_insert(tlb_t *tlb, uint64_t vpn, uint64_t frame_number);

/**
 * Invalida una entrada específica de la TLB (usado tras eviction)
 */
void tlb_invalidate(tlb_t *tlb, uint64_t vpn);

/**
 * Limpia completamente la TLB
 */
void tlb_flush(tlb_t *tlb);

#endif // TLB_H

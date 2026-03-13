#ifndef SEGMENTACION_H
#define SEGMENTACION_H

#include <stdint.h>
#include "simulator.h"

// Entrada de tabla de segmentos
typedef struct {
    uint64_t base;   // Dirección física base
    uint64_t limit;  // Límite del segmento en bytes
} segment_entry_t;

// Tabla de segmentos
typedef struct {
    segment_entry_t *segments;
    int num_segments;
} segment_table_t;

// Dirección virtual en segmentación
typedef struct {
    int seg_id;
    uint64_t offset;
} virtual_address_seg_t;

/**
 * Crea e inicializa una tabla de segmentos
 */
segment_table_t* create_segment_table(int num_segments, uint64_t *limits);

/**
 * Libera memoria de tabla de segmentos
 */
void destroy_segment_table(segment_table_t *table);

/**
 * Traduce dirección virtual a física en modo segmentación
 * Retorna 0 si hay segfault, 1 si la traducción es exitosa
 */
int translate_address_seg(segment_table_t *table, virtual_address_seg_t va, 
                          uint64_t *pa, uint64_t *time_ns);

/**
 * Simula accesos a memoria en modo segmentación
 */
void* segmentation_thread(void *arg);

#endif // SEGMENTACION_H

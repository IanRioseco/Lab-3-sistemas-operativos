#ifndef WORKLOADS_H
#define WORKLOADS_H

#include <stdint.h>
#include "simulator.h"
#include "segmentacion.h"

/**
 * Genera una dirección virtual según el workload especificado
 * Para segmentación, retorna un par (seg_id, offset)
 * Para paginación, retorna una dirección virtual completa
 */

/**
 * Genera dirección virtual en modo segmentación con workload uniform.
 * fault_rate (0-100): porcentaje de accesos que generan offset fuera de rango.
 */
virtual_address_seg_t generate_uniform_seg(int num_segments, uint64_t *limits, int fault_rate);

/**
 * Genera dirección virtual en modo segmentación con workload 80-20.
 * fault_rate (0-100): porcentaje de accesos que generan offset fuera de rango.
 */
virtual_address_seg_t generate_80_20_seg(int num_segments, uint64_t *limits, int fault_rate);

/**
 * Genera dirección virtual en modo paginación con workload uniform
 */
uint64_t generate_uniform_page(int num_pages, int page_size);

/**
 * Genera dirección virtual en modo paginación con workload 80-20
 */
uint64_t generate_80_20_page(int num_pages, int page_size);

/**
 * Inicializa el generador de números aleatorios para un thread
 * Opción 2 del documento: semilla derivada por thread_id
 */
void init_thread_random(unsigned int base_seed, int thread_id);

/**
 * Genera un número aleatorio thread-local
 */
int thread_rand(void);

#endif // WORKLOADS_H

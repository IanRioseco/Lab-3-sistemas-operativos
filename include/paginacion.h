#ifndef PAGINACION_H
#define PAGINACION_H

#include <stdint.h>
#include "simulator.h"
#include "tlb.h"
#include "frame_allocator.h"

// Entrada de tabla de páginas
typedef struct {
    uint64_t frame_number;  // Número del frame físico
    int valid;              // 1 si la página está en memoria, 0 si no
    int referenced;         // Bit de referencia (opcional)
    int dirty;              // Bit de modificación (opcional)
} page_table_entry_t;

// Tabla de páginas
typedef struct {
    page_table_entry_t *entries;  // Arreglo indexado por VPN
    int num_pages;                // Número de páginas virtuales
} page_table_t;

// Datos específicos de paginación por thread
typedef struct {
    int thread_id;
    config_t *config;
    metrics_t *global_metrics;
    thread_metrics_t *local_metrics;  // Apunta a global_metrics->per_thread[thread_id]
    page_table_t *page_table;
    tlb_t *tlb;
    frame_allocator_t *frame_allocator;
} paging_thread_data_t;

/**
 * Crea e inicializa una tabla de páginas
 */
page_table_t* create_page_table(int num_pages);

/**
 * Libera memoria de tabla de páginas
 */
void destroy_page_table(page_table_t *table);

/**
 * Resultado detallado de una traducción (para métricas por thread)
 */
typedef struct {
    int tlb_hit;      // 1 si fue TLB hit
    int tlb_miss;     // 1 si fue TLB miss (con TLB activa)
    int page_fault;   // 1 si ocurrió page fault
    int eviction;     // 1 si se evictó una página
} translate_result_t;

/**
 * Traduce dirección virtual a física en modo paginación
 * Maneja TLB, page table, page faults y eviction
 * result (opcional) se rellena con contadores para métricas por thread
 */
int translate_address_page(paging_thread_data_t *data, uint64_t va,
                           uint64_t *pa, uint64_t *time_ns,
                           translate_result_t *result);

/**
 * Maneja un page fault: asigna frame, simula carga desde disco
 * Retorna 1 si hubo evictión, 0 si no
 */
int handle_page_fault(paging_thread_data_t *data, uint64_t vpn);

/**
 * Simula accesos a memoria en modo paginación
 */
void* paging_thread(void *arg);

#endif // PAGINACION_H

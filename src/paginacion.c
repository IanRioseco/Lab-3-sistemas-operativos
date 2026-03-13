#include "paginacion.h"
#include "workloads.h"
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define INVALID_FRAME UINT64_MAX
#define PAGE_FAULT_DELAY_MS_MIN 1
#define PAGE_FAULT_DELAY_MS_MAX 5

/**
 * Crea e inicializa una tabla de páginas
 */
page_table_t* create_page_table(int num_pages) {
    page_table_t *table = (page_table_t*)malloc(sizeof(page_table_t));
    if (!table) {
        return NULL;
    }
    
    table->entries = (page_table_entry_t*)calloc(num_pages, sizeof(page_table_entry_t));
    if (!table->entries) {
        free(table);
        return NULL;
    }
    
    table->num_pages = num_pages;
    
    // Inicialmente todas las páginas están marcadas como inválidas
    for (int i = 0; i < num_pages; i++) {
        table->entries[i].frame_number = INVALID_FRAME;
        table->entries[i].valid = 0;
        table->entries[i].referenced = 0;
        table->entries[i].dirty = 0;
    }
    
    return table;
}

/**
 * Libera memoria de tabla de páginas
 */
void destroy_page_table(page_table_t *table) {
    if (table) {
        if (table->entries) {
            free(table->entries);
        }
        free(table);
    }
}

/**
 * Simula el delay de carga de página desde disco (1-5 ms)
 */
static void simulate_disk_access(void) {
    int delay_ms = PAGE_FAULT_DELAY_MS_MIN + 
                   (rand() % (PAGE_FAULT_DELAY_MS_MAX - PAGE_FAULT_DELAY_MS_MIN + 1));
    
    struct timespec sleep_time;
    sleep_time.tv_sec = 0;
    sleep_time.tv_nsec = delay_ms * 1000000L;  // Convertir ms a ns
    nanosleep(&sleep_time, NULL);
}

/**
 * Maneja un page fault: asigna frame, simula carga desde disco
 */
int handle_page_fault(paging_thread_data_t *data, uint64_t vpn) {
    int evicted = 0;
    int evicted_thread_id = -1;
    uint64_t evicted_vpn = 0;
    uint64_t frame_number;
    
    // Bloquear frame allocator si estamos en modo SAFE
    if (!data->config->unsafe_mode) {
        pthread_mutex_lock(&data->frame_allocator->lock);
    }
    
    // Intentar asignar un frame
    frame_number = allocate_frame(data->frame_allocator, data->thread_id, vpn,
                                  &evicted, &evicted_thread_id, &evicted_vpn);
    
    if (!data->config->unsafe_mode) {
        pthread_mutex_unlock(&data->frame_allocator->lock);
    }
    
    // Si se evictó una página, necesitamos invalidarla
    if (evicted) {
        // Actualizar métricas de eviction
        if (!data->config->unsafe_mode) {
            pthread_mutex_lock(&data->global_metrics->lock);
        }
        data->global_metrics->evictions++;
        if (!data->config->unsafe_mode) {
            pthread_mutex_unlock(&data->global_metrics->lock);
        }
    }
    
    // Simular carga desde disco
    simulate_disk_access();
    
    // Actualizar tabla de páginas
    data->page_table->entries[vpn].frame_number = frame_number;
    data->page_table->entries[vpn].valid = 1;
    data->page_table->entries[vpn].referenced = 1;
    
    // Actualizar TLB con la nueva traducción
    if (data->tlb) {
        tlb_insert(data->tlb, vpn, frame_number);
    }

    return evicted;
}

/**
 * Traduce dirección virtual a física en modo paginación
 * Maneja TLB, page table, page faults y eviction
 */
int translate_address_page(paging_thread_data_t *data, uint64_t va,
                           uint64_t *pa, uint64_t *time_ns,
                           translate_result_t *result) {
    struct timespec start, end;
    clock_gettime(CLOCK_MONOTONIC, &start);

    if (result) { result->tlb_hit = 0; result->tlb_miss = 0;
                  result->page_fault = 0; result->eviction = 0; }
    // Descomponer dirección virtual en VPN y offset
    uint64_t vpn = va / data->config->page_size;
    uint64_t offset = va % data->config->page_size;
    
    // Verificar que VPN sea válido
    if (vpn >= (uint64_t)data->page_table->num_pages) {
        clock_gettime(CLOCK_MONOTONIC, &end);
        *time_ns = (end.tv_sec - start.tv_sec) * 1000000000UL + 
                   (end.tv_nsec - start.tv_nsec);
        return 0;  // Dirección inválida
    }
    
    uint64_t frame_number;
    
    // 1. Consultar TLB
    if (data->tlb && tlb_lookup(data->tlb, vpn, &frame_number)) {
        // TLB Hit
        if (result) result->tlb_hit = 1;
        if (!data->config->unsafe_mode) {
            pthread_mutex_lock(&data->global_metrics->lock);
        }
        data->global_metrics->tlb_hits++;
        if (!data->config->unsafe_mode) {
            pthread_mutex_unlock(&data->global_metrics->lock);
        }
    } else {
        // TLB Miss
        if (data->tlb) {
            if (result) result->tlb_miss = 1;
            if (!data->config->unsafe_mode) {
                pthread_mutex_lock(&data->global_metrics->lock);
            }
            data->global_metrics->tlb_misses++;
            if (!data->config->unsafe_mode) {
                pthread_mutex_unlock(&data->global_metrics->lock);
            }
        }
        
        // 2. Consultar tabla de páginas
        if (data->page_table->entries[vpn].valid) {
            // Página en memoria
            frame_number = data->page_table->entries[vpn].frame_number;
            
            // Actualizar TLB
            if (data->tlb) {
                tlb_insert(data->tlb, vpn, frame_number);
            }
        } else {
            // Page Fault
            if (result) result->page_fault = 1;
            if (!data->config->unsafe_mode) {
                pthread_mutex_lock(&data->global_metrics->lock);
            }
            data->global_metrics->page_faults++;
            if (!data->config->unsafe_mode) {
                pthread_mutex_unlock(&data->global_metrics->lock);
            }
            
            // Manejar page fault
            int had_eviction = handle_page_fault(data, vpn);
            if (result) result->eviction = had_eviction;
            frame_number = data->page_table->entries[vpn].frame_number;
        }
    }
    
    // 3. Calcular dirección física: PA = frame × page_size + offset
    *pa = (frame_number * data->config->page_size) + offset;
    
    clock_gettime(CLOCK_MONOTONIC, &end);
    *time_ns = (end.tv_sec - start.tv_sec) * 1000000000UL + 
               (end.tv_nsec - start.tv_nsec);
    
    return 1;  // Traducción exitosa
}

/**
 * Simula accesos a memoria en modo paginación
 */
void* paging_thread(void *arg) {
    paging_thread_data_t *data = (paging_thread_data_t*)arg;
    
    // Inicializar generador aleatorio para este thread
    init_thread_random(data->config->seed, data->thread_id);
    
    // Contadores locales del thread
    uint64_t local_time_ns = 0;
    uint64_t local_tlb_hits = 0;
    uint64_t local_tlb_misses = 0;
    uint64_t local_page_faults = 0;
    uint64_t local_evictions = 0;
    
    // Realizar ops_per_thread accesos
    for (int i = 0; i < data->config->ops_per_thread; i++) {
        // Generar dirección virtual según workload
        uint64_t va;
        if (data->config->workload == WORKLOAD_UNIFORM) {
            va = generate_uniform_page(data->config->num_pages, 
                                      data->config->page_size);
        } else {  // WORKLOAD_80_20
            va = generate_80_20_page(data->config->num_pages, 
                                    data->config->page_size);
        }
        
        // Traducir dirección
        uint64_t pa;
        uint64_t time_ns;
        translate_result_t res;
        translate_address_page(data, va, &pa, &time_ns, &res);
        
        // Acumular contadores locales
        local_time_ns += time_ns;
        local_tlb_hits    += res.tlb_hit;
        local_tlb_misses  += res.tlb_miss;
        local_page_faults += res.page_fault;
        local_evictions   += res.eviction;
    }
    
    // Actualizar métricas por thread (privadas, sin lock)
    if (data->local_metrics) {
        data->local_metrics->tlb_hits = local_tlb_hits;
        data->local_metrics->tlb_misses = local_tlb_misses;
        data->local_metrics->page_faults = local_page_faults;
        data->local_metrics->evictions = local_evictions;
        data->local_metrics->total_translation_time_ns = local_time_ns;
        data->local_metrics->total_ops = data->config->ops_per_thread;
    }

    // Actualizar métricas globales
    if (!data->config->unsafe_mode) {
        pthread_mutex_lock(&data->global_metrics->lock);
    }
    
    data->global_metrics->total_translation_time_ns += local_time_ns;
    data->global_metrics->total_ops += data->config->ops_per_thread;
    
    if (!data->config->unsafe_mode) {
        pthread_mutex_unlock(&data->global_metrics->lock);
    }
    
    return NULL;
}

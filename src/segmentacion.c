#include "segmentacion.h"
#include "workloads.h"
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define MEMORY_BASE_ADDRESS 0x100000  // Dirección base simulada de memoria física

/**
 * Crea e inicializa una tabla de segmentos
 */
segment_table_t* create_segment_table(int num_segments, uint64_t *limits) {
    segment_table_t *table = (segment_table_t*)malloc(sizeof(segment_table_t));
    if (!table) {
        return NULL;
    }
    
    table->segments = (segment_entry_t*)malloc(num_segments * sizeof(segment_entry_t));
    if (!table->segments) {
        free(table);
        return NULL;
    }
    
    table->num_segments = num_segments;
    
    // Asignar bases y límites para cada segmento
    uint64_t current_base = MEMORY_BASE_ADDRESS;
    for (int i = 0; i < num_segments; i++) {
        table->segments[i].base = current_base;
        table->segments[i].limit = limits[i];
        
        // La siguiente base comienza después del límite del segmento actual
        current_base += limits[i];
    }
    
    return table;
}

/**
 * Libera memoria de tabla de segmentos
 */
void destroy_segment_table(segment_table_t *table) {
    if (table) {
        if (table->segments) {
            free(table->segments);
        }
        free(table);
    }
}

/**
 * Traduce dirección virtual a física en modo segmentación
 * Retorna 0 si hay segfault, 1 si la traducción es exitosa
 */
int translate_address_seg(segment_table_t *table, virtual_address_seg_t va, 
                          uint64_t *pa, uint64_t *time_ns) {
    struct timespec start, end;
    clock_gettime(CLOCK_MONOTONIC, &start);
    
    // Verificar que el seg_id sea válido
    if (va.seg_id < 0 || va.seg_id >= table->num_segments) {
        clock_gettime(CLOCK_MONOTONIC, &end);
        *time_ns = (end.tv_sec - start.tv_sec) * 1000000000UL + 
                   (end.tv_nsec - start.tv_nsec);
        return 0;  // Segfault: segmento inválido
    }
    
    // Verificar límite del segmento
    if (va.offset >= table->segments[va.seg_id].limit) {
        clock_gettime(CLOCK_MONOTONIC, &end);
        *time_ns = (end.tv_sec - start.tv_sec) * 1000000000UL + 
                   (end.tv_nsec - start.tv_nsec);
        return 0;  // Segfault: offset excede límite
    }
    
    // Traducción exitosa: PA = base + offset
    *pa = table->segments[va.seg_id].base + va.offset;
    
    clock_gettime(CLOCK_MONOTONIC, &end);
    *time_ns = (end.tv_sec - start.tv_sec) * 1000000000UL + 
               (end.tv_nsec - start.tv_nsec);
    
    return 1;  // Traducción exitosa
}

/**
 * Simula accesos a memoria en modo segmentación
 */
void* segmentation_thread(void *arg) {
    thread_data_t *data = (thread_data_t*)arg;
    segment_table_t *seg_table = (segment_table_t*)data->translation_structure;
    
    // Inicializar generador aleatorio para este thread
    init_thread_random(data->config->seed, data->thread_id);
    
    // Contadores locales del thread
    uint64_t local_translations_ok = 0;
    uint64_t local_segfaults = 0;
    uint64_t local_time_ns = 0;
    
    // Realizar ops_per_thread accesos
    for (int i = 0; i < data->config->ops_per_thread; i++) {
        // Generar dirección virtual según workload
        virtual_address_seg_t va;
        if (data->config->workload == WORKLOAD_UNIFORM) {
            va = generate_uniform_seg(data->config->num_segments, 
                                     data->config->segment_limits,
                                     data->config->fault_rate);
        } else {  // WORKLOAD_80_20
            va = generate_80_20_seg(data->config->num_segments, 
                                   data->config->segment_limits,
                                   data->config->fault_rate);
        }
        
        // Traducir dirección
        uint64_t pa;
        uint64_t time_ns;
        int success = translate_address_seg(seg_table, va, &pa, &time_ns);
        
        // Actualizar contadores locales
        if (success) {
            local_translations_ok++;
        } else {
            local_segfaults++;
        }
        local_time_ns += time_ns;
    }
    
    // Actualizar métricas por thread (privadas, sin lock)
    if (data->local_metrics) {
        data->local_metrics->translations_ok = local_translations_ok;
        data->local_metrics->segfaults = local_segfaults;
        data->local_metrics->total_translation_time_ns = local_time_ns;
        data->local_metrics->total_ops = data->config->ops_per_thread;
    }

    // Actualizar métricas globales
    if (!data->config->unsafe_mode) {
        pthread_mutex_lock(&data->global_metrics->lock);
    }
    
    data->global_metrics->translations_ok += local_translations_ok;
    data->global_metrics->segfaults += local_segfaults;
    data->global_metrics->total_translation_time_ns += local_time_ns;
    data->global_metrics->total_ops += data->config->ops_per_thread;
    
    if (!data->config->unsafe_mode) {
        pthread_mutex_unlock(&data->global_metrics->lock);
    }
    
    return NULL;
}

#ifndef SIMULATOR_H
#define SIMULATOR_H

#include <stdint.h>
#include <pthread.h>

// Definición de modos de operación
typedef enum {
    MODE_SEGMENTATION,
    MODE_PAGING
} simulator_mode_t;

// Definición de workloads
typedef enum {
    WORKLOAD_UNIFORM,
    WORKLOAD_80_20
} workload_t;

// Configuración global del simulador
typedef struct {
    simulator_mode_t mode;
    int threads;
    int ops_per_thread;
    workload_t workload;
    unsigned int seed;
    int unsafe_mode;
    int show_stats;
    
    // Parámetros específicos de segmentación
    int num_segments;
    uint64_t *segment_limits;
    
    // Parámetros específicos de paginación
    int num_pages;
    int num_frames;
    int page_size;
    int tlb_size;

    // Porcentaje de accesos intencionalmente fuera de rango (0-100)
    // Solo aplica en modo segmentación con workload uniform/80-20
    int fault_rate;
} config_t;

// Métricas por thread (privadas, sin lock)
typedef struct {
    // Segmentación
    uint64_t translations_ok;
    uint64_t segfaults;
    
    // Paginación
    uint64_t tlb_hits;
    uint64_t tlb_misses;
    uint64_t page_faults;
    uint64_t evictions;
    
    // Comunes
    uint64_t total_translation_time_ns;
    uint64_t total_ops;
} thread_metrics_t;

// Métricas globales
typedef struct {
    // Segmentación
    uint64_t translations_ok;
    uint64_t segfaults;
    
    // Paginación
    uint64_t tlb_hits;
    uint64_t tlb_misses;
    uint64_t page_faults;
    uint64_t evictions;
    
    // Comunes
    uint64_t total_translation_time_ns;
    uint64_t total_ops;
    
    // Métricas por thread (arreglo de tamaño config->threads)
    thread_metrics_t *per_thread;
    
    pthread_mutex_t lock;
} metrics_t;

// Datos por thread
typedef struct {
    int thread_id;
    config_t *config;
    metrics_t *global_metrics;
    thread_metrics_t *local_metrics;  // Apunta a global_metrics->per_thread[thread_id]
    void *translation_structure;  // Tabla de segmentos o tabla de páginas
    void *tlb;  // Solo para paginación
} thread_data_t;

// Funciones principales
void parse_arguments(int argc, char *argv[], config_t *config);
void print_stats(config_t *config, metrics_t *metrics, double runtime_sec);
void save_summary_json(config_t *config, metrics_t *metrics, double runtime_sec);

#endif // SIMULATOR_H

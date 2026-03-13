#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <getopt.h>
#include <time.h>
#include "simulator.h"
#include "segmentacion.h"
#include "paginacion.h"
#include "workloads.h"

/**
 * Inicializa la configuración con valores por defecto
 */
static void init_default_config(config_t *config) {
    config->mode = MODE_PAGING;
    config->threads = 1;
    config->ops_per_thread = 1000;
    config->workload = WORKLOAD_UNIFORM;
    config->seed = 42;
    config->unsafe_mode = 0;
    config->show_stats = 0;
    
    // Segmentación defaults
    config->num_segments = 4;
    config->segment_limits = NULL;
    
    // Paginación defaults
    config->num_pages = 64;
    config->num_frames = 32;
    config->page_size = 4096;
    config->tlb_size = 16;

    // Tasa de fallos intencional (solo segmentación)
    config->fault_rate = 0;
}

/**
 * Parsea los límites de segmentos desde un string CSV
 */
static void parse_segment_limits(const char *csv, config_t *config) {
    // Contar número de elementos
    int count = 1;
    for (const char *p = csv; *p; p++) {
        if (*p == ',') count++;
    }
    
    config->segment_limits = (uint64_t*)malloc(count * sizeof(uint64_t));
    if (!config->segment_limits) {
        fprintf(stderr, "Error: No se pudo asignar memoria para límites de segmentos\n");
        exit(1);
    }
    
    char *csv_copy = strdup(csv);
    char *token = strtok(csv_copy, ",");
    int i = 0;
    while (token && i < count) {
        config->segment_limits[i++] = strtoull(token, NULL, 10);
        token = strtok(NULL, ",");
    }
    
    config->num_segments = count;
    free(csv_copy);
}

/**
 * Parsea argumentos de línea de comandos
 */
void parse_arguments(int argc, char *argv[], config_t *config) {
    static struct option long_options[] = {
        {"mode", required_argument, 0, 'm'},
        {"threads", required_argument, 0, 't'},
        {"ops-per-thread", required_argument, 0, 'o'},
        {"workload", required_argument, 0, 'w'},
        {"seed", required_argument, 0, 's'},
        {"unsafe", no_argument, 0, 'u'},
        {"stats", no_argument, 0, 'S'},
        {"segments", required_argument, 0, 'g'},
        {"seg-limits", required_argument, 0, 'l'},
        {"pages", required_argument, 0, 'p'},
        {"frames", required_argument, 0, 'f'},
        {"page-size", required_argument, 0, 'z'},
        {"tlb-size", required_argument, 0, 'b'},
        {"tlb-policy", required_argument, 0, 'T'},
        {"evict-policy", required_argument, 0, 'E'},
        {"fault-rate", required_argument, 0, 'F'},
        {0, 0, 0, 0}
    };
    
    int opt;
    int option_index = 0;
    
    while ((opt = getopt_long(argc, argv, "m:t:o:w:s:uSg:l:p:f:z:b:T:E:F:", 
                             long_options, &option_index)) != -1) {
        switch (opt) {
            case 'm':
                if (strcmp(optarg, "seg") == 0) {
                    config->mode = MODE_SEGMENTATION;
                } else if (strcmp(optarg, "page") == 0) {
                    config->mode = MODE_PAGING;
                } else {
                    fprintf(stderr, "Modo inválido: %s (use 'seg' o 'page')\n", optarg);
                    exit(1);
                }
                break;
            case 't':
                config->threads = atoi(optarg);
                break;
            case 'o':
                config->ops_per_thread = atoi(optarg);
                break;
            case 'w':
                if (strcmp(optarg, "uniform") == 0) {
                    config->workload = WORKLOAD_UNIFORM;
                } else if (strcmp(optarg, "80-20") == 0) {
                    config->workload = WORKLOAD_80_20;
                } else {
                    fprintf(stderr, "Workload inválido: %s\n", optarg);
                    exit(1);
                }
                break;
            case 's':
                config->seed = atoi(optarg);
                break;
            case 'u':
                config->unsafe_mode = 1;
                break;
            case 'S':
                config->show_stats = 1;
                break;
            case 'g':
                config->num_segments = atoi(optarg);
                break;
            case 'l':
                parse_segment_limits(optarg, config);
                break;
            case 'p':
                config->num_pages = atoi(optarg);
                break;
            case 'f':
                config->num_frames = atoi(optarg);
                break;
            case 'z':
                config->page_size = atoi(optarg);
                break;
            case 'b':
                config->tlb_size = atoi(optarg);
                break;
            case 'T':
            case 'E':
                // Solo FIFO soportado (valores ignorados si no son "fifo")
                if (strcmp(optarg, "fifo") != 0) {
                    fprintf(stderr, "Política inválida: %s (solo 'fifo' soportado)\n", optarg);
                    exit(1);
                }
                break;
            case 'F':
                config->fault_rate = atoi(optarg);
                if (config->fault_rate < 0) config->fault_rate = 0;
                if (config->fault_rate > 100) config->fault_rate = 100;
                break;
            default:
                fprintf(stderr, "Uso: %s --mode {seg|page} [opciones]\n", argv[0]);
                exit(1);
        }
    }
    
    // Validar configuración
    if (config->threads < 1) {
        fprintf(stderr, "Error: threads debe ser >= 1\n");
        exit(1);
    }
    if (config->ops_per_thread < 1) {
        fprintf(stderr, "Error: ops-per-thread debe ser >= 1\n");
        exit(1);
    }
    
    // Inicializar límites de segmentos si no fueron especificados
    if (config->mode == MODE_SEGMENTATION && config->segment_limits == NULL) {
        config->segment_limits = (uint64_t*)malloc(config->num_segments * sizeof(uint64_t));
        for (int i = 0; i < config->num_segments; i++) {
            config->segment_limits[i] = 4096;  // Default: 4KB por segmento
        }
    }
}

/**
 * Imprime estadísticas del simulador
 */
void print_stats(config_t *config, metrics_t *metrics, double runtime_sec) {
    printf("========================================\n");
    printf("SIMULADOR DE MEMORIA VIRTUAL\n");
    printf("Modo: %s\n", config->mode == MODE_SEGMENTATION ? "SEGMENTACIÓN" : "PAGINACIÓN");
    printf("========================================\n\n");
    
    printf("Configuración:\n");
    printf("  Threads: %d\n", config->threads);
    printf("  Ops por thread: %d\n", config->ops_per_thread);
    printf("  Workload: %s\n", config->workload == WORKLOAD_UNIFORM ? "uniform" : "80-20");
    printf("  Seed: %u\n", config->seed);
    printf("  Modo: %s\n", config->unsafe_mode ? "UNSAFE" : "SAFE");
    
    if (config->mode == MODE_SEGMENTATION) {
        printf("  Segmentos: %d\n", config->num_segments);
        printf("  Límites de segmentos:");
        for (int i = 0; i < config->num_segments; i++) {
            printf(" %lu", config->segment_limits[i]);
            if (i < config->num_segments - 1) printf(",");
        }
        printf("\n");
        if (config->fault_rate > 0)
            printf("  Tasa de fallos forzados: %d%%\n", config->fault_rate);
    } else {
        printf("  Páginas: %d\n", config->num_pages);
        printf("  Frames: %d\n", config->num_frames);
        printf("  Tamaño de página: %d\n", config->page_size);
        printf("  Tamaño de TLB: %d\n", config->tlb_size);
        printf("  Política TLB: fifo\n");
        printf("  Política eviction: fifo\n");
    }
    
    printf("\nMétricas Globales:\n");
    
    if (config->mode == MODE_SEGMENTATION) {
        printf("  Traducciones exitosas: %lu\n", metrics->translations_ok);
        printf("  Segfaults: %lu\n", metrics->segfaults);
    } else {
        printf("  TLB hits: %lu\n", metrics->tlb_hits);
        printf("  TLB misses: %lu\n", metrics->tlb_misses);
        uint64_t total_tlb_accesses = metrics->tlb_hits + metrics->tlb_misses;
        double hit_rate = total_tlb_accesses > 0 ? 
                         (double)metrics->tlb_hits / total_tlb_accesses : 0.0;
        printf("  Hit rate: %.2f%%\n", hit_rate * 100.0);
        printf("  Page faults: %lu\n", metrics->page_faults);
        printf("  Evictions: %lu\n", metrics->evictions);
    }
    
    double avg_time_ns = metrics->total_ops > 0 ? 
                        (double)metrics->total_translation_time_ns / metrics->total_ops : 0.0;
    double throughput = runtime_sec > 0.0 ? metrics->total_ops / runtime_sec : 0.0;
    
    printf("  Tiempo promedio de traducción: %.2f ns\n", avg_time_ns);
    printf("  Throughput: %.2f ops/seg\n", throughput);
    
    // Métricas por thread
    printf("\nMétricas por Thread:\n");
    for (int i = 0; i < config->threads; i++) {
        thread_metrics_t *tm = &metrics->per_thread[i];
        if (config->mode == MODE_SEGMENTATION) {
            double t_avg = tm->total_ops > 0 ?
                (double)tm->total_translation_time_ns / tm->total_ops : 0.0;
            printf("  Thread %d: ok=%lu  segfaults=%lu  avg=%.2f ns\n",
                   i, tm->translations_ok, tm->segfaults, t_avg);
        } else {
            uint64_t t_total_tlb = tm->tlb_hits + tm->tlb_misses;
            double t_hr = t_total_tlb > 0 ?
                (double)tm->tlb_hits / t_total_tlb * 100.0 : 0.0;
            double t_avg = tm->total_ops > 0 ?
                (double)tm->total_translation_time_ns / tm->total_ops : 0.0;
            printf("  Thread %d: tlb_hits=%lu  tlb_misses=%lu  "
                   "hit_rate=%.1f%%  page_faults=%lu  evictions=%lu  avg=%.2f ns\n",
                   i, tm->tlb_hits, tm->tlb_misses, t_hr,
                   tm->page_faults, tm->evictions, t_avg);
        }
    }

    printf("\nTiempo total: %.3f segundos\n", runtime_sec);
    printf("========================================\n");
}

/**
 * Guarda resumen en formato JSON
 */
void save_summary_json(config_t *config, metrics_t *metrics, double runtime_sec) {
    FILE *fp = fopen("out/summary.json", "w");
    if (!fp) {
        fprintf(stderr, "Error: No se pudo crear out/summary.json\n");
        return;
    }
    
    fprintf(fp, "{\n");
    fprintf(fp, "  \"mode\": \"%s\",\n", 
            config->mode == MODE_SEGMENTATION ? "seg" : "page");
    
    fprintf(fp, "  \"config\": {\n");
    fprintf(fp, "    \"threads\": %d,\n", config->threads);
    fprintf(fp, "    \"ops_per_thread\": %d,\n", config->ops_per_thread);
    fprintf(fp, "    \"workload\": \"%s\",\n", 
            config->workload == WORKLOAD_UNIFORM ? "uniform" : "80-20");
    fprintf(fp, "    \"seed\": %u,\n", config->seed);
    fprintf(fp, "    \"unsafe\": %s", config->unsafe_mode ? "true" : "false");
    
    if (config->mode == MODE_SEGMENTATION) {
        fprintf(fp, ",\n    \"segments\": %d,\n", config->num_segments);
        fprintf(fp, "    \"fault_rate\": %d\n", config->fault_rate);
    } else {
        fprintf(fp, ",\n    \"pages\": %d,\n", config->num_pages);
        fprintf(fp, "    \"frames\": %d,\n", config->num_frames);
        fprintf(fp, "    \"page_size\": %d,\n", config->page_size);
        fprintf(fp, "    \"tlb_size\": %d,\n", config->tlb_size);
        fprintf(fp, "    \"tlb_policy\": \"fifo\",\n");
        fprintf(fp, "    \"evict_policy\": \"fifo\"\n");
    }
    fprintf(fp, "  },\n");
    
    fprintf(fp, "  \"metrics\": {\n");
    if (config->mode == MODE_SEGMENTATION) {
        fprintf(fp, "    \"translations_ok\": %lu,\n", metrics->translations_ok);
        fprintf(fp, "    \"segfaults\": %lu", metrics->segfaults);
    } else {
        fprintf(fp, "    \"tlb_hits\": %lu,\n", metrics->tlb_hits);
        fprintf(fp, "    \"tlb_misses\": %lu,\n", metrics->tlb_misses);
        uint64_t total = metrics->tlb_hits + metrics->tlb_misses;
        double hit_rate = total > 0 ? (double)metrics->tlb_hits / total : 0.0;
        fprintf(fp, "    \"hit_rate\": %.4f,\n", hit_rate);
        fprintf(fp, "    \"page_faults\": %lu,\n", metrics->page_faults);
        fprintf(fp, "    \"evictions\": %lu", metrics->evictions);
    }
    
    double avg_time = metrics->total_ops > 0 ? 
                     (double)metrics->total_translation_time_ns / metrics->total_ops : 0.0;
    double throughput = runtime_sec > 0.0 ? metrics->total_ops / runtime_sec : 0.0;
    
    fprintf(fp, ",\n    \"avg_translation_time_ns\": %.2f,\n", avg_time);
    fprintf(fp, "    \"throughput_ops_sec\": %.2f\n", throughput);
    fprintf(fp, "  },\n");
    
    fprintf(fp, "  \"runtime_sec\": %.3f\n", runtime_sec);
    fprintf(fp, "}\n");
    
    fclose(fp);
}

/**
 * Ejecuta simulación en modo segmentación
 */
static void run_segmentation(config_t *config, metrics_t *metrics) {
    pthread_t *threads = (pthread_t*)malloc(config->threads * sizeof(pthread_t));
    thread_data_t *thread_data = (thread_data_t*)malloc(config->threads * sizeof(thread_data_t));
    
    // Crear estructuras por thread
    for (int i = 0; i < config->threads; i++) {
        thread_data[i].thread_id = i;
        thread_data[i].config = config;
        thread_data[i].global_metrics = metrics;
        thread_data[i].local_metrics = &metrics->per_thread[i];
        thread_data[i].translation_structure = 
            create_segment_table(config->num_segments, config->segment_limits);
        thread_data[i].tlb = NULL;  // No se usa en segmentación
        
        pthread_create(&threads[i], NULL, segmentation_thread, &thread_data[i]);
    }
    
    // Esperar a que terminen todos los threads
    for (int i = 0; i < config->threads; i++) {
        pthread_join(threads[i], NULL);
        destroy_segment_table((segment_table_t*)thread_data[i].translation_structure);
    }
    
    free(threads);
    free(thread_data);
}

/**
 * Ejecuta simulación en modo paginación
 */
static void run_paging(config_t *config, metrics_t *metrics) {
    pthread_t *threads = (pthread_t*)malloc(config->threads * sizeof(pthread_t));
    paging_thread_data_t *thread_data = 
        (paging_thread_data_t*)malloc(config->threads * sizeof(paging_thread_data_t));
    
    // Crear frame allocator global
    frame_allocator_t *frame_allocator = 
        create_frame_allocator(config->num_frames, !config->unsafe_mode);
    
    // Crear estructuras por thread
    for (int i = 0; i < config->threads; i++) {
        thread_data[i].thread_id = i;
        thread_data[i].config = config;
        thread_data[i].global_metrics = metrics;
        thread_data[i].local_metrics = &metrics->per_thread[i];
        thread_data[i].page_table = create_page_table(config->num_pages);
        thread_data[i].tlb = config->tlb_size > 0 ? 
                            create_tlb(config->tlb_size) : NULL;
        thread_data[i].frame_allocator = frame_allocator;
        
        pthread_create(&threads[i], NULL, paging_thread, &thread_data[i]);
    }
    
    // Esperar a que terminen todos los threads
    for (int i = 0; i < config->threads; i++) {
        pthread_join(threads[i], NULL);
        destroy_page_table(thread_data[i].page_table);
        if (thread_data[i].tlb) {
            destroy_tlb(thread_data[i].tlb);
        }
    }
    
    destroy_frame_allocator(frame_allocator);
    free(threads);
    free(thread_data);
}

int main(int argc, char *argv[]) {
    config_t config;
    metrics_t metrics;
    
    // Inicializar configuración
    init_default_config(&config);
    parse_arguments(argc, argv, &config);
    
    // Inicializar métricas globales
    memset(&metrics, 0, sizeof(metrics_t));
    metrics.per_thread = (thread_metrics_t*)calloc(config.threads, sizeof(thread_metrics_t));
    if (!metrics.per_thread) {
        fprintf(stderr, "Error: No se pudo asignar memoria para métricas por thread\n");
        return 1;
    }
    if (!config.unsafe_mode) {
        pthread_mutex_init(&metrics.lock, NULL);
    }
    
    // Inicializar generador aleatorio global
    srand(config.seed);
    
    // Medir tiempo de ejecución
    struct timespec start, end;
    clock_gettime(CLOCK_MONOTONIC, &start);
    
    // Ejecutar simulación según modo
    if (config.mode == MODE_SEGMENTATION) {
        run_segmentation(&config, &metrics);
    } else {
        run_paging(&config, &metrics);
    }
    
    clock_gettime(CLOCK_MONOTONIC, &end);
    double runtime_sec = (end.tv_sec - start.tv_sec) + 
                        (end.tv_nsec - start.tv_nsec) / 1000000000.0;
    
    // Mostrar estadísticas si se solicitó
    if (config.show_stats) {
        print_stats(&config, &metrics, runtime_sec);
    }
    
    // Guardar resumen JSON
    save_summary_json(&config, &metrics, runtime_sec);
    
    // Limpiar
    if (config.segment_limits) {
        free(config.segment_limits);
    }
    
    free(metrics.per_thread);
    
    if (!config.unsafe_mode) {
        pthread_mutex_destroy(&metrics.lock);
    }
    
    return 0;
}

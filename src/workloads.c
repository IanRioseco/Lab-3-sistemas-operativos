#include "workloads.h"
#include <stdlib.h>
#include <pthread.h>

// Thread-local storage para el estado del generador aleatorio
static __thread unsigned int thread_seed = 0;

/**
 * Inicializa el generador de números aleatorios para un thread específico
 * Implementa Opción 2: semilla derivada = base_seed + thread_id
 */
void init_thread_random(unsigned int base_seed, int thread_id) {
    thread_seed = base_seed + (unsigned int)thread_id;
}

/**
 * Generador de números aleatorios thread-local usando rand_r()
 */
int thread_rand(void) {
    return rand_r(&thread_seed);
}

/**
 * Genera dirección virtual en modo segmentación con distribución uniforme.
 * fault_rate (0-100): porcentaje de accesos con offset >= limit (segfault intencional).
 */
virtual_address_seg_t generate_uniform_seg(int num_segments, uint64_t *limits, int fault_rate) {
    virtual_address_seg_t va;
    
    // Seleccionar segmento aleatorio
    va.seg_id = thread_rand() % num_segments;
    
    // Decidir si este acceso debe generar segfault
    int force_fault = (fault_rate > 0) && ((thread_rand() % 100) < fault_rate);
    
    if (force_fault) {
        // Offset fuera de rango: limit + [0, limit)
        uint64_t lim = limits[va.seg_id] > 0 ? limits[va.seg_id] : 1;
        va.offset = lim + (uint64_t)(thread_rand() % (int)lim);
    } else {
        // Offset válido en [0, limit-1]
        if (limits[va.seg_id] > 0) {
            va.offset = thread_rand() % limits[va.seg_id];
        } else {
            va.offset = 0;
        }
    }
    
    return va;
}

/**
 * Genera dirección virtual en modo segmentación con patrón 80-20.
 * fault_rate (0-100): porcentaje de accesos con offset >= limit (segfault intencional).
 */
virtual_address_seg_t generate_80_20_seg(int num_segments, uint64_t *limits, int fault_rate) {
    virtual_address_seg_t va;
    
    // Calcular 20% de segmentos (mínimo 1)
    int hot_segments = (num_segments * 20) / 100;
    if (hot_segments < 1) hot_segments = 1;
    
    // 80% de probabilidad de estar en zona caliente
    int random_val = thread_rand() % 100;
    if (random_val < 80) {
        // Acceso a los primeros 20% de segmentos
        va.seg_id = thread_rand() % hot_segments;
    } else {
        // Acceso al resto de segmentos
        if (num_segments > hot_segments) {
            va.seg_id = hot_segments + (thread_rand() % (num_segments - hot_segments));
        } else {
            va.seg_id = thread_rand() % num_segments;
        }
    }
    
    // Decidir si este acceso debe generar segfault
    int force_fault = (fault_rate > 0) && ((thread_rand() % 100) < fault_rate);
    
    if (force_fault) {
        uint64_t lim = limits[va.seg_id] > 0 ? limits[va.seg_id] : 1;
        va.offset = lim + (uint64_t)(thread_rand() % (int)lim);
    } else {
        // Seleccionar offset aleatorio dentro del límite
        if (limits[va.seg_id] > 0) {
            va.offset = thread_rand() % limits[va.seg_id];
        } else {
            va.offset = 0;
        }
    }
    
    return va;
}

/**
 * Genera dirección virtual en modo paginación con distribución uniforme
 * Selecciona VPN aleatorio en [0, pages-1], luego offset en [0, page_size-1]
 */
uint64_t generate_uniform_page(int num_pages, int page_size) {
    // Generar VPN aleatorio
    uint64_t vpn = thread_rand() % num_pages;
    
    // Generar offset aleatorio dentro de la página
    uint64_t offset = thread_rand() % page_size;
    
    // Calcular dirección virtual: VA = VPN × page_size + offset
    uint64_t va = (vpn * page_size) + offset;
    
    return va;
}

/**
 * Genera dirección virtual en modo paginación con patrón 80-20
 * 80% de probabilidad de acceder a los primeros 20% de VPNs
 */
uint64_t generate_80_20_page(int num_pages, int page_size) {
    uint64_t vpn;
    
    // Calcular 20% de páginas (mínimo 1)
    int hot_pages = (num_pages * 20) / 100;
    if (hot_pages < 1) hot_pages = 1;
    
    // 80% de probabilidad de estar en zona caliente
    int random_val = thread_rand() % 100;
    if (random_val < 80) {
        // Acceso a los primeros 20% de páginas
        vpn = thread_rand() % hot_pages;
    } else {
        // Acceso al resto de páginas
        if (num_pages > hot_pages) {
            vpn = hot_pages + (thread_rand() % (num_pages - hot_pages));
        } else {
            vpn = thread_rand() % num_pages;
        }
    }
    
    // Generar offset aleatorio dentro de la página
    uint64_t offset = thread_rand() % page_size;
    
    // Calcular dirección virtual: VA = VPN × page_size + offset
    uint64_t va = (vpn * page_size) + offset;
    
    return va;
}

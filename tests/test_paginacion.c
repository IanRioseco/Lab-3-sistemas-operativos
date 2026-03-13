/**
 * test_paginacion.c
 * Tests unitarios para el módulo de paginación.
 *
 * Cubre:
 *   - TLB hit / miss después de cargar una entrada
 *   - Política FIFO de la TLB
 *   - Frame allocator: alloc / eviction (FIFO)
 *   - Page fault al acceder a página no mapeada
 *   - Eviction cuando los frames están llenos
 *   - Traducción de dirección virtual → física correcta
 *   - Workload uniform siempre genera VA válida
 */

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <pthread.h>
#include "paginacion.h"
#include "tlb.h"
#include "frame_allocator.h"
#include "simulator.h"
#include "workloads.h"

/* -------- Infraestructura de test mínima -------- */

static int tests_run    = 0;
static int tests_passed = 0;
static int tests_failed = 0;

#define ASSERT(cond, msg) do {                              \
    tests_run++;                                            \
    if (cond) {                                             \
        tests_passed++;                                     \
        printf("  [PASS] %s\n", msg);                       \
    } else {                                                \
        tests_failed++;                                     \
        printf("  [FAIL] %s  (linea %d)\n", msg, __LINE__);\
    }                                                       \
} while (0)

/* -------- Helpers -------- */

static config_t make_config(int pages, int frames, int page_size, int tlb_size) {
    config_t cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.mode           = MODE_PAGING;
    cfg.threads        = 1;
    cfg.ops_per_thread = 100;
    cfg.workload       = WORKLOAD_UNIFORM;
    cfg.seed           = 42;
    cfg.unsafe_mode    = 0;
    cfg.num_pages      = pages;
    cfg.num_frames     = frames;
    cfg.page_size      = page_size;
    cfg.tlb_size       = tlb_size;
    cfg.fault_rate     = 0;
    return cfg;
}

/* -------- Tests -------- */

static void test_frame_allocator(void) {
    printf("\n[test_frame_allocator]\n");

    int num_frames = 4;
    frame_allocator_t *fa = create_frame_allocator(num_frames, 1 /*safe*/);
    ASSERT(fa != NULL, "create_frame_allocator no retorna NULL");
    ASSERT(fa->num_free == num_frames, "todos los frames libres al inicio");

    int evicted = 0, evicted_tid = -1;
    uint64_t evicted_vpn = 0;

    uint64_t f0 = allocate_frame(fa, 0, 0, &evicted, &evicted_tid, &evicted_vpn);
    ASSERT(f0 != INVALID_FRAME, "primer allocate retorna frame válido");
    ASSERT(evicted == 0,        "no hay eviction con frames libres");
    ASSERT(fa->num_free == num_frames - 1, "num_free decrementado");

    /* Agotar frames */
    allocate_frame(fa, 0, 1, &evicted, &evicted_tid, &evicted_vpn);
    allocate_frame(fa, 0, 2, &evicted, &evicted_tid, &evicted_vpn);
    allocate_frame(fa, 0, 3, &evicted, &evicted_tid, &evicted_vpn);
    ASSERT(fa->num_free == 0, "sin frames libres tras 4 allocs");

    /* Próxima alloc causa eviction (FIFO) */
    uint64_t f4 = allocate_frame(fa, 0, 10, &evicted, &evicted_tid, &evicted_vpn);
    ASSERT(f4 != INVALID_FRAME, "alloc con frames llenos devuelve frame evictado");
    ASSERT(evicted == 1,        "evicted == 1 cuando no hay frames libres");

    destroy_frame_allocator(fa);
    ASSERT(1, "destroy_frame_allocator no crasha");
}

static void test_tlb_hit_miss(void) {
    printf("\n[test_tlb_hit_miss]\n");

    tlb_t *tlb = create_tlb(4);
    ASSERT(tlb != NULL, "create_tlb no retorna NULL");

    uint64_t frame = 0;

    /* Lookup en TLB vacía → miss */
    ASSERT(tlb_lookup(tlb, 0, &frame) == 0, "TLB vacía → miss");

    /* Insertar y buscar → hit */
    tlb_insert(tlb, 0, 5);
    ASSERT(tlb_lookup(tlb, 0, &frame) == 1, "después de insert → hit");
    ASSERT(frame == 5, "frame correcto tras hit");

    /* VPN distinta → miss */
    ASSERT(tlb_lookup(tlb, 99, &frame) == 0, "VPN no insertada → miss");

    /* Invalidar y buscar → miss */
    tlb_invalidate(tlb, 0);
    ASSERT(tlb_lookup(tlb, 0, &frame) == 0, "después de invalidar → miss");

    destroy_tlb(tlb);
}

static void test_tlb_politica_fifo(void) {
    printf("\n[test_tlb_politica_fifo]\n");

    tlb_t *tlb = create_tlb(2);
    tlb_insert(tlb, 10, 1);   /* entrada 0 */
    tlb_insert(tlb, 20, 2);   /* entrada 1 */
    tlb_insert(tlb, 30, 3);   /* desaloja VPN 10 (FIFO) */

    uint64_t frame = 0;
    ASSERT(tlb_lookup(tlb, 10, &frame) == 0, "VPN 10 desalojada por FIFO");
    ASSERT(tlb_lookup(tlb, 20, &frame) == 1 && frame == 2, "VPN 20 aún en TLB");
    ASSERT(tlb_lookup(tlb, 30, &frame) == 1 && frame == 3, "VPN 30 en TLB");

    destroy_tlb(tlb);
}

static void test_traduccion_pagina_completa(void) {
    printf("\n[test_traduccion_pagina_completa]\n");

    int pages = 16, frames = 8, page_size = 256, tlb_size = 4;
    config_t cfg = make_config(pages, frames, page_size, tlb_size);

    metrics_t metrics;
    memset(&metrics, 0, sizeof(metrics));
    pthread_mutex_init(&metrics.lock, NULL);
    metrics.per_thread = calloc(1, sizeof(thread_metrics_t));

    page_table_t *pt = create_page_table(pages);
    tlb_t        *tlb = create_tlb(tlb_size);
    frame_allocator_t *fa = create_frame_allocator(frames, 1);
    ASSERT(pt && tlb && fa, "estructuras de paginación creadas");

    paging_thread_data_t td;
    memset(&td, 0, sizeof(td));
    td.thread_id       = 0;
    td.config          = &cfg;
    td.global_metrics  = &metrics;
    td.local_metrics   = &metrics.per_thread[0];
    td.page_table      = pt;
    td.tlb             = tlb;
    td.frame_allocator = fa;

    /* Primera traducción VPN=0: page fault esperado */
    uint64_t va = 0 * page_size + 10;
    uint64_t pa = 0, tns = 0;
    translate_result_t res;
    memset(&res, 0, sizeof(res));

    int ok = translate_address_page(&td, va, &pa, &tns, &res);
    ASSERT(ok == 1,             "primera traducción exitosa");
    ASSERT(res.page_fault == 1, "primera traducción → page fault");
    ASSERT(res.tlb_miss   == 1, "primera traducción → TLB miss");
    ASSERT(res.tlb_hit    == 0, "primera traducción → no TLB hit");
    uint64_t expected_pa = pt->entries[0].frame_number * page_size + 10;
    ASSERT(pa == expected_pa,   "PA = frame * page_size + offset");

    /* Segunda traducción misma VPN → TLB hit */
    memset(&res, 0, sizeof(res));
    ok = translate_address_page(&td, va, &pa, &tns, &res);
    ASSERT(ok == 1,             "segunda traducción exitosa");
    ASSERT(res.tlb_hit    == 1, "segunda traducción → TLB hit");
    ASSERT(res.tlb_miss   == 0, "segunda traducción → no TLB miss");
    ASSERT(res.page_fault == 0, "segunda traducción → no page fault");

    destroy_page_table(pt);
    destroy_tlb(tlb);
    destroy_frame_allocator(fa);
    free(metrics.per_thread);
    pthread_mutex_destroy(&metrics.lock);
}

static void test_eviction_cuando_frames_llenos(void) {
    printf("\n[test_eviction_cuando_frames_llenos]\n");

    int pages = 8, frames = 2, page_size = 64, tlb_size = 4;
    config_t cfg = make_config(pages, frames, page_size, tlb_size);

    metrics_t metrics;
    memset(&metrics, 0, sizeof(metrics));
    pthread_mutex_init(&metrics.lock, NULL);
    metrics.per_thread = calloc(1, sizeof(thread_metrics_t));

    page_table_t *pt  = create_page_table(pages);
    tlb_t        *tlb = create_tlb(tlb_size);
    frame_allocator_t *fa = create_frame_allocator(frames, 1);

    paging_thread_data_t td;
    memset(&td, 0, sizeof(td));
    td.thread_id       = 0;
    td.config          = &cfg;
    td.global_metrics  = &metrics;
    td.local_metrics   = &metrics.per_thread[0];
    td.page_table      = pt;
    td.tlb             = tlb;
    td.frame_allocator = fa;

    uint64_t pa, tns;
    translate_result_t res;
    int evictions = 0;

    for (int vpn = 0; vpn < 4; vpn++) {
        uint64_t va = (uint64_t)vpn * page_size;
        memset(&res, 0, sizeof(res));
        translate_address_page(&td, va, &pa, &tns, &res);
        evictions += res.eviction;
    }

    ASSERT(evictions >= 2, "al menos 2 evictions con 2 frames y 4 páginas distintas");
    printf("    evictions observadas: %d\n", evictions);

    destroy_page_table(pt);
    destroy_tlb(tlb);
    destroy_frame_allocator(fa);
    free(metrics.per_thread);
    pthread_mutex_destroy(&metrics.lock);
}

static void test_workload_uniform_page(void) {
    printf("\n[test_workload_uniform_page]\n");

    int pages = 32, page_size = 256;
    init_thread_random(42, 0);

    int out_of_range = 0;
    for (int i = 0; i < 1000; i++) {
        uint64_t va  = generate_uniform_page(pages, page_size);
        uint64_t max = (uint64_t)pages * page_size;
        if (va >= max) out_of_range++;
    }
    ASSERT(out_of_range == 0, "generate_uniform_page siempre produce VA válida");
}

/* -------- main -------- */

int main(void) {
    printf("============================================\n");
    printf(" Tests de Paginación\n");
    printf("============================================\n");

    test_frame_allocator();
    test_tlb_hit_miss();
    test_tlb_politica_fifo();
    test_traduccion_pagina_completa();
    test_eviction_cuando_frames_llenos();
    test_workload_uniform_page();

    printf("\n============================================\n");
    printf(" Resultado: %d/%d pasaron", tests_passed, tests_run);
    if (tests_failed > 0) {
        printf("  (%d FALLARON)", tests_failed);
    }
    printf("\n============================================\n");

    return tests_failed > 0 ? 1 : 0;
}

/**
 * test_concurrencia.c
 * Tests de concurrencia para el simulador de memoria virtual.
 *
 * Verifica que en modo SAFE (con mutex) los invariantes se cumplen
 * con múltiples threads:
 *   - Segmentación SAFE: ok + segfaults == threads * ops_per_thread
 *   - Segmentación: suma de métricas per_thread == métricas globales
 *   - Paginación SAFE:  tlb_hits + tlb_misses == threads * ops_per_thread
 *   - Paginación: suma de métricas per_thread == métricas globales
 */

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <pthread.h>
#include "simulator.h"
#include "segmentacion.h"
#include "paginacion.h"
#include "workloads.h"
#include "tlb.h"
#include "frame_allocator.h"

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

/* ================================================================
   Runner de segmentación multi-thread
   ================================================================ */

static void* seg_worker(void *arg) {
    thread_data_t *td = (thread_data_t*)arg;
    return segmentation_thread(td);
}

static metrics_t run_seg(int threads, int ops, int safe, int fault_rate) {
    uint64_t limits[] = {512, 1024, 2048, 4096};
    int num_segs = 4;

    config_t cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.mode           = MODE_SEGMENTATION;
    cfg.threads        = threads;
    cfg.ops_per_thread = ops;
    cfg.workload       = WORKLOAD_UNIFORM;
    cfg.seed           = 77;
    cfg.unsafe_mode    = !safe;
    cfg.num_segments   = num_segs;
    cfg.segment_limits = limits;
    cfg.fault_rate     = fault_rate;

    metrics_t m;
    memset(&m, 0, sizeof(m));
    pthread_mutex_init(&m.lock, NULL);
    m.per_thread = calloc(threads, sizeof(thread_metrics_t));

    segment_table_t *st = create_segment_table(num_segs, limits);

    pthread_t    *tids    = malloc(threads * sizeof(pthread_t));
    thread_data_t *tds    = calloc(threads, sizeof(thread_data_t));

    for (int i = 0; i < threads; i++) {
        tds[i].thread_id           = i;
        tds[i].config              = &cfg;
        tds[i].global_metrics      = &m;
        tds[i].local_metrics       = &m.per_thread[i];
        tds[i].translation_structure = st;
        pthread_create(&tids[i], NULL, seg_worker, &tds[i]);
    }
    for (int i = 0; i < threads; i++) pthread_join(tids[i], NULL);

    free(tids);
    free(tds);
    destroy_segment_table(st);
    return m;
}

/* ================================================================
   Runner de paginación multi-thread
   ================================================================ */

typedef struct {
    paging_thread_data_t td;
    tlb_t *tlb_owned;
} page_worker_ctx_t;

static void* page_worker(void *arg) {
    page_worker_ctx_t *ctx = (page_worker_ctx_t*)arg;
    return paging_thread(&ctx->td);
}

static metrics_t run_page(int threads, int ops, int safe) {
    int pages = 32, frames = 16, page_size = 256, tlb_size = 8;

    config_t cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.mode           = MODE_PAGING;
    cfg.threads        = threads;
    cfg.ops_per_thread = ops;
    cfg.workload       = WORKLOAD_UNIFORM;
    cfg.seed           = 77;
    cfg.unsafe_mode    = !safe;
    cfg.num_pages      = pages;
    cfg.num_frames     = frames;
    cfg.page_size      = page_size;
    cfg.tlb_size       = tlb_size;
    cfg.fault_rate     = 0;

    metrics_t m;
    memset(&m, 0, sizeof(m));
    pthread_mutex_init(&m.lock, NULL);
    m.per_thread = calloc(threads, sizeof(thread_metrics_t));

    frame_allocator_t *fa = create_frame_allocator(frames, safe);

    pthread_t           *tids = malloc(threads * sizeof(pthread_t));
    page_worker_ctx_t   *ctxs = calloc(threads, sizeof(page_worker_ctx_t));

    for (int i = 0; i < threads; i++) {
        ctxs[i].tlb_owned = create_tlb(tlb_size);
        ctxs[i].td.thread_id       = i;
        ctxs[i].td.config          = &cfg;
        ctxs[i].td.global_metrics  = &m;
        ctxs[i].td.local_metrics   = &m.per_thread[i];
        ctxs[i].td.page_table      = create_page_table(pages);
        ctxs[i].td.tlb             = ctxs[i].tlb_owned;
        ctxs[i].td.frame_allocator = fa;
        pthread_create(&tids[i], NULL, page_worker, &ctxs[i]);
    }
    for (int i = 0; i < threads; i++) {
        pthread_join(tids[i], NULL);
        destroy_tlb(ctxs[i].tlb_owned);
        destroy_page_table(ctxs[i].td.page_table);
    }

    free(tids);
    free(ctxs);
    destroy_frame_allocator(fa);
    return m;
}

/* ================================================================
   Tests
   ================================================================ */

static void test_seg_safe_invariante(void) {
    printf("\n[test_seg_safe_invariante]\n");

    int threads = 4, ops = 500;
    metrics_t m = run_seg(threads, ops, 1, 30);

    uint64_t expected = (uint64_t)threads * ops;
    printf("    ok=%lu  segfaults=%lu  total_ops=%lu  expected=%lu\n",
           m.translations_ok, m.segfaults, m.total_ops, expected);

    ASSERT(m.total_ops == expected,
           "total_ops == threads * ops (SAFE)");
    ASSERT(m.translations_ok + m.segfaults == expected,
           "ok + segfaults == threads * ops (SAFE)");
    ASSERT(m.segfaults > 0,
           "con fault_rate=30 existen segfaults");

    free(m.per_thread);
    pthread_mutex_destroy(&m.lock);
}

static void test_seg_per_thread_suma_global(void) {
    printf("\n[test_seg_per_thread_suma_global]\n");

    int threads = 4, ops = 250;
    metrics_t m = run_seg(threads, ops, 1, 20);

    uint64_t sum_ok = 0, sum_sf = 0;
    for (int i = 0; i < threads; i++) {
        sum_ok += m.per_thread[i].translations_ok;
        sum_sf += m.per_thread[i].segfaults;
    }

    ASSERT(sum_ok + sum_sf == (uint64_t)threads * ops,
           "suma per_thread ok+segfaults == total ops");
    ASSERT(sum_ok == m.translations_ok,
           "suma per_thread ok == global ok");
    ASSERT(sum_sf == m.segfaults,
           "suma per_thread segfaults == global segfaults");

    free(m.per_thread);
    pthread_mutex_destroy(&m.lock);
}

static void test_page_safe_invariante(void) {
    printf("\n[test_page_safe_invariante]\n");

    int threads = 4, ops = 200;
    metrics_t m = run_page(threads, ops, 1);

    uint64_t expected   = (uint64_t)threads * ops;
    uint64_t tlb_total  = m.tlb_hits + m.tlb_misses;

    printf("    tlb_hits=%lu  tlb_misses=%lu  page_faults=%lu  evictions=%lu\n",
           m.tlb_hits, m.tlb_misses, m.page_faults, m.evictions);

    ASSERT(m.total_ops == expected,
           "total_ops == threads * ops (SAFE)");
    ASSERT(tlb_total == expected,
           "tlb_hits + tlb_misses == total ops (SAFE)");
    ASSERT(m.page_faults <= m.tlb_misses,
           "page_faults <= tlb_misses");

    free(m.per_thread);
    pthread_mutex_destroy(&m.lock);
}

static void test_page_per_thread_suma_global(void) {
    printf("\n[test_page_per_thread_suma_global]\n");

    int threads = 4, ops = 200;
    metrics_t m = run_page(threads, ops, 1);

    uint64_t sum_hits = 0, sum_miss = 0, sum_pf = 0, sum_ev = 0;
    for (int i = 0; i < threads; i++) {
        sum_hits += m.per_thread[i].tlb_hits;
        sum_miss += m.per_thread[i].tlb_misses;
        sum_pf   += m.per_thread[i].page_faults;
        sum_ev   += m.per_thread[i].evictions;
    }

    ASSERT(sum_hits == m.tlb_hits,    "suma per_thread hits == global hits");
    ASSERT(sum_miss == m.tlb_misses,  "suma per_thread misses == global misses");
    ASSERT(sum_pf   == m.page_faults, "suma per_thread faults == global faults");
    ASSERT(sum_ev   == m.evictions,   "suma per_thread evictions == global evictions");

    free(m.per_thread);
    pthread_mutex_destroy(&m.lock);
}

static void test_un_thread_vs_cuatro_threads_total(void) {
    printf("\n[test_un_thread_vs_cuatro_threads_total]\n");

    metrics_t m1 = run_seg(1, 1000, 1, 0);
    ASSERT(m1.total_ops == 1000, "1 thread SAFE: total_ops == 1000");
    free(m1.per_thread); pthread_mutex_destroy(&m1.lock);

    metrics_t m4 = run_seg(4, 1000, 1, 0);
    ASSERT(m4.total_ops == 4000, "4 threads SAFE: total_ops == 4000");
    free(m4.per_thread); pthread_mutex_destroy(&m4.lock);
}

/* ================================================================
   main
   ================================================================ */

int main(void) {
    printf("============================================\n");
    printf(" Tests de Concurrencia\n");
    printf("============================================\n");

    test_seg_safe_invariante();
    test_seg_per_thread_suma_global();
    test_page_safe_invariante();
    test_page_per_thread_suma_global();
    test_un_thread_vs_cuatro_threads_total();

    printf("\n============================================\n");
    printf(" Resultado: %d/%d pasaron", tests_passed, tests_run);
    if (tests_failed > 0) {
        printf("  (%d FALLARON)", tests_failed);
    }
    printf("\n============================================\n");

    return tests_failed > 0 ? 1 : 0;
}

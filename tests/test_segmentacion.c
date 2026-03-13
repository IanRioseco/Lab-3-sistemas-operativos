/**
 * test_segmentacion.c
 * Tests unitarios para el módulo de segmentación.
 *
 * Cubre:
 *   - Creación y destrucción de tabla de segmentos
 *   - Traducción exitosa (PA = base + offset)
 *   - Segfault por offset >= limit
 *   - Segfault por seg_id fuera de rango
 *   - Generación de workload con fault_rate
 */

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include "segmentacion.h"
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

/* -------- Tests -------- */

static void test_create_destroy(void) {
    printf("\n[test_create_destroy]\n");

    uint64_t limits[] = {1024, 2048, 4096};
    segment_table_t *t = create_segment_table(3, limits);

    ASSERT(t != NULL,             "create_segment_table no retorna NULL");
    ASSERT(t->num_segments == 3,  "num_segments == 3");
    ASSERT(t->segments != NULL,   "segments array asignado");

    /* Los límites deben coincidir con lo pasado */
    ASSERT(t->segments[0].limit == 1024, "limits[0] == 1024");
    ASSERT(t->segments[1].limit == 2048, "limits[1] == 2048");
    ASSERT(t->segments[2].limit == 4096, "limits[2] == 4096");

    /* Las bases deben ser crecientes y no nulas */
    ASSERT(t->segments[0].base > 0,                          "base[0] > 0");
    ASSERT(t->segments[1].base > t->segments[0].base,        "base[1] > base[0]");
    ASSERT(t->segments[2].base > t->segments[1].base,        "base[2] > base[1]");

    destroy_segment_table(t);
    ASSERT(1, "destroy_segment_table no crasha");
}

static void test_traduccion_exitosa(void) {
    printf("\n[test_traduccion_exitosa]\n");

    uint64_t limits[] = {512, 1024};
    segment_table_t *t = create_segment_table(2, limits);

    virtual_address_seg_t va = { .seg_id = 0, .offset = 100 };
    uint64_t pa = 0, time_ns = 0;
    int ok = translate_address_seg(t, va, &pa, &time_ns);

    ASSERT(ok == 1,                               "retorno == 1 (éxito)");
    ASSERT(pa == t->segments[0].base + 100,       "PA = base[0] + 100");
    ASSERT(time_ns > 0,                           "time_ns > 0");

    /* Offset == limit - 1  (último byte válido) */
    va.seg_id = 1; va.offset = 1023;
    ok = translate_address_seg(t, va, &pa, &time_ns);
    ASSERT(ok == 1,                               "offset == limit-1 es válido");
    ASSERT(pa == t->segments[1].base + 1023,      "PA correcta para offset máximo");

    destroy_segment_table(t);
}

static void test_segfault_offset_excede_limite(void) {
    printf("\n[test_segfault_offset_excede_limite]\n");

    uint64_t limits[] = {512};
    segment_table_t *t = create_segment_table(1, limits);

    /* offset == limit  → segfault */
    virtual_address_seg_t va = { .seg_id = 0, .offset = 512 };
    uint64_t pa = 0, time_ns = 0;
    int ok = translate_address_seg(t, va, &pa, &time_ns);
    ASSERT(ok == 0,    "offset == limit → segfault");
    ASSERT(time_ns > 0, "time_ns medido incluso en segfault");

    /* offset muy grande */
    va.offset = 99999;
    ok = translate_address_seg(t, va, &pa, &time_ns);
    ASSERT(ok == 0,    "offset muy grande → segfault");

    destroy_segment_table(t);
}

static void test_segfault_seg_id_invalido(void) {
    printf("\n[test_segfault_seg_id_invalido]\n");

    uint64_t limits[] = {1024, 2048};
    segment_table_t *t = create_segment_table(2, limits);

    virtual_address_seg_t va = { .seg_id = 5, .offset = 0 };
    uint64_t pa = 0, time_ns = 0;
    int ok = translate_address_seg(t, va, &pa, &time_ns);
    ASSERT(ok == 0, "seg_id fuera de rango → segfault");

    va.seg_id = -1;
    ok = translate_address_seg(t, va, &pa, &time_ns);
    ASSERT(ok == 0, "seg_id negativo → segfault");

    destroy_segment_table(t);
}

static void test_workload_uniform_sin_faults(void) {
    printf("\n[test_workload_uniform_sin_faults]\n");

    uint64_t limits[] = {1024, 2048, 4096, 8192};
    int num_segments = 4;

    init_thread_random(42, 0);

    int segfaults = 0;
    int total = 1000;
    for (int i = 0; i < total; i++) {
        virtual_address_seg_t va = generate_uniform_seg(num_segments, limits, 0);
        if ((int)va.seg_id < 0 || (int)va.seg_id >= num_segments ||
            va.offset >= limits[va.seg_id]) {
            segfaults++;
        }
    }
    ASSERT(segfaults == 0, "fault_rate=0 → cero segfaults generados");
}

static void test_workload_uniform_con_faults(void) {
    printf("\n[test_workload_uniform_con_faults]\n");

    uint64_t limits[] = {1024, 2048, 4096, 8192};
    int num_segments = 4;
    int fault_rate = 30;

    init_thread_random(42, 0);

    int oob = 0;
    int total = 10000;
    for (int i = 0; i < total; i++) {
        virtual_address_seg_t va = generate_uniform_seg(num_segments, limits, fault_rate);
        if ((int)va.seg_id >= 0 && (int)va.seg_id < num_segments &&
            va.offset >= limits[va.seg_id]) {
            oob++;
        }
    }

    /* Con fault_rate=30 esperamos ~30% ± 5% */
    double pct = (double)oob / total * 100.0;
    printf("    fault_rate=30%% → %.1f%% accesos fuera de rango (%d/%d)\n", pct, oob, total);
    ASSERT(pct >= 20.0 && pct <= 40.0,
           "fault_rate=30% genera entre 20% y 40% de accesos OOB");
}

static void test_multiples_traducciones(void) {
    printf("\n[test_multiples_traducciones]\n");

    uint64_t limits[] = {100, 200, 300};
    segment_table_t *t = create_segment_table(3, limits);

    int ok_count = 0, fail_count = 0;

    for (int s = 0; s < 3; s++) {
        for (uint64_t off = 0; off <= (uint64_t)limits[s]; off++) {
            virtual_address_seg_t va = { .seg_id = s, .offset = off };
            uint64_t pa, time_ns;
            int res = translate_address_seg(t, va, &pa, &time_ns);
            if (off < limits[s]) {
                if (res == 1) ok_count++;
                else fail_count++;
            } else {
                if (res == 0) ok_count++;   /* contamos el segfault esperado */
                else fail_count++;
            }
        }
    }

    ASSERT(fail_count == 0, "todos los accesos tienen resultado correcto");
    printf("    %d traducciones verificadas (incluyendo límites exactos)\n", ok_count);

    destroy_segment_table(t);
}

/* -------- main -------- */

int main(void) {
    printf("============================================\n");
    printf(" Tests de Segmentación\n");
    printf("============================================\n");

    test_create_destroy();
    test_traduccion_exitosa();
    test_segfault_offset_excede_limite();
    test_segfault_seg_id_invalido();
    test_workload_uniform_sin_faults();
    test_workload_uniform_con_faults();
    test_multiples_traducciones();

    printf("\n============================================\n");
    printf(" Resultado: %d/%d pasaron", tests_passed, tests_run);
    if (tests_failed > 0) {
        printf("  (%d FALLARON)", tests_failed);
    }
    printf("\n============================================\n");

    return tests_failed > 0 ? 1 : 0;
}

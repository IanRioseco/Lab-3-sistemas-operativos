# Simulador de Memoria Virtual - Laboratorio 3

Simulador concurrente de memoria virtual que implementa dos modos de operación: **Segmentación** y **Paginación**, utilizando threads POSIX para simular procesos concurrentes que compiten por recursos de memoria física compartida.

## Descripción

Este proyecto implementa un simulador educativo que demuestra:

- **Traducción de direcciones virtuales a físicas** en ambos esquemas (segmentación y paginación)
- **Translation Lookaside Buffer (TLB)** con política de reemplazo FIFO
- **Page Faults** con simulación de carga desde disco
- **Algoritmo de eviction FIFO** cuando no hay frames libres
- **Sincronización con pthreads** comparando modos SAFE (con locks) y UNSAFE (sin locks)
- **Métricas de performance**: hit/miss rates, page faults, evictions, throughput

## Requisitos

- **Compilador**: GCC con soporte para C11
- **Bibliotecas**: pthreads, librt
- **Sistema operativo**: Linux

## Compilación

```bash
make
```

Esto genera el ejecutable `simulator` en el directorio raíz del proyecto.

## Uso

### Sintaxis General

```bash
./simulator --mode {seg|page} [opciones]
```

### Opciones Comunes

| Flag | Descripción | Default |
|------|-------------|---------|
| `--mode {seg\|page}` | Modo de operación (obligatorio) | - |
| `--threads N` | Número de threads (procesos) | 1 |
| `--ops-per-thread N` | Accesos a memoria por thread | 1000 |
| `--workload {uniform\|80-20}` | Patrón de acceso | uniform |
| `--seed N` | Semilla para RNG | 42 |
| `--unsafe` | Desactiva locks (modo UNSAFE) | false |
| `--stats` | Imprime reporte detallado | false |

### Opciones de Segmentación

| Flag | Descripción | Default |
|------|-------------|---------|
| `--segments N` | Número de segmentos por thread | 4 |
| `--seg-limits CSV` | Límites por segmento (bytes) | 4096,4096,... |

Ejemplo:
```bash
./simulator --mode seg --threads 4 --workload uniform \
    --ops-per-thread 5000 --segments 4 \
    --seg-limits 1024,2048,4096,8192 --stats
```

### Opciones de Paginación

| Flag | Descripción | Default |
|------|-------------|---------|
| `--pages N` | Páginas virtuales por thread | 64 |
| `--frames N` | Frames físicos (global) | 32 |
| `--page-size N` | Tamaño de página en bytes | 4096 |
| `--tlb-size N` | Tamaño de TLB por thread (0 = deshabilitada) | 16 |
| `--tlb-policy fifo` | Política de reemplazo TLB | fifo |
| `--evict-policy fifo` | Política de eviction | fifo |

Ejemplo:
```bash
./simulator --mode page --threads 8 --frames 16 \
    --tlb-size 32 --workload 80-20 \
    --ops-per-thread 10000 --seed 123 --stats
```

## Ejecución de Ejemplos

### Ejemplo simple
```bash
make run
```

### Reproducir experimentos obligatorios
```bash
make reproduce
```

Esto ejecuta los 3 experimentos requeridos:
1. **Experimento 1**: Segmentación con detección de segfaults
2. **Experimento 2**: Impacto del TLB (con y sin TLB)
3. **Experimento 3**: Thrashing con múltiples threads

Los resultados se guardan en `out/exp*.json`.

## Estructura del Proyecto

```
proyecto/
├── src/
│   ├── simulator.c         # Programa principal
│   ├── segmentacion.c      # Lógica de segmentación
│   ├── paginacion.c        # Lógica de paginación
│   ├── tlb.c               # Implementación de TLB
│   ├── frame_allocator.c   # Administrador de frames
│   └── workloads.c         # Generadores de workloads
├── include/
│   ├── simulator.h
│   ├── segmentacion.h
│   ├── paginacion.h
│   ├── tlb.h
│   ├── frame_allocator.h
│   └── workloads.h
├── tests/                  # (Opcional) Tests unitarios
├── out/                    # Resultados JSON
├── Makefile
└── README.md
```

## Salidas

### Reporte en Consola

Con `--stats`, el simulador imprime:

```
========================================
SIMULADOR DE MEMORIA VIRTUAL
Modo: PAGINACIÓN
========================================

Configuración:
  Threads: 4
  Ops por thread: 1000
  Workload: 80-20
  Seed: 42
  Modo: SAFE
  Páginas: 64
  Frames: 32
  Tamaño de página: 4096
  Tamaño de TLB: 16
  Política TLB: fifo
  Política eviction: fifo

Métricas Globales:
  TLB hits: 3200
  TLB misses: 800
  Hit rate: 80.00%
  Page faults: 150
  Evictions: 50
  Tiempo promedio de traducción: 1234.56 ns
  Throughput: 2500.00 ops/seg

Tiempo total: 1.600 segundos
========================================
```

### Archivo JSON

Se genera automáticamente `out/summary.json` con todas las métricas en formato estructurado:

```json
{
  "mode": "page",
  "config": {
    "threads": 4,
    "ops_per_thread": 1000,
    "workload": "80-20",
    "seed": 42,
    "unsafe": false,
    "pages": 64,
    "frames": 32,
    "page_size": 4096,
    "tlb_size": 16,
    "tlb_policy": "fifo",
    "evict_policy": "fifo"
  },
  "metrics": {
    "tlb_hits": 3200,
    "tlb_misses": 800,
    "hit_rate": 0.8000,
    "page_faults": 150,
    "evictions": 50,
    "avg_translation_time_ns": 1234.56,
    "throughput_ops_sec": 2500.00
  },
  "runtime_sec": 1.600
}
```

## Workloads

### uniform
Genera direcciones virtuales uniformemente distribuidas en todo el espacio de direcciones. Útil para observar thrashing.

### 80-20
Simula el principio de localidad: 80% de accesos a 20% de las páginas/segmentos. Demuestra la efectividad de la TLB.

## Modo SAFE vs UNSAFE

- **SAFE** (default): Utiliza mutexes para proteger secciones críticas (frame allocator, métricas globales)
- **UNSAFE** (`--unsafe`): Sin locks, permite observar carreras de datos y resultados incorrectos

## Limpiar Archivos Generados

```bash
make clean
```

Elimina objetos compilados, ejecutable y archivos JSON.

## Notas de Implementación

- **TLB**: Implementa búsqueda lineal con política FIFO
- **Frame Allocator**: Thread-safe con mutex en modo SAFE
- **Page Faults**: Simula delay de 1-5 ms con `nanosleep()`
- **Eviction**: FIFO global sobre todas las páginas en memoria
- **Reproducibilidad**: Usa semillas derivadas por thread_id para garantizar resultados determinísticos

## Autores

Proyecto desarrollado para el curso de Sistemas Operativos, USACH 2025.

## Licencia

Este proyecto es de uso educativo para el Laboratorio 3 de Sistemas Operativos.

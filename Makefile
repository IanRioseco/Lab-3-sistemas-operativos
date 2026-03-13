# Makefile para Simulador de Memoria Virtual
# Laboratorio 3 - Sistemas Operativos

CC = gcc
CFLAGS = -std=c11 -pthread -Wall -Wextra -I./include
LDFLAGS = -pthread -lrt

SRC_DIR = src
INCLUDE_DIR = include
OBJ_DIR = obj
BIN_DIR = .

# Archivos fuente
SOURCES = $(wildcard $(SRC_DIR)/*.c)
OBJECTS = $(SOURCES:$(SRC_DIR)/%.c=$(OBJ_DIR)/%.o)

# Ejecutable
TARGET = $(BIN_DIR)/simulator

# Target por defecto
all: $(TARGET)

# Crear directorio de objetos si no existe
$(OBJ_DIR):
	mkdir -p $(OBJ_DIR)

# Compilar objetos
$(OBJ_DIR)/%.o: $(SRC_DIR)/%.c | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

# Linkear ejecutable
$(TARGET): $(OBJECTS)
	$(CC) $(OBJECTS) $(LDFLAGS) -o $(TARGET)

# Ejecutar ejemplo por defecto
run: $(TARGET)
	./$(TARGET) --mode page --threads 4 --ops-per-thread 1000 \
		--workload uniform --seed 42 --stats

# Reproducir los 3 experimentos obligatorios
reproduce: $(TARGET)
	@echo "=========================================="
	@echo "Ejecutando Experimento 1: Segmentación con Segfaults"
	@echo "=========================================="
	./$(TARGET) --mode seg --threads 4 --workload uniform \
		--ops-per-thread 10000 --segments 4 \
		--seg-limits 1024,2048,4096,8192 --fault-rate 30 --seed 100 --stats
	@mv out/summary.json out/exp1_segmentation.json
	@echo ""
	@echo "=========================================="
	@echo "Ejecutando Experimento 2a: Sin TLB"
	@echo "=========================================="
	./$(TARGET) --mode page --threads 1 --workload 80-20 \
		--ops-per-thread 50000 --pages 128 --frames 64 \
		--page-size 4096 --tlb-size 0 --seed 200 --stats
	@mv out/summary.json out/exp2a_no_tlb.json
	@echo ""
	@echo "=========================================="
	@echo "Ejecutando Experimento 2b: Con TLB"
	@echo "=========================================="
	./$(TARGET) --mode page --threads 1 --workload 80-20 \
		--ops-per-thread 50000 --pages 128 --frames 64 \
		--page-size 4096 --tlb-size 32 --seed 200 --stats
	@mv out/summary.json out/exp2b_with_tlb.json
	@echo ""
	@echo "=========================================="
	@echo "Ejecutando Experimento 3a: 1 thread"
	@echo "=========================================="
	./$(TARGET) --mode page --threads 1 --workload uniform \
		--ops-per-thread 10000 --pages 64 --frames 8 \
		--page-size 4096 --tlb-size 16 --seed 300 --stats
	@mv out/summary.json out/exp3a_1thread.json
	@echo ""
	@echo "=========================================="
	@echo "Ejecutando Experimento 3b: 8 threads (Thrashing)"
	@echo "=========================================="
	./$(TARGET) --mode page --threads 8 --workload uniform \
		--ops-per-thread 10000 --pages 64 --frames 8 \
		--page-size 4096 --tlb-size 16 --seed 300 --stats
	@mv out/summary.json out/exp3b_8threads.json
	@echo ""
	@echo "=========================================="
	@echo "Todos los experimentos completados."
	@echo "Resultados guardados en out/exp*.json"
	@echo "=========================================="


# Limpiar archivos generados
clean:
	rm -rf $(OBJ_DIR) $(TARGET) out/*.json out/test_*

# Limpiar y recompilar
rebuild: clean all

# Ejecutar tests unitarios y de concurrencia
test: $(TARGET)
	@mkdir -p out
	@echo "=========================================="
	@echo "Compilando y ejecutando test_segmentacion"
	@echo "=========================================="
	$(CC) $(CFLAGS) tests/test_segmentacion.c \
		src/segmentacion.c src/workloads.c \
		-o out/test_seg $(LDFLAGS)
	./out/test_seg
	@echo ""
	@echo "=========================================="
	@echo "Compilando y ejecutando test_paginacion"
	@echo "=========================================="
	$(CC) $(CFLAGS) tests/test_paginacion.c \
		src/paginacion.c src/tlb.c src/frame_allocator.c src/workloads.c \
		-o out/test_page $(LDFLAGS)
	./out/test_page
	@echo ""
	@echo "=========================================="
	@echo "Compilando y ejecutando test_concurrencia"
	@echo "=========================================="
	$(CC) $(CFLAGS) tests/test_concurrencia.c \
		src/segmentacion.c src/paginacion.c src/tlb.c \
		src/frame_allocator.c src/workloads.c \
		-o out/test_conc $(LDFLAGS)
	./out/test_conc

# Targets que no son archivos
.PHONY: all run reproduce clean rebuild test


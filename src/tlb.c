#include "tlb.h"
#include <stdlib.h>
#include <string.h>

/**
 * Crea e inicializa una TLB con tamaño especificado
 */
tlb_t* create_tlb(int size) {
    if (size <= 0) {
        return NULL;
    }
    
    tlb_t *tlb = (tlb_t*)malloc(sizeof(tlb_t));
    if (!tlb) {
        return NULL;
    }
    
    tlb->entries = (tlb_entry_t*)calloc(size, sizeof(tlb_entry_t));
    if (!tlb->entries) {
        free(tlb);
        return NULL;
    }
    
    tlb->size = size;
    tlb->next_index = 0;
    tlb->count = 0;
    
    // Inicializar todas las entradas como inválidas
    for (int i = 0; i < size; i++) {
        tlb->entries[i].valid = 0;
        tlb->entries[i].vpn = 0;
        tlb->entries[i].frame_number = 0;
    }
    
    return tlb;
}

/**
 * Libera memoria de TLB
 */
void destroy_tlb(tlb_t *tlb) {
    if (tlb) {
        if (tlb->entries) {
            free(tlb->entries);
        }
        free(tlb);
    }
}

/**
 * Busca una traducción en la TLB
 * Retorna 1 si encuentra (hit), 0 si no encuentra (miss)
 * Si encuentra, escribe el frame_number en el puntero proporcionado
 */
int tlb_lookup(tlb_t *tlb, uint64_t vpn, uint64_t *frame_number) {
    if (!tlb || tlb->size == 0) {
        return 0;  // TLB deshabilitada
    }
    
    // Búsqueda lineal en la TLB
    for (int i = 0; i < tlb->size; i++) {
        if (tlb->entries[i].valid && tlb->entries[i].vpn == vpn) {
            *frame_number = tlb->entries[i].frame_number;
            return 1;  // TLB hit
        }
    }
    
    return 0;  // TLB miss
}

/**
 * Inserta o actualiza una entrada en la TLB usando política FIFO
 * Si la TLB está llena, reemplaza la entrada más antigua
 */
void tlb_insert(tlb_t *tlb, uint64_t vpn, uint64_t frame_number) {
    if (!tlb || tlb->size == 0) {
        return;  // TLB deshabilitada
    }
    
    // Verificar si la entrada ya existe (actualizar en lugar de insertar)
    for (int i = 0; i < tlb->size; i++) {
        if (tlb->entries[i].valid && tlb->entries[i].vpn == vpn) {
            tlb->entries[i].frame_number = frame_number;
            return;
        }
    }
    
    // Insertar nueva entrada en posición FIFO
    tlb->entries[tlb->next_index].vpn = vpn;
    tlb->entries[tlb->next_index].frame_number = frame_number;
    tlb->entries[tlb->next_index].valid = 1;
    
    // Actualizar índice FIFO (circular)
    tlb->next_index = (tlb->next_index + 1) % tlb->size;
    
    // Actualizar contador de entradas válidas
    if (tlb->count < tlb->size) {
        tlb->count++;
    }
}

/**
 * Invalida una entrada específica de la TLB
 * Se usa cuando una página es evictada de memoria física
 */
void tlb_invalidate(tlb_t *tlb, uint64_t vpn) {
    if (!tlb || tlb->size == 0) {
        return;
    }
    
    // Buscar y marcar como inválida la entrada correspondiente
    for (int i = 0; i < tlb->size; i++) {
        if (tlb->entries[i].valid && tlb->entries[i].vpn == vpn) {
            tlb->entries[i].valid = 0;
            if (tlb->count > 0) {
                tlb->count--;
            }
            return;
        }
    }
}

/**
 * Limpia completamente la TLB (marca todas las entradas como inválidas)
 * Se usa típicamente en cambio de contexto (no necesario en este laboratorio)
 */
void tlb_flush(tlb_t *tlb) {
    if (!tlb || tlb->size == 0) {
        return;
    }
    
    for (int i = 0; i < tlb->size; i++) {
        tlb->entries[i].valid = 0;
    }
    
    tlb->count = 0;
    tlb->next_index = 0;
}

#include "devices/block.h"
#include "swap.h"
#include "kernel/bitmap.h"
#include "threads/vaddr.h"
#include "threads/malloc.h"
#include "vm/page.h"
#include "threads/thread.h"



#define SECTORS_PER_PAGE 8

#define STACK_MAX (8 * 1024 * 1024) // 8MB

static struct block *swap_block;
static struct bitmap *swap_bitmap;
static struct lock swap_lock;

// swap slot bitmap index

void swap_init(){
    swap_block = block_get_role(BLOCK_SWAP);
    // page = 4096 sector = 512
    swap_bitmap = bitmap_create(block_size(swap_block) / SECTORS_PER_PAGE);

    bitmap_set_all(swap_bitmap, 0);

    lock_init(&swap_lock);
}


// read from swap
void swap_in(size_t swap_slot, uint8_t *kernel_page){

    lock_acquire(&swap_lock);

    size_t sector = swap_slot * SECTORS_PER_PAGE;

    if(bitmap_test(swap_bitmap, swap_slot)){
        for (size_t i = 0; i < SECTORS_PER_PAGE; i++) {
            block_read(swap_block, sector + i, kernel_page + i * BLOCK_SECTOR_SIZE);
        }
        bitmap_flip(swap_bitmap, swap_slot);
    }

    lock_release(&swap_lock);
}


/****************************
 * return: swap slot index 
 * - 해당 slot을 PTE에 저장해 놓음. 
 * - page fault시 swap_in(slot, frame) 으로 복구한다.
 * **************************/
size_t swap_out(void *kernel_page){

    lock_acquire(&swap_lock);

    size_t slot = bitmap_scan_and_flip(swap_bitmap, 0, 1, false);

    size_t sector = slot * SECTORS_PER_PAGE;
    if(slot != BITMAP_ERROR){
        for(size_t i = 0; i < SECTORS_PER_PAGE; i++){
            block_write(swap_block, sector + i, kernel_page + i * BLOCK_SECTOR_SIZE);
        }
    }

    lock_release(&swap_lock);
    return slot;
}




bool is_stack_access(uint8_t *fault_addr, void *esp){
    /* 1. NULL 주소 방지 */
    if (fault_addr == NULL)
        return false;

    /* 2. User virtual address space 범위 */
    if (fault_addr >= (uint8_t *) PHYS_BASE)
        return false;

    /* 3. Stack 최대 크기 제한 (PHYS_BASE 기준 8MB) */
    if ((uint8_t *) PHYS_BASE - fault_addr > STACK_MAX)
        return false;

    /* 4. x86 PUSHA / stack access slack (ESP - 32) */
    if (fault_addr < (uint8_t *) esp - 32)
        return false;

    return true;
}










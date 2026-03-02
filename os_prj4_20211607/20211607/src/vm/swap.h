#ifndef VM_SWAP_H
#define VM_SWAP_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

void swap_init(void);

// write in swap
size_t swap_out(void *kernel_page);

// read from swap
void swap_in(size_t swap_slot, uint8_t *kernel_page);

/* stack growth helper */
bool is_stack_access(uint8_t *fault_addr, void *esp);




#endif /* VM_SWAP_H */

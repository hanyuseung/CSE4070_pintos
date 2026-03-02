/******** What contents are in this file? ... ******
 * - Frame (use list struct)
 * - Remind that there is no MMU in Pintos.
 * - so, NOT PTE{ PFN | dirty bit...}, 
 * -     USE "this virtual address look up kernel address." 
 * -     It means, kernel address = physical memory.
 */


#include "vm/frame.h"
#include "vm/page.h"   // pte 접근 때문에 필요
#include "threads/palloc.h"
#include "threads/synch.h"
#include <stdio.h>
#include "threads/vaddr.h"
#include "userprog/pagedir.h"
#include "vm/swap.h"




struct list frame_table;
struct lock frame_lock; 

struct frame* clock_pointer;

void 
frame_init() {
    lock_init(&frame_lock);
    list_init(&frame_table);
    clock_pointer = NULL;
}



void * try_alloc_kaddr(enum palloc_flags flag){
    void *kernel_adder;
    do{
        kernel_adder = palloc_get_page(flag);
        if(!kernel_adder) evict_frame();
    } while(!kernel_adder);
        
    return kernel_adder;
}


struct frame * 
frame_alloc() {

    enum palloc_flags flag = PAL_USER;

    void* kernel_adder = try_alloc_kaddr(flag);
    struct frame * f = malloc(sizeof(struct frame));
    if(!kernel_adder){
        palloc_free_page(kernel_adder);
        return NULL;
    }

    f->kernel_addr = kernel_adder;
    f->owned = thread_current();
    
    frame_emplace(f);
    
    return f;
}

void frame_emplace(struct frame* f){
    if(!f) return ;

    lock_acquire(&frame_lock);
    
    list_push_back(&frame_table, &f->elem);
    lock_release(&frame_lock);

    return ;
}

void 
frame_free(void *kernel_addr) {
    if(!kernel_addr) return;

    lock_acquire(&frame_lock);
    

    struct list_elem *e;
    for (e = list_begin(&frame_table); e != list_end(&frame_table); e = list_next(e)) {
        struct frame *f = list_entry(e, struct frame, elem);
        if (f->kernel_addr == kernel_addr) {
            palloc_free_page(kernel_addr);
            remove_frame_lru(f);
            free(f);
            break;
        }
    }

    lock_release(&frame_lock);
    
}


struct frame* 
frame_find(void *kernel_addr) {
    struct list_elem *e;
    for (e = list_begin(&frame_table);
         e != list_end(&frame_table);
         e = list_next(e)) {

        struct frame *f = list_entry(e, struct frame, elem);
        if (f->kernel_addr == kernel_addr)
            return f;
    }
    return NULL;
}







struct list_elem* rotate_clock_ptr() {
    if(list_empty(&frame_table)) return NULL;

    struct list_elem * next_elem;
    if(!clock_pointer){
        next_elem = list_begin(&frame_table);
    } else{
        next_elem = list_next(&clock_pointer->elem);
        // 한바꾸 다돔.
        if(next_elem == list_end(&frame_table)) next_elem = list_begin(&frame_table); 
    }

    clock_pointer = list_entry(next_elem, struct frame, elem);

    return next_elem; 
}


static void evict_frame(){
    lock_acquire(&frame_lock);
    

    if(list_empty(&frame_table)){
        lock_release(&frame_lock);
        return;
    }

    struct list_elem *e = rotate_clock_ptr();

    while(e && e != list_end(&frame_table)){
        struct frame * clock_frame = list_entry(e, struct frame, elem);
        struct thread * frame_thread = clock_frame->owned;

        bool accessed = pagedir_is_accessed(frame_thread->pagedir, clock_frame->pte->user_vaddr);
        bool dirty = pagedir_is_dirty(frame_thread->pagedir, clock_frame->pte->user_vaddr);

        if(!accessed) {

            // API
            handle_dirty_page(clock_frame, dirty);

            clock_frame->pte->is_loaded = false;

            pagedir_clear_page(frame_thread->pagedir, clock_frame->pte->user_vaddr);
            palloc_free_page(clock_frame->kernel_addr);

            // API
            remove_frame_lru(clock_frame);
            free(clock_frame);
            break;
        }

        pagedir_set_accessed(frame_thread->pagedir, clock_frame->pte->user_vaddr, false);
        e = rotate_clock_ptr();
    }
    lock_release(&frame_lock);
    
}

void handle_dirty_page(struct frame* f, bool dirty){
    if(f->pte->type == PAGE_SWAP || dirty){
        f->pte->type = PAGE_SWAP;
        f->pte->swap_slot = swap_out(f->kernel_addr);
    }
}

void remove_frame_lru(struct frame *f){
    if(!f) return;
    struct list_elem* e = list_remove(&f->elem);

    bool clock_end = (clock_pointer == f);
    if(clock_end){
        clock_pointer = list_entry(e, struct frame, elem);
        return ;
    }
    return;
}

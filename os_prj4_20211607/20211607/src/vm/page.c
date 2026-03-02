/******** What contents include in this file? ... ******
 * - Page table (frame table)
 * - Page (vaddr)
 * - Page Table Entry
 * - 
 */

#include "vm/page.h"
#include "vm/frame.h"
#include "vm/swap.h"
#include "userprog/pagedir.h"
#include "threads/vaddr.h"
#include "threads/malloc.h"



bool
pt_insert_file( void *user_vaddr, struct file* file, off_t ofs,
    size_t read_bytes,size_t zero_bytes,bool writable) {
    
    struct page_table_entry *pte;

    struct thread* cur = thread_current();

    /* 반드시 page-aligned */
    void *uaddr = pg_round_down(user_vaddr);

    /* 중복 삽입 방지 */
    if (pt_find(cur->page_table, uaddr) != NULL)
        return false;

    pte = malloc(sizeof *pte);
    if (pte == NULL)
        return false;

    pte->user_vaddr = uaddr;
    pte->type = PAGE_FILE;
    pte->writable = writable;

    pte->file = file;
    pte->ofs = ofs;
    pte->read_bytes = read_bytes;
    pte->zero_bytes = zero_bytes;
    pte->is_loaded = true;

    pte->swap_slot = (size_t) -1;  // 아직 swap 안 됨

    hash_insert(&(cur->page_table->table), &(pte->elem));

    return true;
}

bool pt_less(const struct hash_elem *a, const struct hash_elem *b, void* aux UNUSED) {
    const struct page_table_entry *pa = hash_entry(a, struct page_table_entry, elem);
    const struct page_table_entry *pb = hash_entry(b, struct page_table_entry, elem);

    return pa->user_vaddr < pb->user_vaddr;
}

unsigned pt_hash(const struct hash_elem *e, void *aux UNUSED) {
    const struct page_table_entry *pte = 
        hash_entry(e, struct page_table_entry, elem);

    return hash_bytes(&pte->user_vaddr, sizeof pte->user_vaddr);
}


struct page_table_entry *
pt_find (struct Page_table *pt, void *user_vaddr)
{
    struct page_table_entry temp;
    struct hash_elem *e;

    // Round down to fit page alignment.
    temp.user_vaddr = pg_round_down(user_vaddr);

    e = hash_find(&pt->table, &temp.elem);
    if (e == NULL)
        return NULL;

    return hash_entry(e, struct page_table_entry, elem);
}

void
pt_destroy_func(struct hash_elem *e, void *aux UNUSED)
{
    struct thread *cur = thread_current();
    uint32_t *pd = cur->pagedir;

    struct page_table_entry *pte = hash_entry(e, struct page_table_entry, elem);

    if (pd != NULL) {
        void *kaddr = pagedir_get_page(pd, pte->user_vaddr);
        if (kaddr != NULL) {
            pagedir_clear_page(pd, pte->user_vaddr);
            frame_free(kaddr);
        }
    }     

        /* 3. mmap page라면 write-back 필요 (proj4 후반)
        if (pte->type == PAGE_MMAP && pte->dirty) {
            file_write_at(pte->file, pte->user_vaddr,
                        pte->read_bytes, pte->ofs);
        }
        */
        // PTE 해제

    free(pte);
}



bool pt_insert_stack(uint8_t* user_vaddr){
    struct page_table_entry *pte;

    struct thread* cur = thread_current();

    /* 반드시 page-aligned */
    void *uaddr = pg_round_down(user_vaddr);

    /* 중복 삽입 방지 */
    if (pt_find(cur->page_table, uaddr) != NULL)
        return false;

    pte = malloc(sizeof *pte);
    if (pte == NULL)
        return false;

    pte->type = PAGE_STACK;
    pte->user_vaddr = uaddr;
    pte->writable = true;

    /* stack은 file 필요없음. */
    pte->file = NULL;
    pte->ofs = 0;
    pte->read_bytes = 0;
    pte->zero_bytes = 0;
    pte->is_loaded = true;

    /* 아직 swap 안 됨 */
    pte->swap_slot = (size_t) -1;

    hash_insert(&(cur->page_table->table), &(pte->elem));
    return true;
}

void pt_init(struct thread *t){
    t->page_table = malloc(sizeof(*t->page_table));
    if (t->page_table == NULL) PANIC("no memory for pagetable");
    hash_init(&(t->page_table->table), pt_hash, pt_less, NULL);  
}
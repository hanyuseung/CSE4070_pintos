#ifndef VM_PAGE_H
#define VM_PAGE_H

#include <stdbool.h>
#include <stddef.h>
#include "lib/kernel/hash.h"
#include "filesys/file.h"

// just type;
struct thread;

enum pagetype {
    PAGE_FILE,
    PAGE_STACK,
    PAGE_SWAP
};

struct page_table_entry {
    void *user_vaddr;       /* 유저 가상 주소 */
    enum pagetype type;     /* 타입: SWAP, FILE, STACK*/
    bool writable;          /* Not Read Only? */
    bool is_loaded;         /* 실제 메모리에 매핑 되어있나? */
    bool is_dirty;

    /* file-backed page */
    struct file *file;      /* 실행 파일 */
    off_t ofs;              /* 읽고있는 오프셋 */
    size_t read_bytes;      
    size_t zero_bytes;

    /* swap-backed page */
    size_t swap_slot;       /* 스왑 비트맵 인덱스 표시*/

    struct hash_elem elem;  /* Page Table은 해쉬 자료형으로 관리 */
};

struct Page_table {
    struct hash table;
};

/* page table helpers */
unsigned pt_hash(const struct hash_elem *, void *);
bool pt_less(const struct hash_elem *, const struct hash_elem *, void *);
struct page_table_entry *pt_find(struct Page_table *, void *);

/* destroy callback */
void pt_destroy_func(struct hash_elem *, void *pagedir);

/* pt type file */
bool pt_insert_file(void *, struct file *, off_t, size_t, size_t, bool);

/* pt type stack */
bool pt_insert_stack(uint8_t *user_vaddr);

/*init pt*/
void pt_init(struct thread *t);

#endif /* VM_PAGE_H */

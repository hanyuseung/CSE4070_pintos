#ifndef VM_FRAME_H
#define VM_FRAME_H

#include "lib/kernel/list.h"
#include "threads/thread.h"

enum palloc_flags;
/* forward declaration */
struct page_table_entry;

struct frame {
    void *kernel_addr;          /* 실제 물리 주소 */
    struct thread *owned;       /* 소유 프로세스  */
    void *user_vaddr;           /* 유저 가상 주소 */
    struct list_elem elem;      /* Frame table 은 리스트로 관리 */

    struct page_table_entry *pte; /* PTE와 매핑 */
};

void frame_init(void);
struct frame *frame_alloc(void);
void frame_free(void *kernel_addr);
struct frame *frame_find(void *kernel_addr);

void *try_alloc_kaddr(enum palloc_flags flag);

void frame_emplace(struct frame* f);

static void evict_frame(void);

struct list_elem* rotate_clock_ptr();

void remove_frame_lru(struct frame *f);
void handle_dirty_page(struct frame* f, bool dirty);


#endif /* VM_FRAME_H */

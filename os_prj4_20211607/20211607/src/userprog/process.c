#include "userprog/process.h"
#include <debug.h>
#include <inttypes.h>
#include <round.h>
#include <stdio.h>

#include <string.h>
#include "userprog/gdt.h"
#include "userprog/pagedir.h"
#include "userprog/tss.h"
#include "filesys/directory.h"
#include "filesys/file.h"
#include "filesys/filesys.h"
#include "threads/flags.h"
#include "threads/init.h"
#include "threads/interrupt.h"
#include "threads/palloc.h"
#include "threads/thread.h"
#include "threads/vaddr.h"

#include "vm/page.h"
#include <stdlib.h>



static thread_func start_process NO_RETURN;
static bool load (const char *cmdline, void (**eip) (void), void **esp);

/* Starts a new thread running a user program loaded from
   FILENAME.  The new thread may be scheduled (and may even exit)
   before process_execute() returns.  Returns the new process's
   thread id, or TID_ERROR if the thread cannot be created. */
tid_t
process_execute (const char *file_name) 
{
  // printf("[DEBUG]: Execute start\n");
  char *fn_copy;
  tid_t tid;

  /* Make a copy of FILE_NAME.
     Otherwise there's a race between the caller and load(). */
  fn_copy = palloc_get_page (0);
  if (fn_copy == NULL)
    return TID_ERROR;
  strlcpy (fn_copy, file_name, PGSIZE);
  

  /* run echo x -> console: echo x...  
     this subtle bug caused by not parsing the file_name
      ==> this is not a bug... echo.c print from idx 0, so "echo" will print first. 
          fuck you it takes 2hours to find this. Just check this at [exit] syscall.
     */

  /* Create a new thread to execute FILE_NAME. */

  // modified
  tid = thread_create (fn_copy, PRI_DEFAULT, start_process, fn_copy);

  if (tid == TID_ERROR){
    palloc_free_page (fn_copy); 
    return -1;
  }

  // find parent and save it.
  struct thread* cur = thread_current();
  struct thread* child = get_thread_by_tid(tid);
  if(child != NULL)
    child->parent_thread = cur;
  
  /*proj1: Info of child thread.*/
  struct child_info *ci = (struct child_info*)malloc(sizeof(struct child_info));
  ci->tid = tid;
  ci->exited = false;
  ci->exit_status = -1;
  ci->load_succes = false;
  sema_init(&ci -> load_sema, 0);
  sema_init(&ci -> wait_sema, 0);
  list_push_back(&(cur->child_list), &ci->elem);

  sema_down(&ci->load_sema);// Waiting function.. Wait for load done.

  // After load done(wakeup)
  

  if(!ci->load_succes) return -1;
  // printf("[DEBUG]: Execute done\n");
  return tid;
}

/* A thread function that loads a user process and starts it
   running. */
static void
start_process (void *file_name_)
{
  // printf("[DEBUG]: Process start\n");
  char *file_name = file_name_;
  struct intr_frame if_;
  bool success;

  

  /* Initialize interrupt frame and load executable. */
  memset (&if_, 0, sizeof if_);
  if_.gs = if_.fs = if_.es = if_.ds = if_.ss = SEL_UDSEG;
  if_.cs = SEL_UCSEG;
  if_.eflags = FLAG_IF | FLAG_MBS;
  success = load (file_name, &if_.eip, &if_.esp);


  /* process = thread. traversal parent->child_list & linking my child info.*/
  
  struct thread* cur = thread_current();
  struct thread* parent = cur->parent_thread;
  struct list_elem *e;
  

  if(parent != NULL) {
    for(e = list_begin(&parent ->child_list); e != list_end(&parent->child_list); e = list_next(e)){
      struct child_info* ci = list_entry(e, struct child_info, elem);
      if(ci -> tid == cur->tid) {
        ci->load_succes = success; // share load success information
        cur->child_info = ci;
        sema_up(&ci->load_sema); // wake up function!. Gae ggool. 
        

      }
    }
  }


  /* If load failed, quit. */
  palloc_free_page (file_name);
  if (!success) 
    thread_exit ();

  /* Start the user process by simulating a return from an
     interrupt, implemented by intr_exit (in
     threads/intr-stubs.S).  Because intr_exit takes all of its
     arguments on the stack in the form of a `struct intr_frame',
     we just point the stack pointer (%esp) to our stack frame
     and jump to it. */
  asm volatile ("movl %0, %%esp; jmp intr_exit" : : "g" (&if_) : "memory");
  NOT_REACHED ();
}

/* Waits for thread TID to die and returns its exit status.  If
   it was terminated by the kernel (i.e. killed due to an
   exception), returns -1.  If TID is invalid or if it was not a
   child of the calling process, or if process_wait() has already
   been successfully called for the given TID, returns -1
   immediately, without waiting.

   This function will be implemented in problem 2-2.  For now, it
   does nothing. */
int
process_wait (tid_t child_tid) 
{
  struct thread *cur = thread_current();
  struct list_elem* e = NULL;
  for(e = list_begin(&cur->child_list); e != list_end(&cur-> child_list); e = list_next(e)){
    struct child_info* ci = list_entry(e, struct child_info, elem);
    if(ci->tid == child_tid){

      sema_down(&ci->wait_sema);
      int status = ci->exit_status;
      list_remove(e);
      free(ci);
      return status;
    }
  }

  // Already dead or something wrong.
  return -1;
}

/* Free the current process's resources. */
void
process_exit (void)
{
  struct thread *cur = thread_current ();
  if(cur->child_info != NULL) {
    cur->child_info->exit_status = cur->exit_status;
    cur->child_info->exited = true;
    sema_up(&cur -> child_info ->wait_sema);

  }
  /* proj2 : when process done, file write allow */

  for (int i = 2; i < 128; i++) {
    if (cur->FD[i] != NULL) {
      file_close(cur->FD[i]);
      cur->FD[i] = NULL;
    }
  }

  if(cur ->now_running != NULL){
    file_allow_write(cur->now_running);
    file_close(cur->now_running);
    cur->now_running = NULL;
  }
  

  uint32_t* tmp_pd = cur->pagedir;
  /* Project 4: destroy supplemental page table */
  if (cur->page_table != NULL) {
    hash_destroy(&cur->page_table->table, pt_destroy_func);
    free(cur->page_table);
    cur->page_table = NULL;
  }
  if (tmp_pd != NULL) {
    cur->pagedir = NULL;
    pagedir_activate(NULL);
    pagedir_destroy(tmp_pd);
  }

  uint32_t *pd;

  /* Destroy the current process's page directory and switch back
     to the kernel-only page directory. */
  pd = cur->pagedir;
  if (pd != NULL) 
    {
      /* Correct ordering here is crucial.  We must set
         cur->pagedir to NULL before switching page directories,
         so that a timer interrupt can't switch back to the
         process page directory.  We must activate the base page
         directory before destroying the process's page
         directory, or our active page directory will be one
         that's been freed (and cleared). */
      cur->pagedir = NULL;
      pagedir_activate (NULL);
      pagedir_destroy (pd);
    }
  
}

/* Sets up the CPU for running user code in the current
   thread.
   This function is called on every context switch. */
void
process_activate (void)
{
  struct thread *t = thread_current ();

  /* Activate thread's page tables. */
  pagedir_activate (t->pagedir);

  /* Set thread's kernel stack for use in processing
     interrupts. */
  tss_update ();
}

/* We load ELF binaries.  The following definitions are taken
   from the ELF specification, [ELF1], more-or-less verbatim.  */

/* ELF types.  See [ELF1] 1-2. */
typedef uint32_t Elf32_Word, Elf32_Addr, Elf32_Off;
typedef uint16_t Elf32_Half;

/* For use with ELF types in printf(). */
#define PE32Wx PRIx32   /* Print Elf32_Word in hexadecimal. */
#define PE32Ax PRIx32   /* Print Elf32_Addr in hexadecimal. */
#define PE32Ox PRIx32   /* Print Elf32_Off in hexadecimal. */
#define PE32Hx PRIx16   /* Print Elf32_Half in hexadecimal. */

/* Executable header.  See [ELF1] 1-4 to 1-8.
   This appears at the very beginning of an ELF binary. */
struct Elf32_Ehdr
  {
    unsigned char e_ident[16];
    Elf32_Half    e_type;
    Elf32_Half    e_machine;
    Elf32_Word    e_version;
    Elf32_Addr    e_entry;
    Elf32_Off     e_phoff;
    Elf32_Off     e_shoff;
    Elf32_Word    e_flags;
    Elf32_Half    e_ehsize;
    Elf32_Half    e_phentsize;
    Elf32_Half    e_phnum;
    Elf32_Half    e_shentsize;
    Elf32_Half    e_shnum;
    Elf32_Half    e_shstrndx;
  };

/* Program header.  See [ELF1] 2-2 to 2-4.
   There are e_phnum of these, starting at file offset e_phoff
   (see [ELF1] 1-6). */
struct Elf32_Phdr
  {
    Elf32_Word p_type;
    Elf32_Off  p_offset;
    Elf32_Addr p_vaddr;
    Elf32_Addr p_paddr;
    Elf32_Word p_filesz;
    Elf32_Word p_memsz;
    Elf32_Word p_flags;
    Elf32_Word p_align;
  };

/* Values for p_type.  See [ELF1] 2-3. */
#define PT_NULL    0            /* Ignore. */
#define PT_LOAD    1            /* Loadable segment. */
#define PT_DYNAMIC 2            /* Dynamic linking info. */
#define PT_INTERP  3            /* Name of dynamic loader. */
#define PT_NOTE    4            /* Auxiliary info. */
#define PT_SHLIB   5            /* Reserved. */
#define PT_PHDR    6            /* Program header table. */
#define PT_STACK   0x6474e551   /* Stack segment. */

/* Flags for p_flags.  See [ELF3] 2-3 and 2-4. */
#define PF_X 1          /* Executable. */
#define PF_W 2          /* Writable. */
#define PF_R 4          /* Readable. */

static bool setup_stack (void **esp);
static bool validate_segment (const struct Elf32_Phdr *, struct file *);
static bool load_segment (struct file *file, off_t ofs, uint8_t *upage,
                          uint32_t read_bytes, uint32_t zero_bytes,
                          bool writable);

/* Loads an ELF executable from FILE_NAME into the current thread.
   Stores the executable's entry point into *EIP
   and its initial stack pointer into *ESP.
   Returns true if successful, false otherwise. */
bool
load (const char *file_name, void (**eip) (void), void **esp) 
{
  //printf("[DEBUG]: load start!\n");
  struct thread *t = thread_current ();
  struct Elf32_Ehdr ehdr;
  struct file *file = NULL;
  off_t file_ofs;
  bool success = false;
  int i;

  /* Allocate and activate page directory. */
  t->pagedir = pagedir_create ();
  if (t->pagedir == NULL) 
    goto done;

  /*project 4 init pt*/
  if (t->page_table == NULL)
    pt_init(t);

  process_activate ();

  /* file_name is full sentences like "ecoh x". */
  /* TODO : parse file name */
  // file_name -> whole file name.
  /* parse line */
  int file_len = strlen(file_name);
  char* tmp_name = (char*)malloc(sizeof(char)* (file_len + 1));
  char* argv[40];
  char* arg_addr[40];

  strlcpy(tmp_name, file_name, file_len+1);
  
  char* save_ptr = NULL;
  int argc = 0; argv[0] = NULL; // init
  for(char* token = strtok_r(tmp_name, " ", &save_ptr); token != NULL; 
  token = strtok_r(NULL, " ", &save_ptr)){
    argv[argc++] = token;
  }
  

  /* Open executable file. */
  file = filesys_open (argv[0]);
  
  if (file == NULL) 
    {
      printf ("load: %s: open failed\n", argv[0]);
      goto done; 
    }

  /* Read and verify executable header. */
  if (file_read (file, &ehdr, sizeof ehdr) != sizeof ehdr
      || memcmp (ehdr.e_ident, "\177ELF\1\1\1", 7)
      || ehdr.e_type != 2
      || ehdr.e_machine != 3
      || ehdr.e_version != 1
      || ehdr.e_phentsize != sizeof (struct Elf32_Phdr)
      || ehdr.e_phnum > 1024) 
    {
      printf ("load: %s: error loading executable\n", argv[0]);
      goto done; 
    }

  /* Read program headers. */
  file_ofs = ehdr.e_phoff;
  for (i = 0; i < ehdr.e_phnum; i++) 
    {
      struct Elf32_Phdr phdr;

      if (file_ofs < 0 || file_ofs > file_length (file))
        goto done;
      file_seek (file, file_ofs);

      if (file_read (file, &phdr, sizeof phdr) != sizeof phdr)
        goto done;
      file_ofs += sizeof phdr;
      switch (phdr.p_type) 
        {
        case PT_NULL:
        case PT_NOTE:
        case PT_PHDR:
        case PT_STACK:
        default:
          /* Ignore this segment. */
          break;
        case PT_DYNAMIC:
        case PT_INTERP:
        case PT_SHLIB:
          goto done;
        case PT_LOAD:
          if (validate_segment (&phdr, file)) 
            {
              bool writable = (phdr.p_flags & PF_W) != 0;
              uint32_t file_page = phdr.p_offset & ~PGMASK;
              uint32_t mem_page = phdr.p_vaddr & ~PGMASK;
              uint32_t page_offset = phdr.p_vaddr & PGMASK;
              uint32_t read_bytes, zero_bytes;
              if (phdr.p_filesz > 0)
                {
                  /* Normal segment.
                     Read initial part from disk and zero the rest. */
                  read_bytes = page_offset + phdr.p_filesz;
                  zero_bytes = (ROUND_UP (page_offset + phdr.p_memsz, PGSIZE)
                                - read_bytes);
                }
              else 
                {
                  /* Entirely zero.
                     Don't read anything from disk. */
                  read_bytes = 0;
                  zero_bytes = ROUND_UP (page_offset + phdr.p_memsz, PGSIZE);
                }
              if (!load_segment (file, file_page, (void *) mem_page,
                                 read_bytes, zero_bytes, writable))
                goto done;
            }
          else
            goto done;
          break;
        }
    }

  /* Set up stack. */
  if (!setup_stack (esp))
    goto done;
  //printf("Initial esp: %p\n", *esp);

  
  

  /*TODO: Construct Stack*/
  // argv[][...] : store in right - left. (in manual.)
 
  int total_len = 0;
  for(i = argc -1; i >= 0; i--){
    int len = strlen(argv[i]) +1;
    *esp -= len; // yes. grow downward.
    strlcpy(*esp, argv[i], len); // push.
    total_len += len;
    arg_addr[i] = *esp;
  }

  // Word align by 4.
  int word_align = (4 - (total_len%4)) % 4; 
  *esp -= word_align; 
  memset(*esp, 0, word_align);
  
  // by C standard, null sentinel.
  *esp -=4;
  *(uint32_t *)(*esp) = 0; 

  // Now push argv[] == arg_addr[]
  for(i = argc - 1; i >= 0; i--){
    *esp -= 4; 
    *(uint32_t *)(*esp) = (uint32_t)arg_addr[i];
  }

  // push argv pointer
  uint32_t arg_addr_start = (uint32_t)*esp;
  *esp -= 4;
  *(uint32_t *)(*esp) = arg_addr_start;

  // Now push argc(int)
  *esp -=4;
  *(uint32_t *)(*esp) = argc;

  // Fake return 0.
  *esp -=4;
  *(uint32_t *)(*esp) = 0;
  
  
  

  /* Start address. */
  *eip = (void (*) (void)) ehdr.e_entry;

  success = true;

  /* proj2 -> rox simple */
  file_deny_write(file);
  t->now_running = file;
  //hex_dump((uintptr_t)*esp, *esp, PHYS_BASE - (uintptr_t)*esp, true);
  free(tmp_name);
  

 done:
  /* We arrive here whether the load is successful or not. */
  if(!success) file_close (file);
  return success;
}

/* load() helpers. */

//static bool install_page (void *upage, void *kpage, bool writable);

/* Checks whether PHDR describes a valid, loadable segment in
   FILE and returns true if so, false otherwise. */
static bool
validate_segment (const struct Elf32_Phdr *phdr, struct file *file) 
{
  /* p_offset and p_vaddr must have the same page offset. */
  if ((phdr->p_offset & PGMASK) != (phdr->p_vaddr & PGMASK)) 
    return false; 

  /* p_offset must point within FILE. */
  if (phdr->p_offset > (Elf32_Off) file_length (file)) 
    return false;

  /* p_memsz must be at least as big as p_filesz. */
  if (phdr->p_memsz < phdr->p_filesz) 
    return false; 

  /* The segment must not be empty. */
  if (phdr->p_memsz == 0)
    return false;
  
  /* The virtual memory region must both start and end within the
     user address space range. */
  if (!is_user_vaddr ((void *) phdr->p_vaddr))
    return false;
  if (!is_user_vaddr ((void *) (phdr->p_vaddr + phdr->p_memsz)))
    return false;

  /* The region cannot "wrap around" across the kernel virtual
     address space. */
  if (phdr->p_vaddr + phdr->p_memsz < phdr->p_vaddr)
    return false;

  /* Disallow mapping page 0.
     Not only is it a bad idea to map page 0, but if we allowed
     it then user code that passed a null pointer to system calls
     could quite likely panic the kernel by way of null pointer
     assertions in memcpy(), etc. */
  if (phdr->p_vaddr < PGSIZE)
    return false;

  /* It's okay. */
  return true;
}

/* Loads a segment starting at offset OFS in FILE at address
   UPAGE.  In total, READ_BYTES + ZERO_BYTES bytes of virtual
   memory are initialized, as follows:

        - READ_BYTES bytes at UPAGE must be read from FILE
          starting at offset OFS.

        - ZERO_BYTES bytes at UPAGE + READ_BYTES must be zeroed.

   The pages initialized by this function must be writable by the
   user process if WRITABLE is true, read-only otherwise.

   Return true if successful, false if a memory allocation error
   or disk read error occurs. */
static bool
load_segment (struct file *file, off_t ofs, uint8_t *upage,
              uint32_t read_bytes, uint32_t zero_bytes, bool writable) 
{
  ASSERT ((read_bytes + zero_bytes) % PGSIZE == 0);
  ASSERT (pg_ofs (upage) == 0);
  ASSERT (ofs % PGSIZE == 0);

  struct file * reopen_file = file_reopen(file);
  file_seek (file, ofs);
  while (read_bytes > 0 || zero_bytes > 0) 
    {
      /* Calculate how to fill this page.
         We will read PAGE_READ_BYTES bytes from FILE
         and zero the final PAGE_ZERO_BYTES bytes. */
      size_t page_read_bytes = read_bytes < PGSIZE ? read_bytes : PGSIZE;
      size_t page_zero_bytes = PGSIZE - page_read_bytes;

      /* project 4: demanding paging */

      /* Not upload in advance. Memory managing is wroked only in pg fault handler. */
      if (!pt_insert_file (upage, reopen_file, ofs,
                            page_read_bytes, page_zero_bytes, writable))
        return false;

      /* Advance */
      read_bytes -= page_read_bytes;
      zero_bytes -= page_zero_bytes;
      ofs += page_read_bytes;
      upage += PGSIZE;
    }
  return true;
}

/* Create a minimal stack by mapping a zeroed page at the top of
   user virtual memory. */
static bool
setup_stack (void **esp) 
{
  uint8_t *upage = (uint8_t *) PHYS_BASE - PGSIZE;

  if(!pt_insert_stack(upage)){
    return false;
  }

  *esp = PHYS_BASE;
  return true;
}

/* Adds a mapping from user virtual address UPAGE to kernel
   virtual address KPAGE to the page table.
   If WRITABLE is true, the user process may modify the page;
   otherwise, it is read-only.
   UPAGE must not already be mapped.
   KPAGE should probably be a page obtained from the user pool
   with palloc_get_page().
   Returns true on success, false if UPAGE is already mapped or
   if memory allocation fails. */
bool
install_page (void *upage, void *kpage, bool writable)
{
  struct thread *t = thread_current ();

  /* Verify that there's not already a page at that virtual
     address, then map our page there. */
  return (pagedir_get_page (t->pagedir, upage) == NULL
          && pagedir_set_page (t->pagedir, upage, kpage, writable));
}

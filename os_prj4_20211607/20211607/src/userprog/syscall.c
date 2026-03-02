#include "userprog/syscall.h"
#include "devices/shutdown.h"
#include "devices/input.h"
#include <stdio.h>
#include <string.h>
#include <syscall-nr.h>
#include "threads/interrupt.h"
#include "threads/thread.h"
#include "threads/vaddr.h"
#include "threads/malloc.h"
#include "threads/synch.h"
#include "filesys/filesys.h"
#include "vm/page.h"

#define FD_MAX 128

#define STACK_MAX (8 * 1024 * 1024) // 8MB

struct lock filesys_lock;

struct lock print_lock;


static void syscall_handler (struct intr_frame *);

void
syscall_init (void) 
{
  intr_register_int (0x30, 3, INTR_ON, syscall_handler, "syscall");
  lock_init(&filesys_lock);
  lock_init(&print_lock);
}




int fibonacii(int n){
  int a = 0 ,b = 1,tmp;
  for(int i = 0; i < n; i++){
    tmp = a+b;
    a = b; b = tmp;
  }
  return a;
}
int max_of_four_int(int a, int b, int c, int d){
  int max = a;
  if(max < b) max = b;
  if(max < c) max = c;
  if(max < d) max = d;
  return max;
}






/* Use vaddr.h : is_user_vaddr */
void check_user_addr(const void* vaddr){
  if(vaddr < (void *)0x08048000|| vaddr == NULL || !is_user_vaddr(vaddr))
    exit(-1); // something wrong.
}

void buffer_isvalid(void *buffer, unsigned size, void *esp)
{
	struct page_table_entry* pte;
	unsigned i;
	char *check_buffer = (char *)buffer;
  for(i = 0; i < size; i++){
    check_user_addr((void*)check_buffer);
    pte = pt_find(thread_current()->page_table, (void*)check_buffer);
    check_buffer++;
  }
}


void halt(){
  shutdown_power_off();
}

void exit(int status){
  struct thread *cur = thread_current();
  char real_name[30];
  int i = 0;
  while(cur->name[i] != ' ' && cur->name[i]!='\0') i++;
  strlcpy(real_name, cur->name, i+1);
  cur->exit_status = status;

  printf("%s: exit(%d)\n", real_name, status);
  //printf("%s: exit(%d)\n", cur->name, status);
  
  /*proj2 - exit시 관리. now running file은 fd table에 포함 안되어있음*/
  for(int i = 3; i < FD_MAX; i++){
    if(cur->FD[i] != NULL){
      close(i);
    }
  }
  thread_exit();
}






tid_t exec(const char* cmd_line){
  check_user_addr(cmd_line);
  return process_execute(cmd_line);
}

// 
int wait(tid_t tid){
  //check_user_addr(pid); 2) check child ID is valid. - do in handlr
  // 1) wait child process until it finishes its work.
  // 3) get exit status from child thread when the child thread is dead.
  return process_wait(tid);
  // 4) busy waiting -> aply in process_wait()
}

int read(int fd, void *buffer, unsigned size) {
    check_user_addr(buffer);
    if (buffer == NULL) exit(-1);

    if (size == 0) return 0;

    /* STDIN */
    if (fd == 0) {
        unsigned i;
        uint8_t *buf = buffer;
        for (i = 0; i < size; i++) {
            buf[i] = input_getc();
        }
        return size;
    }

    /* File read */
    if (fd >= 3 && fd < FD_MAX) {
        struct file *f = thread_current()->FD[fd];
        if (f == NULL) exit(-1);

        /* 1) kernel buffer 확보 */
        void *kbuf = malloc(size);
        if (kbuf == NULL) exit(-1);

        /* 2) filesys_lock 아래에서 파일 → kernel buffer */
        lock_acquire(&filesys_lock);
        int bytes_read = file_read(f, kbuf, size);
        lock_release(&filesys_lock);

        /* 3) lock 없는 상태에서 kernel → user buffer 복사 */
        memcpy(buffer, kbuf, bytes_read);

        free(kbuf);
        return bytes_read;
    }

    return -1;
}

// file_deny_write(file*), file_allow_write(file*)
int write(int fd, const void *buffer, unsigned size) {
    check_user_addr(buffer);
    if (buffer == NULL) exit(-1);

    if (size == 0) return 0;

    /* STDOUT */
    if (fd == 1) {
        lock_acquire(&filesys_lock);
        putbuf(buffer, size);
        lock_release(&filesys_lock);
        return size;
    }

    /* File write */
    if (fd >= 3 && fd < FD_MAX) {
        struct file *f = thread_current()->FD[fd];
        if (f == NULL) exit(-1);

        /* 1) kernel buffer 확보 */
        void *kbuf = malloc(size);
        if (kbuf == NULL) exit(-1);

        /* 2) lock 없는 상태에서 user → kernel 복사 */
        memcpy(kbuf, buffer, size);
        /* 여기서 page fault 나도 filesys_lock 없음 */

        /* 3) filesys_lock 아래에서 kernel buffer → file */
        lock_acquire(&filesys_lock);
        int bytes_written = file_write(f, kbuf, size);
        lock_release(&filesys_lock);

        free(kbuf);
        return bytes_written;
    }

    return -1;
}


/* proj 2 */

// Create file
bool create(const char *file, unsigned initial_size){
  check_user_addr(file);
  if(file == NULL) return false;
  lock_acquire(&filesys_lock);
  
  bool ret = filesys_create(file, initial_size);
  lock_release(&filesys_lock);
 

  return ret;
}

// remove file
bool remove(const char*file){
  if(!file) exit(-1);
  bool ret = filesys_remove(file);
  return ret;
}

// open file -> fd
int open(const char*file){
  check_user_addr((const void*)file);
  if(file == NULL) return -1;
  lock_acquire(&filesys_lock);
  
  struct file* f = filesys_open(file);
  if(f == NULL) {
    lock_release(&filesys_lock);
    return -1;
  }

  struct thread *cur = thread_current();
  for(int i = 3; i < 128; i++){
    if(cur->FD[i] == NULL){
      cur->FD[i] = f;
      lock_release(&filesys_lock);
      
      return i;
    }
  }
  
  // wrong fd
  lock_release(&filesys_lock);
  
  return -1;
}

// close file
void close(int fd){
  struct thread* cur = thread_current();
  if(cur->FD[fd] == NULL) exit(-1);
  struct file* f = cur->FD[fd];
  thread_current()->FD[fd] = NULL;
  file_close(f);
  return;
}



/* int fd 가 아니라 &file 을 인자로 받음 */
// file size of fd
int filesize(int fd){
  struct file* f = thread_current()->FD[fd];
  if(f == NULL) return -1;

  int sz= file_length(f);

  return sz;
}

// change the cursur of fd to position
void seek(int fd, unsigned position){
  struct file* f = thread_current()->FD[fd];
  if(f == NULL) return;

  file_seek(f, position);

}

// tell the cursur position of fd
unsigned tell(int fd){
  struct file* f = thread_current()->FD[fd];
  if(f == NULL) return 0;

  unsigned cursor = file_tell(f);

  return cursor;
}


/*
1    SYS_HALT,                   
2    SYS_EXIT,                   
3    SYS_EXEC,                   
4    SYS_WAIT,                   
5    SYS_CREATE,                 
6    SYS_REMOVE,                 
7    SYS_OPEN,                   
8    SYS_FILESIZE,               
9    SYS_READ,                   
10   SYS_WRITE,                  
11   SYS_SEEK,                   
12   SYS_TELL,                   
13   SYS_CLOSE,
20   SYS_FIBONACCI
21   SYS_MAXFOUR                  
*/


// just call api...
static void
syscall_handler (struct intr_frame *f UNUSED) 
{
  // esp : caller stack ptr - syscall numeber is stored.
  // eax : return value.
  // for sc-bad-sp.
  check_user_addr(f->esp);

  uint32_t* argv= f->esp; // argv[0] -> syscall num.
  
  int syscall_num = *(int*) f->esp;
  switch (syscall_num)
  {
  case SYS_HALT:
    halt();
    break;
  case SYS_EXIT: 
    check_user_addr(argv + 1);
    exit((int) argv[1]);
    break;
  case SYS_EXEC: 
    check_user_addr(argv + 1);
    f->eax = exec((const char *)argv[1]);
    break;
  case SYS_WAIT:// pid
    check_user_addr(argv + 1);
    f->eax = wait((tid_t)argv[1]);
    break;
  case SYS_READ:
    check_user_addr(argv + 1);
    check_user_addr(argv + 2); // buffer check
    check_user_addr(argv + 3);
    f->eax = read((int)argv[1], (const void*)argv[2], (int)argv[3]);
    break;
  case SYS_WRITE: 
    buffer_isvalid( *(uint32_t *)(f->esp + 8), *(uint32_t *)(f->esp + 12), f->esp);
    f->eax = write((int)argv[1], (const void*)argv[2], (int)argv[3]);
    break;
  case SYS_FIBONACCI:
    check_user_addr(argv + 1);
    f->eax = fibonacii(argv[1]);
    break;
  case SYS_MAXFOUR:
    check_user_addr(argv + 1);
    check_user_addr(argv + 2);
    check_user_addr(argv + 3);
    check_user_addr(argv + 4);
    f->eax = max_of_four_int(argv[1], argv[2], argv[3], argv[4]);
    break;
  case SYS_CREATE:
    check_user_addr(argv + 1);
    check_user_addr(argv + 2);
    f->eax = create((const char*)argv[1], argv[2]);
    break;
  case SYS_REMOVE:
    check_user_addr(argv + 1);
    f->eax = remove((const char*)argv[1]);
    break;
  case SYS_OPEN:
    check_user_addr(argv + 1);
    f->eax = open((const char*)argv[1]);
    break;
  case SYS_CLOSE:
    check_user_addr(argv + 1);
    close((int)argv[1]);
    break;
  case SYS_FILESIZE:
    check_user_addr(argv + 1);
    f->eax = filesize(argv[1]);
    break;
  case SYS_SEEK:
    check_user_addr(argv + 1);
    check_user_addr(argv + 2);
    seek(argv[1],(unsigned) argv[2]);
    break;
  case SYS_TELL:
    check_user_addr(argv + 1);
    tell(argv[1]);
    break;
  
  default:
    //printf ("system call %d\n", syscall_num);
    exit(-1);
    thread_exit ();
    break;
  }
}





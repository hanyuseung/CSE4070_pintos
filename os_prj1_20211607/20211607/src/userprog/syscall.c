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



static void syscall_handler (struct intr_frame *);

void
syscall_init (void) 
{
  intr_register_int (0x30, 3, INTR_ON, syscall_handler, "syscall");
}


/* check is user vaddr. if 'no', exit.*/
void check_user_addr(const void* vaddr);
void halt(void);
void exit(int status);
tid_t exec(const char* cmd_line);
int wait(tid_t tid);
int read(int fd, void *buffer, unsigned size);
int write(int fd, const void *buffer, unsigned size);

/*user define syscall*/
int fibonacii(int n);
int max_of_four_int(int a, int b, int c, int d);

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
  if(vaddr == NULL || !is_user_vaddr(vaddr) ||
   !pagedir_get_page(thread_current()->pagedir, vaddr) 
   || is_kernel_vaddr(vaddr) ) 
    exit(-1); // something wrong.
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
  printf("%s: exit(%d)\n", real_name, status);
  cur->exit_status = status;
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

int read(int fd, void *buffer, unsigned size){
  check_user_addr(buffer);
  if(fd == 0){// STDIN
    unsigned i;
    for(i = 0; i < size; i++){
      ((uint8_t *)buffer)[i] = input_getc();
    }
    return size;
  }
  return -1;
}
int write(int fd, const void *buffer, unsigned size){
  check_user_addr(buffer);
  if(fd == 1){
    putbuf(buffer, size);
    return size;
  }
  return -1;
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
syscall_handler (struct intr_frame *f ) 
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
    check_user_addr(argv + 2);
    check_user_addr(argv + 3);
    f->eax = read((int)argv[1], (void*)argv[2], (int)argv[3]);
    break;
  case SYS_WRITE: 
    check_user_addr(argv + 1);
    check_user_addr(argv + 2);
    check_user_addr(argv + 3);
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
  
  default:
    printf ("system call %d\n", syscall_num);
    thread_exit ();
    break;
  }
}





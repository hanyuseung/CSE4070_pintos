#ifndef USERPROG_SYSCALL_H
#define USERPROG_SYSCALL_H

#include "process.h"
void syscall_init (void);
/* check is user vaddr. if 'no', exit.*/
void check_user_addr(const void* vaddr);
//void check_user_addr_buffer(const void* buffer, unsigned size);
void halt(void);
void exit(int status);
tid_t exec(const char* cmd_line);
int wait(tid_t tid);
int read(int fd, void *buffer, unsigned size);
int write(int fd, const void *buffer, unsigned size);

/*proj2 syscall*/
void close_all_file(void);
bool create(const char*file, unsigned initial_size);
bool remove(const char*file);
int open(const char*file);
void close(int fd);
int filesize(int fd);
void seek(int fd, unsigned position);
unsigned tell(int fd);


/*user define syscall*/
int fibonacii(int n);
int max_of_four_int(int a, int b, int c, int d);

#endif /* userprog/syscall.h */


# CSE4070 pintos
Sogang computer science CSE4070 - OS main project pintos.  
> 해당 README는 개인적으로 pintos 프로젝트 내용을 정리한 문서입니다. 
>
> 코드나 보고서를 그대로 copy 했다 걸리면 해당 프로젝트 0점 + 학점 2단계 하락입니다.
> 
> pintos 프로젝트를 진행하기 전 pintos manual을 찾아보시기를 강력히 권장합니다.

## 프로젝트 점수
- project 1,2는 만점입니다.
- project 3에서는 보고서 2점 감점과 MLFQS 일부 감점이 있었습니다.
- project 4에서는 mmap 감점이 있었습니다.

## 구현 내용
아래는 다음의 내용을 포함합니다.
- 각 단계의 프로젝트를 진행하기 전 무엇을 구현해야 하는가
- 그리고 이 코드에 어떻게 구현했는가

### project 1 - user program
 - stack argument passing
   - pintos manual을 반드시 읽어보고 80x86 Calling Convention을 따르도록 `load()` 함수를 작성할 것.
     
 - User Memory Access
   - system call handler에서 유저의 입력이 유저 영역이 맞는지 확인해야 한다.
   - `is_user_vaddr()`, `pagedir_get_page()`를 활용하여 invalid access를 사전 차단할 것.
    
 - System Calls
   - exit, wait: 동기화에 유의
   - read, write: STDIN, STDOUT 만 구현
   - exec: 인자로 받은 실행파일을 parsing 해야함에 유의
     
### project 2 - file system
  - FD table
    - `struct thread`에 FD table을 구현
      
  - file system call
    - pintos manual 읽고 syscall 구현하기
    - `close()`할때 fd 비우는거 생각하기
      
  - synchronization of file system
    - global lock으로 system call의 critical section 보호
      - *현재 코드에는 모든 file syscall에 lock이 들어가도록 잘못 설계되어 있습니다.*
      - *lock이 언제 필요한지 잘 생각하여 이를 수정하셔야 합니다.*
    - semaphore로 자식이 프로그램을 성공적으로 `load`할때 까지 기다리게 하기
      
### project 3 - scheduler
  - Alarm Clock: `timer_intterrupt()`
    - 스레드의 sleeping <-> wakeup을 관리
    - ready list 사용
    
  - Priority preemption
    - `thread_unblock()`으로 ready list에 새로 추가된 스레드가 더 높은 우선순위일 때
    - 실행중인 스레드가 `thread_set_priority()`로 우선순위가 낮아졌을 때 
    - 두 경우에 우선순위에 따라 preemption이 발생
      
  - Aging
    - ready list에 오래 머무르는 스레드들의 priority를 올린다.
      
  - *MLFQS: advanced scheduler*
    - *제 코드로는 대부분의 mlfqs테스트를 통과할 수 없습니다.*
    - *every tick, every second, every 4 tick 이 3가지 경우에 무엇을 계산하는지를 고려하여 정확히 코드를 작성하셔야 합니다.*
      
### project 4 - virtual memory
  - page table management
    - 수업시간에 배우는 VPN - PTE - PFN 구조를 사용할 수 없다. 소프트웨어에는 MMU가 없기 때문.
      - 따라서 `hash`자료형으로 virtual page frame - PTE를 매핑해야한다. 
    - 실제 physical memory frame은 array와 같이 저장되겠지만, 소프트웨어에서는 그게 불가능하다.
      - 따라서 각 frame들을 `list`로 연결해서 관리해야 한다.
    - disk는 pintos framework에서 지원해준다.
      - 따라서 우리는 `bitmap`으로 어떤 PTE를 swap disk의 어느 slot과 교체할 것인지 만 정하면 된다.
      - 수업시간에 배우는 second chance heuristic LRU 방식을 사용하여 evict를 결정하자.
    - 아래의 도식화 된 구조를 보면 이해가 편할 것이다.
      <img width="564" height="484" alt="image" src="https://github.com/user-attachments/assets/1d478654-567f-4dcb-9d55-724c11bd82e1" />
    
  - page fault handler
    1. page fault 발생한 fault address기준으로 PTE 찾기
    2. PTE가 없다?
       - Stack확장 가능 여부를 확인하고, 가능하다면 스택 PTE를 만든다.
       - Stack 확장이 불가능한 Invalid Access면 그대로 프로세스를 종료한다.
    3. read only 영역에 write 하려고 하는 것도 Invalid Access로 처리한다.
    4. PTE가 존재한다면 Page Frame을 할당한다. 이후 PTE 타입에 따라
       -  Stack growth 또는 초기 stack 할당
       -  disk swap을 수행한다.
      
   - *mmap*
     - *제 코드로는 mmap 테스트를 통과할 수 없으며, 해당하는 코드도 없습니다.*
       
  - *projcet 4 주의사항*
     -  userprog 부분 테스트를 중간중간 돌려보며 확인해야 합니다. 단 채점에 들어가지 않으니 꼭 pass할 필요는 없습니다.
     -  `vm/`에 파일들 만들면서 include 관리를 철저히 하셔야 합니다. 순환 참조등의 오류가 발생할 수 있습니다.
     -  project4는 특히 자신만의 설계와 이해가 중요하다고 생각합니다. 제 코드를 참고만 하시기를 바랍니다.
     -  제 이전 코드들만 따라서 여기까지 오신 분들은 file system call 쪽에 오류가 생길겁니다.  
        저는 주먹구구식으로 해결했지만 더 좋은 설계로 fancy하게 해결 하실 수 있을거라 믿습니다.

## 기타
- vscode의 ssh extention을 사용하시면 vi가 아닌 vscode 환경에서 코딩할 수 있습니다.
- 완전한 구현을 위해서는 project 3은 1주일, project 4는 1주일 이상이 필요한것 같습니다.
- 개별 테스트 체크하는 법 해당 테스트의 build 디렉토리에서 `make 경로/testname.result`
  - 예시: userprog/build 에서 `make tests/userprog/args-none.result`
  - 해당 테스트의 result와 output이 바뀝니다.
- 제 코드 품질이 그닥 좋지 않습니다. 참고만 해주세요.

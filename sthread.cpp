#include <iostream> // cout
#include <queue>    // queue
#include <setjmp.h> // setjmp( )
#include <signal.h> // signal( )
#include <stdio.h>  // perror( )
#include <stdlib.h> // exit( )
#include <string.h> // memcpy
#include <unistd.h> // sleep( ), alarm( )

#define scheduler_init()           \
    {                              \
        if (setjmp(main_env) == 0) \
            scheduler();           \
    }

#define scheduler_start()              \
    {                                  \
        if (setjmp(main_env) == 0)     \
            longjmp(scheduler_env, 1); \
    }

#define capture()                                             \
    {                                                         \
        register void *sp asm("sp");                          \
        register void *bp asm("bp");                          \
        cur_tcb->size = (int)((long long)bp - (long long)sp); \
        /* create a new heap space*/                          \
        cur_tcb->stack = malloc((size_t)cur_tcb->size);       \
        /*copy from func1's stack to this heap*/              \
        memcpy(cur_tcb->stack, sp, (size_t)cur_tcb->size);    \
        /*save current sp of the running htreat into tcb*/    \
        cur_tcb->sp = sp;                                     \
        thr_queue.push(cur_tcb);                              \
    }

#define sthread_yield()                                                               \
    {                                                                                 \
        if (alarmed) {                                                                \
            /* reset alarm if alarmed is true */                                      \
            alarmed = false;                                                          \
            /*save the current register state into the tcb jump env*/                 \
            if (setjmp(cur_tcb->env) == 0) {                                          \
                /* save current thread's stack*/                                      \
                capture();                                                            \
                /*jump back to scheduler*/                                            \
                longjmp(scheduler_env, 1);                                            \
            }                                                                         \
            /*when thread resumes, copy saved stack from the heap back into memory */ \
            memcpy(cur_tcb->sp, cur_tcb->stack, (size_t)cur_tcb->size);               \
        }                                                                             \
    }

#define sthread_init()                                      \
    {                                                       \
        if (setjmp(cur_tcb->env) == 0) {                    \
            capture();                                      \
            longjmp(main_env, 1);                           \
        }                                                   \
        memcpy(cur_tcb->sp, cur_tcb->stack, cur_tcb->size); \
    }

#define sthread_create(function, arguments) \
    {                                       \
        if (setjmp(main_env) == 0) {        \
            func = &function;               \
            args = arguments;               \
            thread_created = true;          \
            cur_tcb = new TCB();            \
            longjmp(scheduler_env, 1);      \
        }                                   \
    }

#define sthread_exit()                \
    {                                 \
        if (cur_tcb->stack != NULL) { \
            free(cur_tcb->stack);     \
            cur_tcb->stack = NULL;    \
        }                             \
        longjmp(scheduler_env, 1);    \
    }

using namespace std;

static jmp_buf main_env;
static jmp_buf scheduler_env;

// Thread control block
class TCB {
public:
    TCB() : sp(NULL), stack(NULL), size(0) {}
    jmp_buf env; // the execution environment captured by set_jmp( )
    void *sp;    // the stack pointer
    void *stack; // the temporary space to maintain the latest stack contents
    int size;    // the size of the stack contents
};
static TCB *cur_tcb; // the TCB of the current thread in execution

// The queue of active threads
static queue<TCB *> thr_queue;

// Alarm caught to switch to the next thread
static bool alarmed = false;
static void sig_alarm(int signo) {
    alarmed = true;
}

// A function to be executed by a thread
void (*func)(void *);
void *args = NULL;
static bool thread_created = false;

static void scheduler() {
    // invoke scheduler
    if (setjmp(scheduler_env) == 0) {
        cerr << "scheduler: initialized" << endl;
        if (signal(SIGALRM, sig_alarm) == SIG_ERR) {
            perror("signal function");
            exit(-1);
        }
        longjmp(main_env, 1);
    }

    // check if it was called from sthread_create( )
    if (thread_created == true) {
        thread_created = false;
        (*func)(args);
    }

    // restore the next thread's environment
    if ((cur_tcb = thr_queue.front()) != NULL) {
        thr_queue.pop();

        // allocate a time quontum of 5 seconds
        alarm(5);

        // return to the next thread's execution
        longjmp(cur_tcb->env, 1);
    }

    // no threads to schedule, simply return
    cerr << "scheduler: no more threads to schedule" << endl;
    longjmp(main_env, 2);
}

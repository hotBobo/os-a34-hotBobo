// User-level cooperative thread library.

#include "kernel/types.h"
#include "user/user.h"
#include "user/uthread.h"

#define MAXTHREAD 8
#define STACKSIZE 8192

// Saved registers. The field order must match the offsets
// used in uthread_switch.S.
struct context {
  uint64 ra;
  uint64 sp;
  uint64 s0, s1, s2, s3, s4, s5, s6, s7, s8, s9, s10, s11;
};

enum tstate { FREE, RUNNABLE, EXITED };

struct thread {
  struct context ctx;
  enum tstate state;
  void (*fn)(void *);
  void *arg;
  char stack[STACKSIZE] __attribute__((aligned(16)));
};

static struct thread threads[MAXTHREAD];
static int current;

extern void thread_switch(struct context *old, struct context *new);

// First code a new thread runs: thread_switch "returns" here.
static void
thread_start(void)
{
  struct thread *t = &threads[current];
  t->fn(t->arg);
  thread_exit();
}

// Next runnable thread after current, in id order with wraparound,
// or -1 if there is none.
static int
pick_next(void)
{
  for (int k = 1; k < MAXTHREAD; k++) {
    int id = (current + k) % MAXTHREAD;
    if (threads[id].state == RUNNABLE)
      return id;
  }
  return -1;
}

static void
switch_to(int next)
{
  int prev = current;
  current = next;
  thread_switch(&threads[prev].ctx, &threads[next].ctx);
}

void
thread_init(void)
{
  for (int i = 0; i < MAXTHREAD; i++)
    threads[i].state = FREE;
  threads[0].state = RUNNABLE;  // main keeps running on its own stack
  current = 0;
}

int
thread_create(void (*fn)(void *), void *arg)
{
  for (int i = 1; i < MAXTHREAD; i++) {
    struct thread *t = &threads[i];
    if (t->state == FREE) {
      memset(&t->ctx, 0, sizeof(t->ctx));
      t->fn = fn;
      t->arg = arg;
      t->ctx.ra = (uint64)thread_start;
      t->ctx.sp = (uint64)(t->stack + STACKSIZE);  // stacks grow down
      t->state = RUNNABLE;
      return i;
    }
  }
  return -1;
}

void
thread_yield(void)
{
  int next = pick_next();
  if (next >= 0)
    switch_to(next);
}

void
thread_exit(void)
{
  threads[current].state = EXITED;
  int next = pick_next();
  if (next >= 0)
    switch_to(next);
  // Nobody is left to run (or someone switched back to an exited thread).
  exit(0);
}

int
thread_join(int tid)
{
  if (tid < 0 || tid >= MAXTHREAD || tid == current || threads[tid].state == FREE)
    return -1;
  while (threads[tid].state == RUNNABLE)
    thread_yield();
  if (threads[tid].state != EXITED)
    return -1;
  threads[tid].state = FREE;
  return 0;
}

int
thread_self(void)
{
  return current;
}

void
mutex_lock(struct mutex *m)
{
  while (__sync_lock_test_and_set(&m->locked, 1) != 0)
    thread_yield();
}

void
mutex_unlock(struct mutex *m)
{
  __sync_lock_release(&m->locked);
}

// ---- Demo / self-test. ----

static struct mutex demo_lock;
static int demo_counter;

static void
worker(void *arg)
{
  int n = (int)(uint64)arg;
  for (int i = 0; i < n; i++) {
    printf("thread %d: %d\n", thread_self(), i);
    mutex_lock(&demo_lock);
    int v = demo_counter;
    thread_yield();  // try to break the critical section
    demo_counter = v + 1;
    mutex_unlock(&demo_lock);
  }
  // returning == thread_exit()
}

static void
noop(void *arg)
{
}

__attribute__((weak)) int
main(int argc, char *argv[])
{
  thread_init();
  int a = thread_create(worker, (void *)3);
  int b = thread_create(worker, (void *)3);
  int c = thread_create(worker, (void *)3);
  printf("created %d %d %d\n", a, b, c);

  int extra = 0;
  while (thread_create(noop, 0) >= 0)
    extra++;
  printf("slots filled: %d more, next create returns %d\n", extra,
         thread_create(noop, 0));

  printf("join self: %d, join 99: %d\n", thread_join(0), thread_join(99));
  for (int t = 1; t < 8; t++)
    thread_join(t);
  printf("counter = %d (expect 9)\n", demo_counter);
  printf("reuse slot: %d\n", thread_create(noop, 0));
  exit(0);
}
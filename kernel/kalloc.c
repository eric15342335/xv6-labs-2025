// Physical memory allocator, for user processes,
// kernel stacks, page-table pages,
// and pipe buffers. Allocates whole 4096-byte pages.

#include "types.h"
#include "param.h"
#include "memlayout.h"
#include "spinlock.h"
#include "riscv.h"
#include "defs.h"

void freerange(void *pa_start, void *pa_end);

extern char end[]; // first address after kernel.
                   // defined by kernel.ld.

struct run {
  struct run *next;
};

struct {
  struct spinlock lock;
  struct run *freelist;
} kmem[NCPU];  // one free list and lock per CPU

// Only one CPU steals at a time. Otherwise CPU A could hold a stolen
// batch in its hands while CPU B finds every list empty: a false "out of memory".
struct spinlock kmem_steal;

#define STEAL_MAX 64  // pages taken in one steal, so a dry CPU doesn't steal every time

void
kinit()
{
  for(int i = 0; i < NCPU; i++)
    initlock(&kmem[i].lock, "kmem");  // all lock names start with "kmem"
  initlock(&kmem_steal, "kmem_steal");
  freerange(end, (void*)PHYSTOP);
}

void
freerange(void *pa_start, void *pa_end)
{
  char *p;
  p = (char*)PGROUNDUP((uint64)pa_start);
  for(; p + PGSIZE <= (char*)pa_end; p += PGSIZE)
    kfree(p);
}

// Free the page of physical memory pointed at by pa,
// which normally should have been returned by a
// call to kalloc().  (The exception is when
// initializing the allocator; see kinit above.)
void
kfree(void *pa)
{
  struct run *r;

  if(((uint64)pa % PGSIZE) != 0 || (char*)pa < end || (uint64)pa >= PHYSTOP)
    panic("kfree");

  // Fill with junk to catch dangling refs.
  memset(pa, 1, PGSIZE);

  r = (struct run*)pa;

  push_off();  // no timer interrupt -> we stay on this CPU while using its id
  int id = cpuid();
  acquire(&kmem[id].lock);
  r->next = kmem[id].freelist;
  kmem[id].freelist = r;
  release(&kmem[id].lock);
  pop_off();
}

// Called when our own list is empty: move up to STEAL_MAX pages from
// another CPU's list to ours, and return one of them (or 0 if none left).
// Holds at most ONE kmem list lock at a time, so two CPUs stealing
// from each other can never deadlock.
static struct run *
steal(int me)
{
  struct run *first = 0, *last = 0;

  acquire(&kmem_steal);
  for(int i = 1; i < NCPU && first == 0; i++){
    int other = (me + i) % NCPU;
    acquire(&kmem[other].lock);
    first = last = kmem[other].freelist;
    if(first){
      for(int n = 1; n < STEAL_MAX && last->next; n++)
        last = last->next;
      kmem[other].freelist = last->next;  // other keeps the rest
    }
    release(&kmem[other].lock);
  }
  if(first){
    acquire(&kmem[me].lock);
    last->next = kmem[me].freelist;     // spares go on our list...
    kmem[me].freelist = first->next;
    release(&kmem[me].lock);
  }
  release(&kmem_steal);
  return first;                         // ...and we use the first page
}

// Allocate one 4096-byte page of physical memory.
// Returns a pointer that the kernel can use.
// Returns 0 if the memory cannot be allocated.
void *
kalloc(void)
{
  struct run *r;

  push_off();
  int id = cpuid();

  acquire(&kmem[id].lock);
  r = kmem[id].freelist;
  if(r)
    kmem[id].freelist = r->next;
  release(&kmem[id].lock);

  if(r == 0)
    r = steal(id);  // our own lock is NOT held here
  pop_off();

  if(r)
    memset((char*)r, 5, PGSIZE); // fill with junk
  return (void*)r;
}

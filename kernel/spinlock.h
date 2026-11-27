// Mutual exclusion lock.
struct spinlock {
  uint locked;       // Is the lock held?

  // For debugging:
  char *name;        // Name of lock.
  struct cpu *cpu;   // The cpu holding the lock.
#ifdef LAB_LOCK
  int nts;
  int n;
#endif
};

#ifdef LAB_LOCK
// Reader-writer lock.
struct rwspinlock {
  struct spinlock l;
  int readers;        // number of readers holding the lock (all fields guarded by l)
  int writer;         // 1 if a writer holds the lock
  int waiting;        // number of writers waiting for the lock
};
#endif

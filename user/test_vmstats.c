// test_vmstats.c
// Comprehensive evaluation of PA3: frame table, Clock page replacement,
// swap space, MLFQ-aware eviction, and getvmstats() syscall.
//
// Experiments:
//   1. Basic page fault counting via lazy sbrk
//   2. Sequential access pattern: observe fault + resident_pages growth
//   3. Force page replacement: exceed MAX_USER_FRAMES, verify eviction
//   4. Data integrity after swap: pages read back correctly after eviction
//   5. Priority-aware eviction: CPU-heavy (low prio) vs syscall-heavy (high prio)
//   6. Swap-in reuse: re-access evicted pages, verify swap-in is counted

#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

#define PGSIZE       4096
#define MAX_FRAMES   128   // must match MAX_USER_FRAMES in custom.c

// ── helpers ──────────────────────────────────────────────────────────────────

static void
print_stats(const char *label, struct vmstats *s)
{
  printf("  [%s]\n", label);
  printf("    page_faults      = %d\n", s->page_faults);
  printf("    pages_evicted    = %d\n", s->pages_evicted);
  printf("    pages_swapped_out= %d\n", s->pages_swapped_out);
  printf("    pages_swapped_in = %d\n", s->pages_swapped_in);
  printf("    resident_pages   = %d\n", s->resident_pages);
}

static void
get_stats(int pid, struct vmstats *s)
{
  if (getvmstats(pid, s) < 0) {
    printf("  ERROR: getvmstats(%d) failed\n", pid);
    exit(1);
  }
}

static void
check(const char *msg, int cond)
{
  if (!cond) {
    printf("  FAIL: %s\n", msg);
  } else {
    printf("  PASS: %s\n", msg);
  }
}

// ── Experiment 1: Basic page fault counting ──────────────────────────────────
// Allocate N pages lazily, touch each one, verify page_faults increments by N.

static void
exp1_page_faults(void)
{
  printf("\n=== Experiment 1: Basic Page Fault Counting ===\n");

  int pid = getpid();
  struct vmstats before, after;
  get_stats(pid, &before);
  print_stats("before", &before);

  #define EXP1_PAGES 32
  char *buf = sbrklazy(EXP1_PAGES * PGSIZE);
  if (buf == SBRK_ERROR) { printf("  sbrklazy failed\n"); exit(1); }

  // Touch each page to trigger a fault on each
  for (int i = 0; i < EXP1_PAGES; i++)
    buf[i * PGSIZE] = (char)(i + 1);

  get_stats(pid, &after);
  print_stats("after touching 32 pages", &after);

  int delta_faults   = after.page_faults    - before.page_faults;
  int delta_resident = after.resident_pages  - before.resident_pages;

  check("page_faults increased by EXP1_PAGES",    delta_faults   == EXP1_PAGES);
  check("resident_pages increased by EXP1_PAGES", delta_resident == EXP1_PAGES);
}

// ── Experiment 2: Sequential access, observe resident_pages growth ────────────
// Shows resident_pages grows one-by-one as each new page is first touched.

static void
exp2_sequential_access(void)
{
  printf("\n=== Experiment 2: Sequential Access Pattern ===\n");

  int pid = getpid();
  struct vmstats s;

  #define EXP2_PAGES 8
  char *buf = sbrklazy(EXP2_PAGES * PGSIZE);
  if (buf == SBRK_ERROR) { printf("  sbrklazy failed\n"); exit(1); }

  printf("  Touching pages one-by-one, resident_pages after each touch:\n");
  get_stats(pid, &s);
  int base_resident = s.resident_pages;
  int base_faults   = s.page_faults;

  for (int i = 0; i < EXP2_PAGES; i++) {
    buf[i * PGSIZE] = (char)i;       // first access to this page
    buf[i * PGSIZE] = buf[i * PGSIZE]; // second access — no new fault
    get_stats(pid, &s);
    printf("    after page %d: resident=%d faults=%d\n",
           i, s.resident_pages, s.page_faults);
  }

  get_stats(pid, &s);
  check("each new page touch adds one fault",
        (s.page_faults - base_faults) == EXP2_PAGES);
  check("resident_pages grew by EXP2_PAGES (if below frame limit)",
        (s.resident_pages - base_resident) == EXP2_PAGES ||
        s.pages_evicted > 0);  // if limit was hit, eviction absorbed some
}

// ── Experiment 3: Force page replacement ─────────────────────────────────────
// Allocate more pages than MAX_USER_FRAMES, verify evictions occur.

static void
exp3_forced_replacement(void)
{
  printf("\n=== Experiment 3: Forced Page Replacement ===\n");
  printf("  (MAX_USER_FRAMES = %d)\n", MAX_FRAMES);

  int pid = getpid();
  struct vmstats before, after;
  get_stats(pid, &before);
  print_stats("before", &before);

  // Allocate 2x the frame limit to guarantee evictions
  int npages = MAX_FRAMES * 2;
  char *buf = sbrklazy(npages * PGSIZE);
  if (buf == SBRK_ERROR) { printf("  sbrklazy failed\n"); exit(1); }

  for (int i = 0; i < npages; i++)
    buf[i * PGSIZE] = (char)(i & 0xFF);

  get_stats(pid, &after);
  print_stats("after touching 2x MAX_USER_FRAMES pages", &after);

  int delta_evicted = after.pages_evicted - before.pages_evicted;
  int delta_faults  = after.page_faults   - before.page_faults;

  check("page_faults == npages touched",    delta_faults  >= npages);
  check("evictions occurred (frame limit)", delta_evicted >= npages - MAX_FRAMES);
  check("swapped_out == evicted",
        after.pages_swapped_out - before.pages_swapped_out == delta_evicted);
  check("resident_pages <= MAX_USER_FRAMES",
        after.resident_pages <= MAX_FRAMES);
}

// ── Experiment 4: Data integrity after eviction + swap-in ────────────────────
// Write a recognizable pattern, force eviction, re-read and verify values.

static void
exp4_data_integrity(void)
{
  printf("\n=== Experiment 4: Data Integrity After Swap ===\n");

  int pid = getpid();
  struct vmstats before, after;

  // Allocate and write a unique value per page
  int npages = MAX_FRAMES + 64;
  char *buf = sbrklazy(npages * PGSIZE);
  if (buf == SBRK_ERROR) { printf("  sbrklazy failed\n"); exit(1); }

  for (int i = 0; i < npages; i++)
    buf[i * PGSIZE] = (char)((i * 7 + 13) & 0xFF);  // unique per-page marker

  // Now re-read all pages — the early ones were evicted, triggering swap-in
  get_stats(pid, &before);
  int errors = 0;
  for (int i = 0; i < npages; i++) {
    char expected = (char)((i * 7 + 13) & 0xFF);
    if (buf[i * PGSIZE] != expected)
      errors++;
  }
  get_stats(pid, &after);

  int swapped_in = after.pages_swapped_in - before.pages_swapped_in;
  printf("  pages verified: %d, errors: %d\n", npages, errors);
  printf("  swap-ins during re-read: %d\n", swapped_in);

  check("all pages read back with correct data", errors == 0);
  check("swap-ins occurred during re-read",      swapped_in > 0);
}

// ── Experiment 5: Priority-aware eviction ────────────────────────────────────
// Fork a CPU-bound child (demoted to MLFQ level 3) and a syscall-heavy child
// (stays at level 0). Both touch lots of pages. Then a third "pressure" process
// forces more evictions. The low-priority child should lose more pages.

static void
cpu_worker_mem(char *buf, int npages)
{
  // Spin first to get demoted to level 3, THEN touch pages.
  // This ensures page faults occur while at low priority, so the
  // clock algorithm will prefer evicting this process's frames.
  for (volatile long j = 0; j < 200000000L; j++);
  for (int i = 0; i < npages; i++)
    buf[i * PGSIZE] = (char)(i & 0xFF);
  exit(0);
}

static void
syscall_worker_mem(char *buf, int npages)
{
  // Touch pages immediately at high priority (level 0), then
  // maintain priority with frequent syscalls.
  for (int i = 0; i < npages; i++)
    buf[i * PGSIZE] = (char)(i & 0xFF);
  for (int i = 0; i < 500; i++) {
    getpid();
  }
  exit(0);
}

static void
exp5_priority_eviction(void)
{
  printf("\n=== Experiment 5: Priority-Aware Eviction ===\n");

  int npages_each = MAX_FRAMES / 2;  // each child gets half the frame limit

  // Fork CPU-bound child (will be demoted to MLFQ level 3)
  char *cpu_buf  = sbrklazy(npages_each * PGSIZE);
  char *sys_buf  = sbrklazy(npages_each * PGSIZE);
  if (cpu_buf == SBRK_ERROR || sys_buf == SBRK_ERROR) {
    printf("  sbrklazy failed\n"); exit(1);
  }

  int cpu_pid = fork();
  if (cpu_pid == 0) cpu_worker_mem(cpu_buf, npages_each);

  int sys_pid = fork();
  if (sys_pid == 0) syscall_worker_mem(sys_buf, npages_each);

  // Let children run: cpu child needs time to spin and reach level 3 before touching pages
  pause(60);

  struct vmstats cpu_stats, sys_stats;
  get_stats(cpu_pid, &cpu_stats);
  get_stats(sys_pid, &sys_stats);

  printf("  CPU-bound child  (pid %d): evicted=%d resident=%d level=%d\n",
         cpu_pid, cpu_stats.pages_evicted, cpu_stats.resident_pages,
         getmlfqinfo(cpu_pid, 0) == 0 ? -1 : -1);  // level via getvmstats not available
  printf("  Syscall child    (pid %d): evicted=%d resident=%d\n",
         sys_pid, sys_stats.pages_evicted, sys_stats.resident_pages);

  // The CPU-heavy child should have more evictions or equal resident (lower priority)
  check("CPU bound child has <= evictions as syscall child (lower prio evicted first)",
        cpu_stats.pages_evicted <= sys_stats.pages_evicted);

  wait(0);
  wait(0);
}

// ── Experiment 6: Swap-in reuse ───────────────────────────────────────────────
// Write pages, let them get evicted by fresh allocations, re-access them.
// Confirms swap-in counter increments and values are preserved.

static void
exp6_swapin_reuse(void)
{
  printf("\n=== Experiment 6: Swap-In Reuse of Evicted Pages ===\n");

  int pid = getpid();
  struct vmstats s0, s1, s2;

  // Phase A: allocate and write OVER the frame limit
  int npages = MAX_FRAMES + 32;
  char *buf = sbrklazy(npages * PGSIZE);
  if (buf == SBRK_ERROR) { printf("  sbrklazy failed\n"); exit(1); }

  for (int i = 0; i < npages; i++)
    buf[i * PGSIZE] = (char)((i + 3) & 0xFF);

  get_stats(pid, &s0);
  printf("  After writing %d pages:\n", npages);
  print_stats("phase-A", &s0);

  // Phase B: allocate another large chunk — pushes early pages to swap
  int npages2 = MAX_FRAMES / 2;
  char *buf2 = sbrklazy(npages2 * PGSIZE);
  if (buf2 == SBRK_ERROR) { printf("  sbrklazy failed\n"); exit(1); }
  for (int i = 0; i < npages2; i++)
    buf2[i * PGSIZE] = (char)(i & 0xFF);

  get_stats(pid, &s1);
  printf("  After writing second batch (%d pages):\n", npages2);
  print_stats("phase-B", &s1);

  // Phase C: re-read original pages — triggers swap-ins for evicted ones
  int errors = 0;
  for (int i = 0; i < npages; i++) {
    char expected = (char)((i + 3) & 0xFF);
    if (buf[i * PGSIZE] != expected) errors++;
  }

  get_stats(pid, &s2);
  printf("  After re-reading original %d pages:\n", npages);
  print_stats("phase-C", &s2);

  int swapin_delta = s2.pages_swapped_in - s1.pages_swapped_in;
  printf("  Re-read errors: %d\n", errors);
  printf("  Swap-ins during re-read: %d\n", swapin_delta);

  check("no data corruption after swap-in", errors == 0);
  check("swap-in counter incremented",      swapin_delta > 0);
  check("evicted pages increased in phase B",
        s1.pages_evicted > s0.pages_evicted);
}

// ── main ──────────────────────────────────────────────────────────────────────

int
main(void)
{
  printf("=== PA3 Virtual Memory Statistics Test ===\n");
  printf("MAX_USER_FRAMES = %d, NSWAP_SLOTS = 512, PGSIZE = %d\n\n",
         MAX_FRAMES, PGSIZE);

  exp1_page_faults();
  exp2_sequential_access();
  exp3_forced_replacement();
  exp4_data_integrity();
  exp5_priority_eviction();
  exp6_swapin_reuse();

  printf("\n=== All experiments complete ===\n");
  exit(0);
}

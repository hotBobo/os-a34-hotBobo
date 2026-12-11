#include "kernel/types.h"
#include "kernel/vmstat.h"
#include "user/user.h"

static void
show(char *label)
{
  struct vmstat st;
  if (vmstat(&st) < 0) {
    printf("vmstat failed\n");
    exit(1);
  }
  printf("%s: sz=%ld resident=%ld lazy=%ld ptpages=%ld free=%ld\n", label,
         st.sz, st.resident, st.lazy, st.ptpages, st.freepages);
}

int
main(void)
{
  show("start");
  char *p = sbrklazy(10 * 4096);
  show("after sbrklazy(10 pages)");
  p[0] = 1;
  show("after touching 1 page");
  printf("bad pointer returns %d\n", vmstat((struct vmstat *)0xffffffffffUL));
  exit(0);
}
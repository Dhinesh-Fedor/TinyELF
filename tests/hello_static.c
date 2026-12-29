// Prints what it received from the loader, then exits with status 7.

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/auxv.h>
#include <time.h>
#include <unistd.h>

static void at_exit(void) { puts("atexit ran"); }

int main(int argc, char **argv) {
  atexit(at_exit);
  printf("argc=%d\n", argc);
  for (int i = 1; i < argc; i++)
    printf("argv[%d]=%s\n", i, argv[i]);
  const char *value = getenv("TINYELF_TEST");
  printf("env=%s\n", value ? value : "(unset)");

  const char *name = (const char *)getauxval(AT_EXECFN);
  int aux_ok = getauxval(AT_PAGESZ) == (unsigned long)sysconf(_SC_PAGESIZE) &&
               getauxval(AT_RANDOM) != 0 && getauxval(AT_PHDR) != 0 &&
               name && strcmp(name, argv[0]) == 0;
  printf("auxv=%s\n", aux_ok ? "ok" : "bad");

  // Uses the heap, floating-point formatting and the vDSO clock.
  char *block = malloc(1 << 20);
  if (!block)
    return 1;
  memset(block, 1, 1 << 20);
  free(block);
  struct timespec now;
  if (timespec_get(&now, TIME_UTC) != TIME_UTC)
    return 1;
  printf("float=%.2f\n", argc * 1.5);
  return 7;
}

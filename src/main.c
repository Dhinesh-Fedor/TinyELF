// CLI entry: `tinyelf --info <elf>` dumps headers, `tinyelf <elf> [args]` runs it.

#include "elf_info.h"
#include "elf_loader.h"

#include <stdio.h>
#include <string.h>

int main(int argc, char **argv, char **envp) {
  if (argc == 3 && strcmp(argv[1], "--info") == 0)
    return elf_info(argv[2]) == 0 ? 0 : 1;

  if (argc < 2 || strcmp(argv[1], "--info") == 0) {
    fprintf(stderr, "usage: tinyelf --info <elf>\n"
                    "       tinyelf <elf> [args...]\n");
    return 2;
  }

  // The program sees its own path as argv[0].
  elf_load(argv[1], argv + 1, envp);
  return 1;
}

// Loads a supported executable: parse, validate, map, then jump to its entry.

#define _GNU_SOURCE

#include "elf_loader.h"

#include "elf_mapper.h"
#include "elf_parser.h"
#include "elf_validate.h"

#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/auxv.h>
#include <sys/mman.h>
#include <sys/random.h>
#include <sys/stat.h>
#include <unistd.h>

#define STACK_SIZE ((size_t)8 * 1024 * 1024)
#define MAX_AUXV 24

typedef struct {
  char *base;
  char *top; // next free byte is just below this
} Stack;

static size_t count_strings(char *const *strings) {
  size_t n = 0;
  while (strings[n])
    n++;
  return n;
}

// Copies bytes below the current top. Returns NULL if they do not fit in the
// first half of the stack, which leaves the rest for the program to use.
static void *stack_push(Stack *stack, const void *data, size_t size) {
  size_t used = (size_t)(stack->base + STACK_SIZE - stack->top);
  if (size > STACK_SIZE / 2 - used)
    return NULL;
  stack->top -= size;
  memcpy(stack->top, data, size);
  return stack->top;
}

static int push_strings(Stack *stack, char *const *strings, size_t n,
                        uintptr_t *out) {
  for (size_t i = 0; i < n; i++) {
    void *copy = stack_push(stack, strings[i], strlen(strings[i]) + 1);
    if (!copy)
      return -1;
    out[i] = (uintptr_t)copy;
  }
  return 0;
}

// Returns the address of the program headers in the mapped program, or 0 if
// they are not part of any segment.
static uintptr_t mapped_phdrs(const Elf64_Ehdr *e, const Elf64_Phdr *p) {
  Elf64_Xword size = (Elf64_Xword)e->e_phnum * sizeof(*p);
  for (size_t i = 0; i < e->e_phnum; i++) {
    if (p[i].p_type != PT_LOAD || e->e_phoff < p[i].p_offset)
      continue;
    Elf64_Off delta = e->e_phoff - p[i].p_offset;
    if (delta <= p[i].p_filesz && size <= p[i].p_filesz - delta)
      return (uintptr_t)(p[i].p_vaddr + delta);
  }
  return 0;
}

// Builds the initial stack described by the x86-64 System V ABI. From low to
// high addresses: argc, argv, NULL, envp, NULL, auxiliary vector, strings.
// Returns the initial stack pointer, or NULL on failure.
static uintptr_t *build_stack(const Elf64_Ehdr *e, const Elf64_Phdr *p,
                              const char *path, char *const *argv,
                              char *const *envp) {
  Stack stack;
  stack.base = mmap(NULL, STACK_SIZE, PROT_READ | PROT_WRITE,
                    MAP_PRIVATE | MAP_ANONYMOUS | MAP_STACK | MAP_NORESERVE,
                    -1, 0);
  if (stack.base == MAP_FAILED)
    return NULL;
  stack.top = stack.base + STACK_SIZE;

  size_t argc = count_strings(argv), envc = count_strings(envp);
  // argc, argv and envp with their NULL terminators, then the auxv pairs.
  size_t words = 1 + argc + 1 + envc + 1 + 2 * MAX_AUXV;
  uintptr_t *table = calloc(words, sizeof(*table));
  unsigned char random[16];
  if (!table || getrandom(random, sizeof(random), 0) != sizeof(random))
    goto fail;

  void *random_copy = stack_push(&stack, random, sizeof(random));
  void *path_copy = stack_push(&stack, path, strlen(path) + 1);
  void *platform = stack_push(&stack, "x86_64", sizeof("x86_64"));
  uintptr_t *next = table;
  *next++ = argc;
  if (!random_copy || !path_copy || !platform ||
      push_strings(&stack, argv, argc, next) < 0)
    goto fail;
  next += argc + 1;
  if (push_strings(&stack, envp, envc, next) < 0)
    goto fail;
  next += envc + 1;

  // Values that describe the machine or the process are the same as the ones
  // the kernel gave to tinyelf itself.
  const uintptr_t auxv[][2] = {
      {AT_PHDR, mapped_phdrs(e, p)},
      {AT_PHENT, sizeof(Elf64_Phdr)},
      {AT_PHNUM, e->e_phnum},
      {AT_PAGESZ, getauxval(AT_PAGESZ)},
      {AT_BASE, 0},
      {AT_FLAGS, 0},
      {AT_ENTRY, e->e_entry},
      {AT_UID, getauxval(AT_UID)},
      {AT_EUID, getauxval(AT_EUID)},
      {AT_GID, getauxval(AT_GID)},
      {AT_EGID, getauxval(AT_EGID)},
      {AT_SECURE, getauxval(AT_SECURE)},
      {AT_HWCAP, getauxval(AT_HWCAP)},
      {AT_HWCAP2, getauxval(AT_HWCAP2)},
      {AT_CLKTCK, getauxval(AT_CLKTCK)},
      {AT_SYSINFO_EHDR, getauxval(AT_SYSINFO_EHDR)},
      {AT_MINSIGSTKSZ, getauxval(AT_MINSIGSTKSZ)},
      {AT_RANDOM, (uintptr_t)random_copy},
      {AT_PLATFORM, (uintptr_t)platform},
      {AT_EXECFN, (uintptr_t)path_copy},
      {AT_NULL, 0},
  };
  _Static_assert(sizeof(auxv) / sizeof(auxv[0]) <= MAX_AUXV,
                 "MAX_AUXV is too small");
  memcpy(next, auxv, sizeof(auxv));

  // The stack pointer must be 16-byte aligned when the program starts.
  size_t bytes = words * sizeof(*table);
  size_t padding = (uintptr_t)(stack.top - bytes) & 15;
  const char zeros[16] = {0};
  if (!stack_push(&stack, zeros, padding) || !stack_push(&stack, table, bytes))
    goto fail;
  free(table);
  return (uintptr_t *)stack.top;

fail:
  free(table);
  munmap(stack.base, STACK_SIZE);
  return NULL;
}

static _Noreturn void jump_to_entry(uintptr_t entry, uintptr_t *sp) {
  // The ABI passes an exit handler in rdx, so it must be zero here.
  __asm__ volatile("mov %0, %%rsp\n\t"
                   "xor %%edx, %%edx\n\t"
                   "xor %%ebp, %%ebp\n\t"
                   "cld\n\t"
                   "jmp *%1"
                   : : "S"(sp), "a"(entry) : "rdx", "memory");
  __builtin_unreachable();
}

static int needs_interpreter(const Elf64_Phdr *p, size_t n) {
  for (size_t i = 0; i < n; i++)
    if (p[i].p_type == PT_INTERP)
      return 1;
  return 0;
}

int elf_load(const char *path, char *const *argv, char *const *envp) {
  if (!path || !argv || !envp)
    return -1;

  int fd = open(path, O_RDONLY);
  if (fd < 0) {
    perror(path);
    return -1;
  }

  struct stat st;
  if (fstat(fd, &st) < 0) {
    perror("fstat");
    close(fd);
    return -1;
  }

  Elf64_Ehdr e;
  if (elf_read_header(fd, &e) < 0 || elf_validate(&e) < 0) {
    fprintf(stderr, "unsupported or invalid ELF\n");
    close(fd);
    return -1;
  }

  Elf64_Phdr *p = NULL;
  if (elf_read_phdrs(fd, &e, &p) < 0 ||
      elf_validate_loads(p, e.e_phnum, st.st_size) < 0) {
    fprintf(stderr, "invalid program headers\n");
    free(p);
    close(fd);
    return -1;
  }

  if (needs_interpreter(p, e.e_phnum)) {
    fprintf(stderr, "dynamically linked executables are not supported\n");
    free(p);
    close(fd);
    return -1;
  }

  uintptr_t *sp = build_stack(&e, p, path, argv, envp);
  if (!sp) {
    fprintf(stderr, "could not build the initial stack\n");
    free(p);
    close(fd);
    return -1;
  }

  if (elf_map_segments(fd, p, e.e_phnum) < 0) {
    perror("mapping");
    free(p);
    close(fd);
    return -1;
  }

  free(p);
  close(fd);
  fprintf(stderr, "segments mapped; entry point: 0x%lx\n",
          (unsigned long)e.e_entry);
  jump_to_entry((uintptr_t)e.e_entry, sp);
}

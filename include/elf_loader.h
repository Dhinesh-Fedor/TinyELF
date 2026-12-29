#ifndef TINYELF_LOADER_H
#define TINYELF_LOADER_H

// Loads and runs the executable at path. argv and envp are NULL-terminated and
// are passed to the program. Returns -1 on failure and never returns on success.
int elf_load(const char *path, char *const *argv, char *const *envp);

#endif

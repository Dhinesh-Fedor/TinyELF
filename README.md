# TinyELF

Minimal ELF64 loader for Linux x86-64. Parses, validates, and maps static non-PIE executables and then jumps into their entry point with a newly built process stack.

## Features

- ELF64 header parsing
- Program-header parsing
- PT_LOAD validation
- Page-aligned segment mapping
- BSS mapping
- ELF permission handling
- ELF information mode
- Process entry stack (argc, argv, envp, auxiliary vector)
- Entry-point execution via direct jump

## Architecture

```text
CLI
 |
ELF Parser
 |
Validator
 |
Segment Mapper
 |
Loader
```

## Project Structure

```text
include/       Public module interfaces
src/           Parser, validation, mapping, loader, CLI
tests/         Unit tests, assembly fixtures, and a static C test program
build/         Object files and final binaries (generated)
```

## Requirements

- Linux x86-64
- GCC or Clang
- GNU binutils
- GNU Make

## Build

```bash
make
```

## Usage

Inspect an ELF:

```bash
./build/tinyelf --info ./binary
```

Load, map, and run a supported executable:

```bash
./build/tinyelf ./binary [args...]
```

The arguments and the current environment are passed to the program.

Try it with the bundled fixtures:

```bash
make hello_print
./build/tinyelf ./build/hello_print
```
Expected output:
```
segments mapped; entry point: 0x401000
hello from tinyelf
```

The loader maps the program's `PT_LOAD` segments and then transfers control to its ELF entry point. The program must be a static non-PIE `ET_EXEC`. It can be freestanding, like `tests/hello_print.S`, or a C program linked with `gcc -static -no-pie`, like `tests/hello_static.c`.

## Tests

```bash
make test
```
The test suite covers:
- Valid and invalid ELF headers
- Truncated ELF input
- Invalid segment sizes and file ranges
- Virtual-address overflow and alignment
- BSS zero-initialization
- BSS-only segments with nonzero page offsets
- Execution of the bundled freestanding sample
- A static C program: arguments, environment, auxiliary vector, heap, and exit status
- Rejection of dynamically linked executables

The static C test needs the static version of libc.

## Limitations

- Static non-PIE ELF64 only
- No dynamic linker support; dynamically linked executables are rejected
- No PIE support

## Future Work

- PIE support
- PT_INTERP handling
- Dynamic linking

## License

MIT License

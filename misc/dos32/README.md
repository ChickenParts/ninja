# Ninja for DOS (NINJA_DOS32)

This directory holds the cross-build support for running Ninja on DOS with
the ChickenParts LLVM dos32 runtime (an i386 DPMI client, `i386-pc-msdos`).
The DOS code is opt-in: everything is behind the `NINJA_DOS32` CMake option.

## Building

```
cmake -G Ninja -S . -B build-dos32 \
  -DCMAKE_TOOLCHAIN_FILE=misc/dos32/i386-pc-msdos.cmake \
  -DNINJA_DOS32=ON -DLLVM_ROOT=/path/to/chickenparts-llvm
ninja -C build-dos32 NINJA.EXE NINJATST.EXE DOSCHILD.EXE
```

`LLVM_ROOT` must be a ChickenParts LLVM install whose Clang resource
directory carries `lib/dos32`. `NINJATST.EXE` is `ninja_test`, and
`DOSCHILD.EXE` is the child program its DOS subprocess tests run. Put both in
the same directory and run `NINJATST` from there.

## How Ninja behaves on DOS

- **One command at a time.** DOS EXEC runs a child to completion, so `-j` is
  always 1. Asking for more prints a note and runs one step at a time.
- **Output capture.** Each step's stdout and stderr go to a temporary file
  `NJxxxxxx.TMP` in `%TEMP%` (or `%TMP%`, or the current directory), which is
  read back after the step. `pool = console` steps write to the screen.
- **Running programs.** The first word of a command is the program, found
  the way COMMAND.COM finds it: the current directory, then `PATH`, trying
  `.COM`, `.EXE` and `.BAT`. `.BAT` files and bare names that are not found
  (built-ins such as `COPY`) run through `%COMSPEC% /C`. A name with a path
  or an extension that does not exist fails the step.
- **126-character limit.** DOS command lines hold at most 126 characters. A
  longer command fails with
  `ninja: command line is N characters; DOS allows 126. Use rspfile.`
  Use `rspfile` and `@file` arguments, which Clang and LLD both accept.
- **8.3 names.** The build log is `NINJA.LOG`, the deps log is `NINJA.DEP`,
  their recompaction temporaries are `NINJA.LRC` and `NINJA.DRC`, and the
  default manifest is `BUILD.NIN`.
- **Timestamps.** FAT keeps modification times to 2 seconds. An input edited
  within 2 seconds of the build that last used it can look up to date.
- **Console.** Status is printed one line per step, because the DOS console
  cannot clear a line without ANSI.SYS.
- **Not available.** The jobserver (`--jobserver`, `MAKEFLAGS`) and
  `-t browse`.
- **Memory.** The image reserves a 16 MB heap and a 1 MB stack
  (`src/dos32_layout.S`). The dos32 default, a 256 KB heap with a 64 KB stack
  directly above it, overflows on Ninja's 64 KB file-read buffer and corrupts
  the heap.

## Runtime gaps (interim workarounds)

These are tracked in ChickenParts/llvm. Remove each workaround once its
issue is fixed.

- **No `truncate()`/`ftruncate()`**
  ([ChickenParts/llvm#416](https://github.com/ChickenParts/llvm/issues/416),
  still open for these after its wide-character part landed). On DOS,
  `Truncate()` in `src/util.cc` rewrites the file's leading bytes instead.
- **`NINJATST.EXE` uses `src/test_dos32.{h,cc}`**, a small
  googletest-compatible framework based on the one Ninja shipped from 2014 to
  2019, written while the runtime had no wide characters. The runtime now has
  them (#416), so GoogleTest itself can replace it.

The runtime now provides `strerror()` messages (#415) and a public
synchronous spawn, `dos32_spawn_wait()` in `<dos32/process.h>` (#417), which
`src/subprocess-dos32.cc` calls from one wrapper, `RunDosCommand()`.

## Tests that do not run on DOS

See `test-exclusions.txt`. Each entry gives a reason.

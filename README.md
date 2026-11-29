### Description
This is to start the idea I have in my head. to create a terminal application that will observe my most 
used directory path and feed them into my terminal session when I start a terminal session. 
Down the line I need a TUI app to show me the statistics about where I have been the most. 
Something like a heat-map. the calc should be based on time and count.  

- I do not want to use dependencies make it ur self policy.
- I want this to make use of File-desciptors

### TOOLS
- C
- Meson

### Debugging from Vim

The default `build/` is configured with `buildtype=debug` (`-O0 -g`), and
`build/compile_commands.json` is generated for clangd/LSP.

From Vim (9.1+ with terminal support):

```vim
:packadd termdebug
:Termdebug build/src/ting
```

Or launch everything at once:

```sh
vim -S debug.vim
```

GDB reads `.gdbinit` in the project root, which points at `build/src/ting`.

### Formatting

`scripts/format.sh` runs `clang-format` (style in `.clang-format`) and then puts
two blank lines before every function definition. It needs `clang-format`, `git`
and `awk`; CI uses clang-format 22.1.8.

```sh
scripts/format.sh                # format every C file in the repository
scripts/format.sh --check        # change nothing; exit 1 if a file would change
scripts/format.sh src/main.c     # format only the given files
```

CI runs `scripts/format.sh --check` first on every push and pull request. If a
file is not formatted the run fails, names the files, and the build and tests
are skipped. To fix it, run `scripts/format.sh`, commit, and push again.

`scripts/format.c` is the same tool in C and takes the same arguments:

```sh
cc -o build/format scripts/format.c
build/format --check
```

### Static analysis and sanitizers

CI runs two more checks after the format check, and either one fails the run:

- Cppcheck scans `src` and `scripts` for bugs without running the code.
- The tests are built and run again with AddressSanitizer and UBSan, under gcc
  and clang, to catch memory errors and undefined behaviour at runtime.

To run them locally:

```sh
cppcheck --enable=warning,portability,performance --inline-suppr --error-exitcode=1 --quiet -I src src scripts

meson setup build-sanitize -Db_sanitize=address,undefined -Db_lundef=false
meson test -C build-sanitize --print-errorlogs
```

With gcc the sanitizer build needs the `libasan` and `libubsan` packages
(Fedora: `sudo dnf install libasan libubsan`). `CC=clang meson setup ...` works
without them.

### Dependencies  (may have to be a diff app)
- CLI tool that will list all the freqently dwelled on directories. ls -d
- CLI tool that will list all the freqently dwelled on directories, and major statistics. ls -ds

d = freqently dwelled directory
ds = freqently dwelled directory and duration I stayed in that directory

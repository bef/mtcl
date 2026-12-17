# mtcl: a modular Tcl 9.1 for small systems

mtcl is a fork of Tcl (the development branch, 9.1, upstream `main`) that aims at the smallest Tcl interpreter that still loads ordinary Tcl 9 extensions and packages. It is meant for embedded Linux (musl on ARM, MIPS and RISC-V) and also builds on x86_64 and arm64 Linux and on macOS.

Most of the interpreter stays as it is. What changes is that large or rarely used parts of the core can be left out, linked in, or built as a library that is loaded on first use, and that this is decided when Tcl is built. A script does not notice the difference: `regexp`, `clock format` or `oo::class` work as before, whether the code behind them is in `tclsh` or in a module loaded at that moment.

Upstream's README is kept as [README.upstream.md](README.upstream.md).

## Branches

| Branch | What it is |
|--------|------------|
| `main` | A plain mirror of upstream `main`. Nothing of ours goes here. |
| `mtcl` | The fork: upstream plus everything below. Upstream is merged in from time to time. |
| `mtcl-*` | Feature and fix branches, merged into `mtcl` when done. |

## How it differs from upstream

Every change to the core sits behind a preprocessor switch or a Makefile variable that is empty by default. Built with a plain `./configure && make`, `mtcl` gives the same Tcl as upstream, plus the bug fixes below. The build kit in [mtcl/](mtcl/) turns the switches on, one set of choices per profile.

**Modules.** Eleven parts of the core can be split off into modules. Each one is compiled from the unchanged upstream sources. With `-DTCL_MOD_<NAME>` the core keeps only the commands' entry points (in a small replacement file, `generic/tcl*Core.c`, or behind `#ifdef`s in the original file), and the rest goes into a package that is either linked into `tclsh` (static) or a shared library that is loaded the first time a script needs it:

| Module | Package | What it holds |
|--------|---------|---------------|
| `clock` | `tcl::clock` | the format and scan engine behind `clock format`, `scan` and `add` |
| `compile` | `tcl::compile` | the bytecode compilers of rarely used commands (`generic/tclCompLean.h`) |
| `encoding` | `tcl::encoding` | reading encoding files, the table and escape encodings (the core keeps utf-8, iso8859-1, utf-16/32 and ucs-2) |
| `exec` | `tcl::exec` | `exec`, `open "\|..."` and `tcl::process` (the core keeps `chan pipe` and `pid`) |
| `lseq` | `tcl::lseq` | `lseq` and arithmetic series values |
| `oo` | `tcl::oo` | TclOO |
| `refchan` | `tcl::refchan` | reflected channels and transforms (`chan create`, `chan push`) |
| `regexp` | `tcl::regexp` | the regex engine and the `Tcl_RegExp*` API behind `regexp`, `regsub` and the `-regexp` options |
| `socket` | `tcl::socket` | the `socket` command (the core keeps the TCP channel driver) |
| `unicode` | `tcl::unicode` | utf8proc: normalisation and the grapheme commands (the core keeps character classes and case mappings in a 23 kB table) |
| `zlib` | `tcl::zlib` | the `zlib` command and deflate (the core keeps inflate, which zipfs needs) |

A core module is tied to the core it was built with by a build ID (`::tcl::pkgconfig get buildid`). Installed copies go to `lib/tcl9.1/core-<build id>/`, so several builds can share one prefix, and a module from another build is refused rather than loaded.

**Parts that can be removed.** `-DTCL_NO_ASSEMBLER`, `TCL_NO_DISASSEMBLER`, `TCL_NO_OPTIMIZER`, `TCL_NO_ICU` and `TCL_NO_HISTORY` leave out `tcl::unsupported::assemble`, the disassembler, the bytecode optimiser, the ICU bridge and `history`.

**Package map.** With `-DTCL_PKGMAP` the core finds packages without the script machinery of `package unknown`, which costs about 300 kB of heap the first time it runs. Core and static modules are registered from C. Other packages are listed in map fragments, plain text files with one line per package (`<package> <version> load|source <file> [prefix]`):

    json 1.3.5 source tcllib-json/json.tcl
    hashes 1.0 load /usr/lib/hashes1.0/libhashes.so Hashes

The core reads the fragments in `pkgmap.d/` inside the attached zip and in one directory outside it (`::tcl::pkgconfig get pkgmapdir,install`, or the directories in `TCL_PKGMAP_PATH`). A package that no fragment names is still found through `pkgIndex.tcl` as before.

**Smaller library archive.** The Makefile variables `ZIP_EXCLUDE` (leave groups of files out of the zip attached to `tclsh`) and `ZIP_OVERLAY` (copy directories over it) trim the script library. `library/minimal/` holds a smaller `init.tcl` for such builds.

**Memory.** `-DTCL_THREAD_ALLOC_OBJS_ONLY` uses the system `malloc` for everything except the per-thread `Tcl_Obj` caches, in place of the threaded "zippy" allocator, which accounted for about a third of the heap of a small script. `-DTCL_REGEXP_CACHE_SIZE=<n>` sets how many compiled regular expressions each interpreter keeps.

**Bug fixes.** About 150 memory and security bugs fixed, most of them reachable from a safe interpreter: channel stacks and reflected channels, traces on deleted commands, TclOO, the regex engine, `binary`, `glob`, `zipfs` archive checks and more. Each fix comes with a test. Some of them may turn up upstream later.

## What goes on here

This repository holds the changes to Tcl itself and, under [mtcl/](mtcl/), the kit that builds it: profiles, the modules, the SDK for C modules and the scripts that build, test, install and run a profile. Changes come in on `mtcl-*` branches, which are merged once their tests pass. Planned or in progress:

- C versions of Tcl's script libraries, after `msgcat` and the package lookup above;
- slim C ports of tcllib packages, in the [tcllib fork](https://github.com/bef/tcllib) (`slim/`, branch `mtcl`);
- the cross targets (Bootlin musl toolchains under qemu-user) and measurements per target.

## Quickstart

You need bash 5.1 or later, a C compiler, make and Info-ZIP `zip`. Clone this fork and, beside it, the tcllib fork (only needed for tcllib packages and the slim C ports):

    git clone -b mtcl https://github.com/bef/mtcl tcl
    git clone -b mtcl https://github.com/bef/tcllib tcllib
    cd tcl/mtcl

A **drop-in Tcl for a normal Linux system** (profile `distro`): shared `libtcl`, the script library as plain files, every module a shared library.

    tools/build.sh -p distro
    tools/install.sh -p distro -d "$PWD/build-stage"    # without -d: into the configured prefix

An **embedded build** (profile `embedded-slim`): a single `tclsh` with the trimmed library attached as a zip, `msgcat` and `clock` linked in, the other modules shared beside it.

    tools/build.sh -p embedded-slim
    tools/run.sh -p embedded-slim script.tcl       # any Tcl script of yours
    tools/test.sh -p embedded-slim                # the Tcl test suite

Builds go to `build-<profile>-host/` in `mtcl/`, or below `MTCL_BUILD_ROOT` if you set it. With [just](https://github.com/casey/just) installed, `just build embedded-slim` does the same. `-t linux-musl-arm64` (and `-armv7`, `-mipsel`, `-riscv64`) cross-builds once the Bootlin toolchains are in `/opt/bootlin`; [mtcl/README.md](mtcl/README.md) has the details.

### Choosing modules

A profile is a short file in `mtcl/config/`. It starts from another profile and says how each module is built:

    # mtcl/config/my-device.conf
    base = embedded-slim
    modules += regexp:static oo:off socket:off

The modes are `static` (linked into `tclsh`), `shared` (a library beside it, loaded on first use), `off` (left out) and `script` (the upstream build, nothing split off). A later entry for the same module wins, so `+=` changes only the modules it names.

### Adding tcllib packages

The key `packages` takes tcllib packages by name, or a directory or file of your own, and puts each one into the zip or beside `tclsh`:

    base = embedded-slim
    pkgmap = yes
    packages = json uri cmdline:file      # zip is the default; :file puts it beside tclsh

That is the profile `embedded-tcllib`. The build adds what those packages require from tcllib, writes their map fragment, loads each one once to check it, and `tools/test.sh` runs tcllib's own tests against them. Where a slim C port exists in the tcllib fork, select it as a module and the build leaves the tcllib script version out:

    modules += hashes:static      # md5, sha1, sha256 and crc32 in C

### Your own modules and profiles

They don't have to live in this checkout. `MTCL_MODULE_PATH` and `MTCL_CONFIG_PATH` name directories (separated by `:`) that are searched before `mtcl/modules/` and `mtcl/config/`, and a profile there can start from a built-in one. A module is a directory with a `module.conf` and its C files; `mtcl/modules/hello/` is the template, and [mtcl/sdk/README.md](mtcl/sdk/README.md) explains the keys. From `tcl/mtcl`, a copy of it as the module `greet` and a profile that builds it:

    mkdir -p ../../own/modules ../../own/config
    cp -R modules/hello ../../own/modules/greet
    cd ../../own/modules/greet
    mv hello.c greet.c && mv tests/hello.test tests/greet.test
    sed -i -e s/hello/greet/g -e s/Hello/Greet/g module.conf greet.c tests/greet.test
    cd ../../../tcl/mtcl
    printf 'base = embedded-slim\nmodules += greet:shared\n' >../../own/config/my-dev.conf
    export MTCL_MODULE_PATH=$PWD/../../own/modules MTCL_CONFIG_PATH=$PWD/../../own/config
    tools/build.sh -p my-dev
    echo 'package require greet; puts [greet::greet]' >../../own/greet.tcl
    tools/run.sh -p my-dev ../../own/greet.tcl

(On macOS, `sed -i ''` instead of `sed -i`.) Built `shared`, a module gets a map fragment of its own, so the first `package require` loads it without a scan. Built `static`, it is registered with the core and costs nothing until it is required. Any stubs-enabled Tcl 9 extension also loads with `load` as usual.

## Licence

The same as Tcl's: see [license.terms](license.terms).

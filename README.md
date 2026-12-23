# mtcl: Tcl 9.1 for embedded systems

mtcl is a fork of [Tcl](https://www.tcl-lang.org/) 9.1 for devices with little flash and RAM. It is still ordinary Tcl: your scripts, packages and Tcl 9 extensions work, but you choose at build time which parts of the interpreter are built in, loaded on first use or left out.

The main target is embedded Linux with musl on ARM, MIPS and RISC-V. mtcl also builds on x86_64 and arm64 Linux and on macOS, and there is a drop-in build for normal Linux systems.

## What is different from Tcl

- **Smaller.** The device profile `embedded-slim` trims the script library and packs it into `tclsh`. It leaves out `http`, `tcltest`, Tcl's own time zone files, translated `clock` messages and the East Asian encodings; a profile of your own can put them back.
- **Modules.** Eleven parts of the core, among them TclOO, regular expressions, sockets and `clock`, can be linked in, loaded on first use or left out. Scripts need no `package require` for them.
- **Less memory.** Objects are cached per thread and everything else uses the system's `malloc`. Several script libraries have smaller versions, some of them in C, such as `msgcat`.
- **Fast package loading.** A package map tells Tcl where each package is. This avoids the usual search through all `pkgIndex.tcl` files, which takes time and memory. Packages that are not in the map are still found the old way.
- **Packages built in.** Name the [tcllib](https://github.com/bef/tcllib) packages you need and the build adds them with everything they require. Some, such as the hashes and `json`, also come as small C modules.
- **Bug fixes.** About 160 bugs are fixed, mostly crashes and memory errors, many of which even a safe interpreter could trigger. Each fix has a test.

Without the build kit, `./configure && make` builds the same Tcl as upstream, plus the bug fixes. Upstream's fixes for 9.1 are merged regularly, and [README.upstream.md](README.upstream.md) is their README.

## Quickstart

You need bash 5.1 or later, a C compiler, make and Info-ZIP `zip`. The second clone is only needed for tcllib packages.

    git clone -b mtcl https://github.com/bef/mtcl tcl
    git clone -b mtcl https://github.com/bef/tcllib tcllib
    cd tcl/mtcl

**For a device:** one `tclsh` with the script library inside, and the modules beside it.

    tools/build.sh -p embedded-slim
    tools/run.sh -p embedded-slim script.tcl       # any Tcl script of yours
    tools/test.sh -p embedded-slim                 # the Tcl test suite

This builds for your own machine. Add `-t linux-musl-arm64` (or `-armv7`, `-mipsel`, `-riscv64`) to cross-build; the [kit's README](mtcl/README.md#cross-toolchains) says how to get the toolchains.

**For a normal Linux system:** a drop-in Tcl with a shared `libtcl` and the library as plain files.

    tools/build.sh -p distro
    tools/install.sh -p distro -d "$PWD/build-stage"    # without -d: into the configured prefix

## Make your own profile

A profile is a short file that starts from another one and changes what you need. For example, `mtcl/config/my-device.conf`:

    base = embedded-slim
    modules += regexp:static oo:off hashes:static
    pkgmap = yes
    packages = json uri cmdline

Build it with `tools/build.sh -p my-device`. Each module has a mode: `static` links it into `tclsh`, `shared` loads it on first use, `off` leaves it out and `script` keeps what upstream has.

| Module | What it holds |
|---|---|
| `clock` | `clock format`, `clock scan` and `clock add` |
| `compile` | bytecode compilers of rarely used commands |
| `encoding` | encodings read from files (UTF-8, UTF-16, UTF-32 and ISO 8859-1 are always there) |
| `exec` | `exec`, pipes with `open` and `tcl::process` |
| `lseq` | `lseq` |
| `oo` | TclOO |
| `refchan` | channels and transforms written in Tcl (`chan create`, `chan push`) |
| `regexp` | `regexp`, `regsub` and the `-regexp` options |
| `socket` | `socket` |
| `unicode` | Unicode normalisation and grapheme commands |
| `zlib` | the `zlib` command |

## More documentation

- [mtcl/README.md](mtcl/README.md): all profiles, targets, settings and scripts of the build kit
- [mtcl/sdk/README.md](mtcl/sdk/README.md): how to write your own module in C

Development happens on the branch `mtcl`; `main` is a plain mirror of upstream. The licence is the same as Tcl's, see [license.terms](license.terms).

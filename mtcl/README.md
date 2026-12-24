# The mtcl build kit

This directory builds the fork one profile at a time: the profiles and targets (`config/`), the modules (`modules/`), the SDK for writing them (`sdk/`), and the scripts that build, test, install and run a profile (`tools/`). The fork's [README.md](../README.md) has the quickstart; this page describes the scripts, the settings and the profile keys.

The scripts need bash 5.1 or later, make and a C compiler; profiles with a zip need Info-ZIP `zip`. The `justfile` wraps the common ones (`just --list`): `build`, `test`, `test-all`, `install`, `test-installed`, `run`, `clean` and `distclean`.

## Settings

| Variable | Default | What it sets |
|----------|---------|--------------|
| `MTCL_BUILD_ROOT` | this directory | where `build-<profile>-<target>/` go |
| `MTCL_TCLLIB` | `../../tcllib` (a tcllib checkout beside the Tcl tree) | the tcllib fork, for the profile key `packages`, the modules in its `slim/` and the tests of tcllib packages; a profile that needs none of them builds without it |
| `MTCL_CONFIG_PATH` | empty | directories (`:`-separated) searched for `<profile>.conf` and `targets/<target>.conf` before `config/`. A profile's `base =` is looked up the same way; a base of the same name as the profile only in the directories after the profile's own, so your own `embedded-slim.conf` can start from the built-in one. |
| `MTCL_PACKAGE_PATH` | empty | extra roots for both C and Tcl packages, separated by `:` |
| `MTCL_MODULE_PATH` | empty | directories (`:`-separated) searched for `<name>/module.conf` before `modules/` and `<tcllib>/slim/` |
| `TOOLCHAIN_DIR` | `/opt/bootlin` | where the cross toolchains are (below) |

Tcl's `configure` and Makefile cannot build in a path that contains a space, so `build.sh` refuses a Tcl tree, a build directory or a selected module directory whose path has one.

## Package sources

A profile can select a tcllib checkout and additional source directories.

```ini
base = embedded-slim
tcllib = ../vendor/tcllib
package_path = ../extensions ../packages
modules += sensor:shared
packages += sensorutils logtools:file
```

Resolve these two path settings relative to the file declaring them, including
each inherited `package_path +=` line. Separate profile roots with spaces.
Environment paths resolve from the working directory. `MTCL_TCLLIB` overrides
`tcllib`. Existing paths written directly in `packages` remain relative to
the kit directory.

Search `MTCL_MODULE_PATH` (C only), then `MTCL_PACKAGE_PATH`, then
`package_path`, in order. The first root with a match wins.

* For C, put `sensor/module.conf` and its sources under a root, following
  [the SDK](sdk/README.md). Select `static` or `shared` in `modules`.
  Fallback locations are the kit's `modules/` and then `<tcllib>/slim/`.
* For Tcl, put a directory with `pkgIndex.tcl` or a `name-version.tm` file
  directly under a root. Use trusted trees since the build evaluates their
  indexes. Select the package by its registered name in `packages`. Within
  one root the highest version wins. The whole directory is staged, as for
  an explicit path. List external dependencies explicitly. Names absent
  from all roots fall back to tcllib packages and then tcllib module names.

For a package with both implementations, choose one. Explicitly selecting
the same package in C and Tcl fails the build. A C module can still satisfy
a dependency of a tcllib package.

## Your own modules and profiles

They don't have to live in this checkout. `MTCL_MODULE_PATH` and `MTCL_CONFIG_PATH` name directories (separated by `:`) that are searched before `modules/` and `config/`, and a profile there can start from a built-in one. A module is a directory with a `module.conf` and its C files; `modules/hello/` is the template, and [sdk/README.md](sdk/README.md) explains the keys. From this directory, a copy of it as the module `greet` and a profile that builds it:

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

## Scripts

| File | What it does | How to run |
|------|--------------|------------|
| `build.sh` | Out-of-tree build of Tcl for one profile (`config/<profile>.conf`) and target (`config/targets/<target>.conf`) into `build-<profile>-<target>/`. Reconfigures (after `make distclean`) automatically when the settings changed. Logs: `configure.log`, `make.log` in the build directory; `make.log` keeps the output of every make since the last configure (so it holds the command of each object even after a make with nothing to do). With the profile key `packages` it stages the Tcl packages after the first make (`lib/packages.sh`, `lib/packages.tcl`): `zip` ones into the zip overlay `packages-vfs/` (a second make packs the zip again when it changed), `file` ones into `pkgs/`, each with its fragment `pkgmap.d/packages.map` (checked with `pkgmap-check.sh`), lists them in `packages.list`, prints the packages it added or left to a module, and stops if a named or required one fails to `package require` in the new `tclsh` or loads from somewhere other than the zip or `pkgs/` (`packages-check.tcl`). | `tools/build.sh [-p profile] [-t target] [-j jobs] [-r]` (defaults: `baseline`, `host`) |
| `test.sh` | Brings the build up to date with `build.sh` (so `make test` doesn't rebuild changed library files with the Makefile's defaults), runs the Tcl test suite (`make test`, with `TCL_CORE_MODULE_DIR` set to `pkgs/` of the build for the shared core modules and `TCL_PKGMAP_PATH` to `pkgs/pkgmap.d` for the fragments of the other shared modules), then the own tests of its static and shared modules (`test-<module>.log`), then the test files of the tcllib modules staged by the key `packages` (`tcllib/modules/<module>/*.test`, through a generated wrapper each in `packages-tests/` and `lib/tcllib-harness.tcl`; `test-packages.log`, summary line `packages:`, a test file whose package fails to load or that ends with an error counts as a failure); cross targets run under qemu-user (needs `qemu-user-binfmt`). Writes `test.log` and prints the `Total/Passed/Skipped/Failed` line. Skips the tests of the parts the profile strips (`config/strip-tests.conf`) and of the library groups it leaves out of the zip (`config/zip-groups.conf`); and the tests of its modules' `skip_tests` (tests that check a part is built in) unless the module is `script`; passes the `off_testflags` of its `off` modules (`exec`: `-singleproc 1`) to both runs; when `tcltest` itself is left out, links the source tree's copy into `pkgs/` of the build. Leaves out the slow tests in `config/slow-tests.conf` unless run with `-a` (a full run, before merging a branch). With `-i` it tests the installed tree instead (after `install.sh`): the suite and the module tests with `<prefix>/bin/tclsh9.1`, run in `build-*/installtest/` with `TCL_LIBRARY`, `TCLLIBPATH`, `TCL_CORE_MODULE_DIR` and `TCL_PKGMAP_PATH` unset and the same skips; logs `test-installed.log` and `test-installed-<module>.log`. | `tools/test.sh [-p profile] [-t target] [-a] [-q] [-i] [-- tcltest flags...]` |
| `install.sh` | Installs a build (after `build.sh`) into its configured prefix or under `-d destdir`. A profile without zipfs (`distro`, `distro-test`) like Tcl's `make install`; a zipfs profile (`embedded*`, `pkgmap-test`) without make: only `<prefix>/bin/tclsh` with its attached zip and the shared modules. The core modules go to `<prefix>/lib/tcl9.1/core-<build id>/<name>/<name>.so`, where the core with that build ID registers them in C (no `pkgIndex.tcl`); without zipfs a shared pure-stubs module replaces the library's `.tm` of its package (`msgcat`) by a loader for the `.so` beside it, or else (and always with zipfs) goes to `lib/<package><version>/` with its `pkgIndex.tcl`. With the package map (`pkgmap = yes`) each shared module that is not a core module also gets a fragment `<name>.map` naming its library by absolute path (without the destdir) in `[::tcl::pkgconfig get pkgmapdir,install]`; a fragment it wrote earlier (first line ends in `installed by tools/install.sh.`) for a module that is now static, off or core is removed. `.so` stands for the target's `[info sharedlibextension]` (`.dylib` on macOS). The `file` packages of the key `packages` go to `<libdir>/<staged dir>/` (`lib/tcllib-cmdline/`; an earlier copy is replaced only if this script installed it, i.e. it has the `.package` marker), with `pkgmap = yes` with a fragment `packages.map` of absolute paths in the same directory as the module fragments (removed again when there are none); `zip` packages need nothing. Log of `make install`: `install.log` in the build directory. Prints the prefix and the build ID. | `tools/install.sh -p profile [-t target] [-d destdir] [-j jobs]` |
| `threadtest.sh` | Builds and tests the Thread extension (TEA) against an installed tree (`install.sh`, host only): downloads the pinned release (3.0.7, SHA-256 checked) into `build-*/threadtest/dl/`, configures it with the installed `tclConfig.sh`, runs `make`, `make test` (0 failed required) and `make install` into `threadtest/inst/`, then `package require thread` in the installed `tclsh9.1`. Needs `curl`. Logs in `build-*/threadtest/`. | `tools/threadtest.sh [-p profile] [-t host] [-j jobs]` (default profile `distro-test`) |
| `run.sh` | Runs the build's `tclsh` (through qemu-user on cross targets), with `TCL_LIBRARY` unset, `pkgs/` on `TCLLIBPATH` and in `TCL_CORE_MODULE_DIR` (empty without `pkgs/`) and `pkgs/pkgmap.d` in `TCL_PKGMAP_PATH` (shared modules, `module_env` in `lib/modules.sh`) and, for a shared `libtcl`, the build directory on `LD_LIBRARY_PATH`. | `tools/run.sh -p profile [-t target] [script args...]` |
| `loadtest.sh` | Builds `exttest/exttest.c` with the target's compiler as a stubs extension and as one that calls the `Tcl_*` symbols directly, then loads both into the build's `tclsh`. Shows whether a profile's export list keeps binary compatibility. Also loads `exttest/ootest.c` (uses TclOO through `Tcl_OOInitStubs`, which sets up the tcl::oo module on first use) into a normal and a safe interpreter, and `exttest/socktest.c`, which calls `Tcl_OpenTcpClient` without an interpreter: before anything has loaded `tcl::socket` it must fail with `errno` set, afterwards connect; and `exttest/enctest.c`, which calls `Tcl_GetEncoding` without an interpreter for `cp1251`: with the module `encoding` it finds it only once `[encoding convertto cp1252]` has loaded `tcl::encoding` (`NULL, found`). Output in `build-<profile>-<target>/exttest/`. With `-i` (after `install.sh`), the same with the compiler and flags of the installed `tclConfig.sh` (`TCL_CC`, `TCL_INCLUDE_SPEC`, `TCL_STUB_LIB_SPEC`), plus an extension linked with `TCL_LIB_SPEC` (no stubs), loaded into the installed `tclsh9.1`; output in `exttest-installed/`. | `tools/loadtest.sh [-p profile] [-t target] [-i]` |
| `pintest.sh` | Checks that core modules are pinned to their core (build ID): a copy of `refchan.so` with another build ID is refused by `load` with the `TCL PACKAGE BUILDID` error (A1), the build's own loads (A2), a shared pure-stubs module (`msgcat`) loads from any directory (A3). With an installed tree (`install.sh`), in its `tclsh9.1` and with the A1 copy on `TCLLIBPATH` as a stray `tcl::refchan`: the core's first use loads the module from `core-<id>/` even after `[package unknown]` registered the stray copy (C1), the stray copy never provides the package (C2), a `pkgIndex.tcl` in an old `core-<otherid>/` does not replace the core's entry (C3, only for an install inside the build directory), and a safe interpreter's first use loads from `core-<id>/` (C4). Needs `refchan:shared`; scratch files in `build-*/pintest/`. Exit status 1 if a case fails. | `tools/pintest.sh -p profile [-t target]` |
| `mklibindex.sh` | Generates `../generic/tclLibIndex.h`, the library's autoload index as a C table (`init = minimal`, `TCL_LIB_AUTOINDEX`), from `../library/tclIndex`; every entry line must be `set auto_index(<name>) [list ::tcl::Pkg::source [file join $dir <file>]]`. `-o <file>` gives single entries another file (lines `<command> <file>`; `config/libindex.override` has `tcl_findLibrary findlib.tcl`, so finding a library does not source `auto.tcl`; the files it names are in `../library/minimal`, the override itself stays out of the zip); with `-c` it also checks that `proc tcl_findLibrary` in `findlib.tcl` equals the one in `auto.tcl`. `-c` only checks that the header matches (exit 1 if not); `build.sh` runs that for `init = minimal`. Run it after changing `tclIndex` or the override. | `tools/mklibindex.sh [-c] [-o config/libindex.override] ../library/tclIndex ../generic/tclLibIndex.h` (from `tcl/mtcl`) |
| `pkgmap-check.sh` | Validates package map fragments (`*.map`, see the key `pkgmap`) with the rules of the core's reader (`tclPkgMap.c`), using the build's `tclsh` through `run.sh` and `lib/pkgmap-check.tcl`: list syntax, 4 or 5 words, `load`/`source` (`source` takes exactly 4), a valid version, strict UTF-8 (an invalid byte is reported at its line), BOM and CRLF accepted, and a line naming a core module of the build (the reader skips it silently). Beyond the reader: the named file must exist (relative to the fragment's directory unless absolute) and a `load` file must end in `[info sharedlibextension]`. Prints `file:line: reason` on stderr, exit 1 if a line is bad. `build.sh` runs it on the `*.map` files of `pkgmap_files` and on the fragments it writes for shared modules (`pkgs/pkgmap.d/`) after the build and stops on a bad fragment. `-T` runs the fixtures in `tests/pkgmap-check/` against `expected.txt` (needs `-p embedded-slim`, since `tcl::regexp` must be a core module). | `tools/pkgmap-check.sh [-p profile] [-t target] file...`, `tools/pkgmap-check.sh -p embedded-slim -T` |
| `lib/packages.tcl` | The helper behind the profile key `packages`, run by the build's `tclsh`: indexes tcllib's `pkgIndex.tcl` files, resolves the entries (external package, tcllib package, tcllib module or path), adds the tcllib packages the staged files `package require` (leaving out those a module of the profile provides and those set `off`), stages tcllib modules by tcllib's installer rules as `tcllib-<module>/`, path packages as their directory (a `.tm` with a generated `pkgIndex.tcl`), and writes `pkgmap.d/packages.map` for the single-`source` packages sourced as utf-8. Refuses a path package whose directory name is taken (a shared module, `pkgmap.d`, a directory of the Tcl library in the zip, or anything in the out directory it did not stage), comments out the index entries of packages a module provides, and stages in `-tmp` (the build passes `build-*/packages-tmp`). Prints `package` (named or required: load-checked), `unchecked` (the other packages of a staged module), `added`, `provided`, `off` and `unmapped` lines. | called by `build.sh` |
| `lib/tcllib-harness.tcl` | Runs one of tcllib's test files against the packages a profile staged (key `packages`): tcllib's `useLocal`, `useLocalKeep`, `use` and `useKeep` `package require` a staged package instead of sourcing the file from the source tree, fail the file if the copy loaded is not in the zip or `pkgs/`, and set its `ifneeded` script again after the tests' `package forget`; other packages load from the source tree; `useTcllibC` returns 0. Generalised from `tcllib/slim/hashes/tests/harness.tcl`. | sourced by the wrappers `test.sh` writes |
| `packages-test.sh` | Runs the fixtures of `lib/packages.tcl` in `tests/packages/cases/` (each with `args`, `expected.txt` and optionally `pre/`, against the fake tcllib tree in `tests/packages/tcllib/`), prints `ok <case>` or a diff, exit 1 on a failure. Output goes to `build-<profile>-<target>/packages-test/`. | `tools/packages-test.sh [-p embedded-slim] [-t host]` |
| `pkgmap-smoke.sh` | Smoke test of the package map in an installed tree: installs a zipfs profile with `pkgmap = yes`, `msgcat:shared` and the test fragment `tests/pkgmap/00-test.map` in `pkgmap_files` (profile `pkgmap-test`) with `install.sh`, then runs the installed `tclsh` with `TCL_LIBRARY`, `TCLLIBPATH`, `TCL_CORE_MODULE_DIR` and `TCL_PKGMAP_PATH` unset (`lib/pkgmap-smoke.tcl`): `regexp` loads `tcl::regexp` from `core-<build id>/` (core-module), `package require msgcat` loads `msgcat.so` through the installed fragment (map-load), the zip's test package is sourced from the zip (zip-source), all three without `[package unknown]`; a fragment dropped into `pkgmapdir,install` with `msgcat 9.0 source <stub>` wins (outside-override); with the outside fragments moved away, the scan finds `msgcat` through its `pkgIndex.tcl` (fallback-scan). Prints `ok <check>` or `FAIL <check>: <reason>`, exit 1 if one fails; restores the fragments. Refuses (before installing) a profile whose prefix is not below its build directory. Scratch files in `build-*/pkgmap-smoke/`. | `tools/pkgmap-smoke.sh [-p pkgmap-test] [-t target]` |
| `install-tm-test.sh` | Checks that `install.sh` puts the stub files over the module files (`.tm`) that Tcl's `make install` wrote, with the version the source file provides, also when older module files are left in a reused prefix: stages an install of a profile without zipfs with `platform:shared` (default `distro-test`) below `build-*/install-tm-test/`, adds `platform-1.0.0.tm` and `platform/shell-1.0.0.tm`, installs again and checks the stub in `platform/shell-<version>.tm` (shell-stub), the stale files untouched (stale-untouched) and the kept `platform/platform.tcl` (keep). Prints `ok <check>` or `FAIL <check>: <reason>`, exit 1 if one fails. | `tools/install-tm-test.sh [-p distro-test] [-t target]` |
| `tests/pkgmap/` | The test fragment `00-test.map` and its script package `pkgmaptest.tcl`, packed into the zip of `pkgmap-test` (`pkgmap_files`); used by `pkgmap-smoke.sh` and `../tests/pkgMap.test` (`pkgmap-6.1`). | via `pkgmap_files` |
| `mktest.sh` | Checks the dependency handling of `sdk/module.mk` on a two-file module built against a build's stub library: up to date after a build (M1), rebuilt after an included header changes (M2), a source renamed in `SOURCES` still builds (M3). Scratch files in `build-<profile>-<target>/mktest/`. | `tools/mktest.sh [-p profile] [-t target]` |
| `exttest/exttest.c` | Minimal extension used by `loadtest.sh`. | via `loadtest.sh` |
| `exttest/ootest.c` | Stubs-only extension that uses TclOO (`Tcl_OOInitStubs`); used by `loadtest.sh`. | via `loadtest.sh` |
| `exttest/socktest.c` | Stubs-only extension with `socktest port`, which calls `Tcl_OpenTcpClient(NULL, ...)` and returns `connected` or `NULL <errno name>`; used by `loadtest.sh`. | via `loadtest.sh` |
| `exttest/enctest.c` | Stubs-only extension with `enctest name`, which calls `Tcl_GetEncoding(NULL, name)` and returns `found` or `NULL`; used by `loadtest.sh`. | via `loadtest.sh` |
| `regexp-off-smoke.sh` | Smoke test for a build with the module `regexp` off, where the test suite can't run (tcltest needs regular expressions): runs 16 checks in the build's `tclsh` (startup, `msgcat`, `clock`, a `.tm` package found through `tm.tcl`, a safe interpreter, patterns compiled to glob patterns) and checks that `regexp`, `regsub` and the `-regexp` options fail with the `package require` error. Exit status 1 if a check fails. | `tools/regexp-off-smoke.sh -p profile [-t target]` |
| `lib/conf.sh` | Shared by the scripts: reads profiles (with `base =` and `+=`) and targets, finds the toolchain, sets up qemu for running target binaries. | sourced |
| `lib/modules.sh` | Shared by `build.sh`, `test.sh`, `install.sh` and the tools that run a build's `tclsh`: the module generator. Reads the profile key `modules` and `modules/<name>/module.conf`; for static modules writes `build-*/modules/` (`modules.mk` for the Tcl Makefile, also for the `core_make` lines of modules that are not `script`, and `tclModules.c`, which registers each module's package with the core, `TclRegisterStaticPackage`), builds shared ones into `build-*/pkgs/` with `sdk/module.mk` (with `pkgmap = yes` plus a map fragment `pkgs/pkgmap.d/<name>.map` for each one that is not a core module, the library named relative to it), and adds the `core_cflags` of modules built from core sources (such as `clock`) to the core build; writes `build-*/tclCoreModules.h`, the table of the core modules that are static or shared (the core registers the shared ones, `TCL_HAVE_CORE_MODULES`). `module_env` gives the environment for running a build tree's `tclsh` (`TCLLIBPATH` and `TCL_CORE_MODULE_DIR` set to `pkgs/` when it exists, otherwise `TCL_CORE_MODULE_DIR` empty, which the core treats as unset, so that the caller's value is not passed through; `TCL_PKGMAP_PATH` always set to `pkgs/pkgmap.d`, so that a build tree never reads an installed tree's fragments). See `sdk/README.md`. | sourced |
| `lib/buildid.sh` | Shared by `build.sh`: the build ID, the first 16 hex digits of a SHA-256 over the contents of every source and header the objects of `libtcl` and `tclsh` were compiled from (the `.d` files that `-MD` writes; `make tclLibObjs` plus `tclAppInit.o`; not `tclBuildId.h` itself, not module objects), the configuration stamp, and the compiler's target triple and version. `build.sh` writes it to `build-*/tclBuildId.h` (a placeholder before the first `make`) and, when it changed, removes the objects that include the header and runs `make` again. The core reports it as `::tcl::pkgconfig get buildid` and as interpreter AssocData `tcl::buildid`; a change to a file only a module compiles keeps it. | sourced |
| `gen-unidata.sh` | Regenerates `../generic/tclUniData.c`, the compact Unicode table (categories and simple case mappings) that the core uses when utf8proc is the module `unicode`, from the bundled utf8proc with the generator `../tools/uniData.c`, which checks every code point against utf8proc first. Run it when utf8proc changes; `-c` only checks that the file is up to date. Needs the host `cc`. | `tools/gen-unidata.sh [-c]` |
| `lib/paths.sh` | Sourced first by every script: the locations of the kit (`mtcl/`), the Tcl tree (`..`), the build root (`MTCL_BUILD_ROOT`) and tcllib (`MTCL_TCLLIB`), the search paths for profiles (`MTCL_CONFIG_PATH`) and modules (`MTCL_MODULE_PATH`), and `need_tcllib`, which stops with a message naming `MTCL_TCLLIB` when a tcllib package or test needs a tcllib checkout that isn't there. | sourced |
| `paths-test.sh` | Checks the lookup of profiles and modules without building: a profile and a module from outside directories, a user profile that shadows a built-in one and starts from it, two such profiles in two directories, the same with a space in the path, no tcllib, a tcllib without `slim/`, and `build.sh` refusing a build directory or a module directory whose path has a space. Fixtures in `tests/paths/`. | `tools/paths-test.sh` |
| `buildid-test.sh` | Checks that the build ID does not depend on where the Tcl tree is checked out or the build goes: builds a profile here and in a second checkout of the same commit under another name (a git worktree, with this kit copied over it) with another build root, and compares the IDs. Scratch files in `<build root>/build-buildid-test/`. | `tools/buildid-test.sh [profile]` (default `embedded-slim`) |
| `public-check.sh` | Checks that the kit, and the lines this branch adds to the rest of the Tcl tree (against `upstream/main`), don't point to material outside this repository: notes, plans, measurement tools that are not part of the kit, local paths. With `-r <range>` it checks every commit of the range instead (the kit in its tree, the lines it adds elsewhere, its message), since a pushed commit is as public as the branch. Prints `file:line: text` for each hit. | `tools/public-check.sh [path...]`, `tools/public-check.sh -r mtcl..HEAD` |
| `fresh-check.sh` | Runs the quickstart of the fork's `README.md` and the example of "Your own modules and profiles" above in fresh clones of this fork and the tcllib fork: builds `distro` and `embedded-slim` and runs the test suite, builds `embedded-hashes` and `embedded-tcllib`, builds a copy of the `hello` module and a profile from directories outside the clones, then without the tcllib clone checks that `distro` and `embedded-slim` still build and `embedded-tcllib` stops with a message naming `MTCL_TCLLIB`. Prints `ok <step>` or `FAIL <step>`. | `tools/fresh-check.sh <tcl-repo> <tcllib-repo> <dir>` |

## Profiles and targets

Profiles live in `config/<profile>.conf`; the keys are described in `config/baseline.conf`. The parts that the keys `strip` and `zip_exclude` name are listed, with the tests they remove, in `config/strip-tests.conf` and `config/zip-groups.conf`; the zip exclusion itself is done by `../unix/zipExclude.sh`, called from the Tcl Makefile (`ZIP_EXCLUDE`). The key `init = minimal` packs `../library/minimal` (a smaller `init.tcl`, `initlazy.tcl` and `autoload.tcl`, and `tm.tcl` without comments) over the library in the zip, through the Tcl Makefile's `ZIP_OVERLAY`; a folder of the overlay is merged into a library folder of the same name. With it the core gets the library's autoload index as a table (`-DTCL_LIB_AUTOINDEX`, `../generic/tclLibIndex.c`, the command `::tcl::LibAutoIndex`): the minimal `init.tcl` looks the library's commands up there, name by name, instead of reading the library's `tclIndex` (only while the library is in zipfs and the interpreter is not safe). The table `../generic/tclLibIndex.h` is generated from `../library/tclIndex` by `tools/mklibindex.sh`; `build.sh` stops when it no longer matches, and when an overlay brings a `tclIndex` of its own. The key `slim_library` (set in `baseline.conf` to `opt`, so every profile has it) names entries under `../library/slim/`, each a directory or file that mirrors `library/<name>` (`../library/slim/opt/optparse.tcl`: a slim `opt` with upstream's API and behaviour); `build.sh` stops when a name has no entry there or one of its files replaces no file of the library. In a zip build its files go into the zip over the library's, through the stub overlay `build-<profile>-<target>/stubs-vfs` (a `zip_exclude` group still drops them; a module's stub file of the same path stops the build); `library/slim` itself, like `library/minimal`, stays out of the zip. Without zipfs `install.sh` installs them over the installed copies (`<scriptdir>/<path>`, or else the one installed file with the content of `library/<path>`: `opt/optparse.tcl` is installed as `opt0.4/optparse.tcl`). `test.sh` exports the key as `MTCL_SLIM_LIBRARY` for zip builds and `-i`, where the library under test carries the files (`../tests/optSlim.test`). `slim_library =` in a profile keeps upstream's files. The key `zip_format` sets the Makefile's `ZIP_PROG_OPTIONS`: `compact` (`-rqXD`, no extra attributes or directory entries; all `embedded*` profiles) or `stored` (`-rq0XD`, for squashfs root file systems; profile `embedded-squashfs`); both need Info-ZIP `zip`, and `build.sh` stops if configure fell back to minizip. Targets live in `config/targets/<target>.conf`; the keys are described in `config/targets/host.conf`. The target key `relr = yes` (on `host`, `linux-musl-x86_64` and `linux-musl-arm64`) links every PIE with packed relative relocations (`-Wl,-z,pack-relative-relocs`, DT_RELR: about 100 kB less on x86_64); `build.sh` leaves it out for `-no-pie` and `-static` links and on macOS. It needs musl 1.2.4 or later on the device. ARMv7, MIPS and RISC-V keep it off: GNU ld (2.45.1 in the Bootlin toolchains) cannot pack relative relocations there. Profiles with `--disable-zipfs` in `configure` (`distro`) have the library as a plain directory: `build.sh` refuses `zip_exclude`, `zip_format`, `pkgmap_files` and `init = minimal` there. The key `pkgmap = yes` (all `embedded*` profiles) compiles the package map into the core (`-DTCL_PKGMAP`, `../generic/tclPkgMap.c`): at startup, before `init.tcl`, the core reads the map fragments (`*.map`) in the zip's `<library>/pkgmap.d` and in the directories of `TCL_PKGMAP_PATH` (`:`-separated) or else the build's outside directory (`pkgmap_dir`, default `<scriptdir,install>/pkgmap.d`; `::tcl::pkgconfig get pkgmapdir,install`). `pkgmap_files` packs files (fragments and the files they name) into the zip's `pkgmap.d` through the overlay `build-<profile>-<target>/pkgmap-vfs`; a changed file rebuilds the zip. The build also writes a fragment for each shared module that is not a core module into `pkgs/pkgmap.d/` (read in the build tree through `TCL_PKGMAP_PATH`), and `install.sh` installs one with the absolute path into the outside directory. The test profile `pkgmap-test` (`embedded-slim` with `msgcat:shared` and a test fragment in the zip, installed into `build-pkgmap-test-<target>/prefix`) is for `pkgmap-smoke.sh`; `fs-static` has the package map too, for the tests that need the Safe Base. Static modules work with or without the zip (test profile `fs-static`), but need a static `libtcl` (`--disable-shared`): `build.sh` refuses them otherwise. `@BUILDDIR@` in `configure` becomes the build directory (`distro-test` installs into `build-distro-test-<target>/prefix`). With a shared `libtcl` (`distro`), `run.sh`, `loadtest.sh` and `pintest.sh` run the build's `tclsh` with `LD_LIBRARY_PATH` set to the build directory, since its rpath points to the install prefix.

Each profile names the one it builds on (`base =`) and explains itself in its header comment. The built-in ones:

| Profile | Based on | What it is for |
|---------|----------|----------------|
| `baseline` | | Stock Tcl, static `libtcl`, size-optimised: the reference for measurements. |
| `gc`, `lto` | `baseline` | One size technique each: per-function sections with `--gc-sections`, or link-time optimisation. |
| `lean` | `baseline` | Every size flag that needs no code change: LTO, `--gc-sections`, no unwind tables. |
| `lean-nopie`, `lean-noexport` | `lean` | What PIE and exporting the public API from `tclsh` cost. |
| `static`, `lean-static` | `baseline`, `lean` | Fully static, libc included; such a `tclsh` cannot load extensions. |
| `embedded` | `lean` | The default for devices: dynamically linked, an export list with only the public C API (extensions without stubs still load). |
| `embedded-nopie` | `embedded` | Position-dependent: no PIE relocations on disk or in RAM, but no ASLR. |
| `embedded-strip` | `embedded` | Without the parts no device needs: bytecode assembler and disassembler, peephole optimizer, ICU loader, history recording. |
| `embedded-zip` | `embedded-strip` | A trimmed library zip: no http, cookiejar, platform, tcltest, own time zone files, localised clock messages. |
| `embedded-init` | `embedded-zip` | The minimal `init.tcl`: same behaviour, more loaded on first use. |
| `embedded-squashfs` | `embedded-init` | The library zip stored uncompressed, for a root file system that compresses (squashfs). |
| `embedded-slim` | `embedded-init` | The modules of the SDK: msgcat in C, clock's format/scan engine on demand, zlib, regexp, oo, socket, exec and others shared. The reference profile for devices and for the test suite. |
| `embedded-nothreads` | `embedded-slim` | Without threads: less heap at startup and faster, but no thread package. |
| `embedded-slimlib`, `embedded-slimlib-shared` | `embedded-slim` | The slim tcllib modules in C, linked in or as loadable libraries. |
| `embedded-hashes`, `embedded-hashes-shared` | `embedded-slim` | Example with a single slim tcllib module (the hashes). |
| `embedded-tcllib` | `embedded-slim` | Example of the key `packages`: tcllib packages in Tcl put into the zip. |
| `distro` | `baseline` | A drop-in Tcl 9.1 for an ordinary Linux system, installed like stock Tcl: shared `libtcl`, the library as plain files, every module shared. |
| `distro-test` | `distro` | `distro` installed inside its own build directory, for `tools/test.sh -i`. |
| `memdebug`, `memdebug-hashes`, `memdebug-slimlib` | `embedded-slim` | Measurement builds (`TCL_MEM_DEBUG`, no threads) for exact heap numbers from `memory info`; not for devices. |
| `fs-static` | `lean` | Test profile: static modules with the library as a plain directory, without the zip. |
| `pkgmap-test` | `embedded-slim` | Test profile for the package map in an installed tree (`tools/pkgmap-smoke.sh`). |

| Target | Toolchain | Runs on the build host |
|--------|-----------|------------------------|
| `host` | system compiler and libc (gcc/glibc on Linux, clang/libSystem on macOS) | natively |
| `linux-musl-x86_64` | `musl-gcc` (Debian `musl-tools`) | natively |
| `linux-musl-arm64`, `-armv7`, `-mipsel`, `-riscv64` | Bootlin musl toolchains, `stable-2026.08-1` | through qemu-user |
| `linux-uclibc-x86_64` | Bootlin uClibc-ng toolchain `x86-64--uclibc--stable-2026.08-1`, for comparing the libc with musl | natively, static profiles only (no uClibc-ng dynamic linker on the build host) |

The target, not the profile, decides the libc. With `-t host` every profile except `static` and `lean-static` links `tclsh` and the shared modules dynamically against the build machine's own libc, for example `tools/build.sh -p embedded-slim -t host` (glibc on Linux, libSystem on macOS); `embedded-slim` passes the test suite and `loadtest.sh` there. The profiles `embedded-slimlib` (slim tcllib modules `hashes` and `json` linked in), `embedded-slimlib-shared` (the same as loadable libraries) and `memdebug-slimlib` (for heap measurements only) collect the slim tcllib modules; later modules get appended to them. `embedded-hashes` and `embedded-hashes-shared` are the single-module examples.

## Switches in the core

The kit sets these; a plain `./configure && make` leaves them all off. Use them directly if you build Tcl without the kit.

| Switch | What it does |
|--------|--------------|
| `-DTCL_MOD_<NAME>` | Splits a part of the core off into the module `<name>`, package `tcl::<name>`. The core keeps the commands' entry points and loads the module when one is used. |
| `-DTCL_NO_ASSEMBLER`, `TCL_NO_DISASSEMBLER`, `TCL_NO_OPTIMIZER`, `TCL_NO_ICU`, `TCL_NO_HISTORY` | Leaves out `tcl::unsupported::assemble`, the disassembler, the bytecode optimiser, the ICU bridge or `history` (profile key `strip`). |
| `-DTCL_PKGMAP` | Reads the package map (below). |
| `-DTCL_THREAD_ALLOC_OBJS_ONLY` | Uses the system `malloc` for everything except the per-thread `Tcl_Obj` caches, in place of Tcl's threaded allocator, which took about a third of the heap of a small script. |
| `-DTCL_REGEXP_CACHE_SIZE=<n>` | Sets how many compiled regular expressions each interpreter keeps. |
| `-DTCL_SMALL_BLOCK_CACHE=<n>` | With `-DTCL_THREAD_ALLOC_OBJS_ONLY`, on musl only: keeps up to `<n>` freed blocks of each small size (up to 124 bytes) per thread, because musl's `malloc` is slow. |
| `-DTCL_REGEXP_SUBDFAS=<n>` | Takes the work areas of the first `<n>` sub-expressions of a regular expression match from memory each thread keeps, instead of allocating them for every match. |
| `-DTCL_LAZY_ENSEMBLE_MAPS` | Builds the table of subcommands of a core ensemble (`string`, `file`, `info`, ...) when it is first used, instead of all of them in every interpreter. |
| `ZIP_EXCLUDE`, `ZIP_OVERLAY` (make variables) | Leaves groups of files out of the zip attached to `tclsh`, or copies directories over it. |

A core module only works with the core it was built with. Both carry a build ID (`::tcl::pkgconfig get buildid`), modules are installed in `lib/tcl9.1/core-<build id>/`, and a module from another build is refused. So several builds can share one prefix.

## Package map

With `pkgmap = yes`, Tcl finds packages through map fragments instead of the scripts behind `package unknown`. A fragment is a text file with one line per package, `<package> <version> load|source <file> [prefix]`:

    json 1.3.5 source tcllib-json/json.tcl
    hashes 1.0 load /usr/lib/hashes1.0/libhashes.so Hashes

The core reads the fragments in `pkgmap.d/` inside the attached zip and in one directory outside it (`::tcl::pkgconfig get pkgmapdir,install`, or the directories in `TCL_PKGMAP_PATH`). Core and static modules need no fragment. A package that no fragment names is still found through `pkgIndex.tcl`.

A child of the Safe Base (`::safe::interpCreate`) uses its parent's map when it requires a package whose file is in a directory of its access path. The entry holds the token of that directory, not the real path, and loads through the child's `source` or `load` alias like any other. This also finds a package whose directory has no `pkgIndex.tcl` or isn't in the child's `auto_path`. `package names` and `package versions` in the child list a mapped package only once it has been required.

## Cross toolchains

The cross targets use the prebuilt gcc + musl toolchains from [toolchains.bootlin.com](https://toolchains.bootlin.com/), unpacked under `$TOOLCHAIN_DIR` (default `/opt/bootlin`), one directory per toolchain, named as the tarball:

```sh
sudo mkdir -p /opt/bootlin
cd "$(mktemp -d)"
for a in aarch64 armv7-eabihf mips32el riscv64-lp64d; do
	t=$a--musl--stable-2026.08-1
	curl -fLO "https://toolchains.bootlin.com/downloads/releases/toolchains/$a/tarballs/$t.tar.xz"
	curl -fLO "https://toolchains.bootlin.com/downloads/releases/toolchains/$a/tarballs/$t.sha256"
	sha256sum -c "$t.sha256" && sudo tar -C /opt/bootlin -xJf "$t.tar.xz"
done
sudo apt install qemu-user-binfmt
```

Each tarball is about 90 MB.

Running and testing cross builds needs `qemu-user` and, for the test suite, `qemu-user-binfmt` (Debian), so that child processes started by the tests run under qemu too. `QEMU_LD_PREFIX` is set to the toolchain's sysroot automatically; `test.sh` uses a directory with only the sysroot's libraries (`qemu-root/` in the build directory), because qemu would otherwise show the tests files like the toolchain's `/etc/passwd`. A target's key `skip_tests` names tests that cannot pass on it. Tests with short time limits can fail under qemu on a busy machine.

## TclOO as a module

When the module `oo` is `static` or `shared`, `tools/test.sh` skips the Tcl suite tests listed in `skip_tests` of `modules/oo/module.conf`. They fail in the build tree only, where the suite runs in the `tcltest` application; run with an installed `tclsh9.1` (`tools/test.sh -p distro-test -i`), none of them fails.

The `tcltest` application loads Tcltest into every interpreter it creates, and `Tcltest_Init` calls `Tcl_OOInitStubs`. With the module, that is TclOO's first use in the new interpreter, and in the build tree it runs the `[package unknown]` scan to find the package `tcl::oo`. A core with TclOO built in has the package from the start and never scans there. The scan leaves state behind in the new interpreter, and these tests check exactly that state:

| Tests | What differs in a new child of `tcltest` | Left by the scan |
|-------|-------------------------------------------|------------------|
| `interp-7.5`, `interp-10.4`, `interp-10.5`, `interp-14.1` to `14.3`, `interp-19.6` to `19.8`, `interp-23.1`, `safe-2.2` | The child has the alias `::pkg::create`, so the command and alias lists the tests compare differ. | The scan leaves the alias behind. |
| `package-4.16` | The modules' `[package ifneeded]` entries already exist, and the test's second scan writes an index error to stderr. | The scan sources every `pkgIndex.tcl` on the path, those of `pkgs/` included. |
| `load-9.1` | `[info loaded]` lists the `Oo` library. | Loading `tcl::oo`. |
| `io-17.1` to `17.3`, `chan-io-17.1` to `17.3` | The child's channel table already exists, with its reference to stdin, so the tests' counts of stdin's references are off. | The scan's file reads (such as `tclIndex`) register the interpreter's first channel, and with it the std channels. |
| `encoding-24.3` | stdout was created before the script's `[encoding system iso2022-jp]`, so it keeps writing utf-8. | The same: the first channel registration creates stdout with the encoding of that moment. Only runs where `iso2022-jp` is in the library (as in `distro`). |
| `init-0.2` | Tcltest fails to load in a child with `TCL_LIBRARY=.`. | The scan finds no `tcl::oo` there, so `Tcl_OOInitStubs` fails. |

A plain `tclsh` script doesn't call `Tcl_OOInitStubs` in each new interpreter, so it does not see these differences. An installed core doesn't either: `TclRegisterCoreModules` registers `tcl::oo` from `core-<build id>/pkgIndex.tcl` at startup, so first use loads the package without a scan.

They stay skipped because they are differences of the test application, not of what a script sees. Fixing them in the build tree would need what an installed core has, a `core-<build id>/pkgIndex.tcl` beside the script library, which the source tree must not hold: a copy of the script library per build directory, and a `make test` that points `TCL_LIBRARY` at it. Installed runs already cover the behaviour the tests check.

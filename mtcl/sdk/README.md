# SDK for slim C modules

A module is an optional part of mtcl written in C: a regular stubs-enabled Tcl 9 extension that a profile links into `tclsh` (`static`), builds as a loadable library (`shared`), leaves out (`off`), or replaces by the original script library (`script`, the default). Slim C versions of Tcl's script libraries (the first is `msgcat`) are modules too. The SDK is usable; its interface may still change before 1.0.

## Files

| Path | What it is |
|------|------------|
| `sdk/tclslim.h` | Header-only helpers: `TCLSLIM_INIT` (defines `<Prefix>_Init`/`_SafeInit`), command tables (`Tclslim_CreateCommands`, `Tclslim_CreateEnsemble`), per-interpreter data (`Tclslim_InterpData`), errors with an error code (`Tclslim_Error`), evaluation in a namespace like `namespace inscope` (`Tclslim_EvalInNamespace`). |
| `sdk/tclslimcore.h` | `Tclslim_CoreInit`, the init check of modules built from the core's sources (below); compiles with and without `USE_TCL_STUBS`. |
| `sdk/module.mk` | Builds one module as a shared library plus `pkgIndex.tcl`; used by `tools/build.sh` for `shared` modules, and usable against any Tcl 9 (see its header). |
| `modules/hello/` | The template: one C file, `module.conf`, a test file. |
| `tools/lib/modules.sh` | The generator, called by `tools/build.sh` and `tools/test.sh`. It finds a module in the first directory of `MODULE_PATH` that has `<name>/module.conf`: `modules/`, then `tcllib/slim/` (the slim tcllib packages, which live in the tcllib fork, e.g. `tcllib/slim/hashes`). |

## Writing a module

1. Copy `modules/hello` to `modules/<name>` and edit `module.conf`: package name and version, the init prefix (`Hello` gives `Hello_Init`, `Hello_SafeInit` and `load {} Hello`), the C sources, the test files, and `replaces`, the zip group (`config/zip-groups.conf`) of the script library the module replaces.
2. Write the commands as `Tcl_ObjCmdProc2` functions, list them in a `Tclslim_Command` table, and create them in the setup function that `TCLSLIM_INIT(Prefix, Setup)` calls. Keep state per interpreter (`Tclslim_InterpData`), never in globals: a static module is shared by every interpreter of the process.
3. Compile with `-DUSE_TCL_STUBS` only (the build does this): the same object is linked statically and into the shared library, and loads into a stock Tcl 9.
4. Select it in a profile: `modules = <name>:static` (or `shared`, `off`, `script`; a later entry for the same module wins).
5. A library that provides several packages lists the others in `provides` (`package version prefix` triples, as in `tcllib/slim/hashes/module.conf`). Linked in, each package is registered with its own prefix and set up on its own; the shared library's `pkgIndex.tcl` and map fragment load every package with the module's prefix, because Tcl loads a file with one prefix only, so its init function must set up all of them.
6. `tools/build.sh -p <profile> -t <target>`, then `tools/test.sh -p <profile> -t <target>`: the Tcl test suite (with the replaced library's tests, now run against the module) and the module's own tests (`test-<name>.log` in the build directory).

## How a module gets into `tclsh`

- `static`: `tools/build.sh` writes `build-*/modules/modules.mk`, which the Tcl Makefile includes: the module's objects go into `tclsh` and `tcltest`, and the generated `tclModules.c` registers each module before `Tcl_Main` (through `TCL_LOCAL_MAIN_HOOK`, after mounting the attached zip, if any) with `TclRegisterStaticPackage`, which calls `Tcl_StaticLibrary` and records package, version and prefix. The core defines `package ifneeded <package> <version> {load {} <Prefix>}` in every interpreter it creates, safe ones too; after a `package unknown` run it defines the entries again for the static packages the interpreter still knows, and a `package require` of one whose entry is gone (`package forget`) defines it again before it calls `package unknown`. So the module is initialised on the first `package require`, not at startup; no `pkgIndex.tcl` is involved, and the zip is not needed. `TclRegisterStaticPackage` is internal to the core, so static modules need a static `libtcl`; the core compiles it only with `-DTCL_HAVE_STATIC_PACKAGES`, which `tools/build.sh` sets for a profile with at least one static module.
- `shared`: built into `build-*/pkgs/<name>/` with `pkgIndex.tcl`; `make test` puts `pkgs/` on `TCLLIBPATH`, and `tools/test.sh` and `tools/run.sh` also set `TCL_CORE_MODULE_DIR` to it, where the core registers its core modules (`core_cflags`) in C at startup (`TclRegisterCoreModules`; installed: `<scriptdir>/core-<build id>/<name>/`). On a device it belongs on a real file system: a library loaded from zipfs is copied to a temporary file first.
- In both cases, and for `off`, the replaced script library leaves the zip.

## Tcl packages instead of C

A package that stays in Tcl (a tcllib package, or one of your own) needs no module: the profile key `packages` puts it into the zip or beside `tclsh`, for example `packages += json uri cmdline:file` (profile `embedded-tcllib`) or `packages += path/to/mylib:zip`. The tcllib packages it requires are added; a package that a `static` or `shared` module of the profile provides (a slim C port such as `hashes`) is left to the module. See the key in `config/baseline.conf`.

## Modules built from the core's own sources

A part of the core can become a module too: the first is `clock` (`modules/clock`), the format/scan engine of `[clock]`; then `unicode` (`modules/unicode`), utf8proc and the grapheme commands, `zlib` (`modules/zlib`), the zlib binding and deflate, `refchan` (`modules/refchan`), reflected channels and transforms, `exec` (`modules/exec`), pipelines and child processes, `regexp` (`modules/regexp`), the regex engine and the `Tcl_RegExp*` API behind it, `oo` (`modules/oo`), TclOO, which an interpreter sets up on its first use in every mode, `lseq` (`modules/lseq`), `[lseq]` and the arithmetic series values, `socket` (`modules/socket`), `[socket]` with connect, listen and accept, while the core keeps the TCP channel driver, and `encoding` (`modules/encoding`), the table and escape encodings read from `.enc` files, while the core keeps the built-in encodings and the file search. Such a module doesn't copy code; it compiles the unchanged files from `tcl/generic/` with its own defines, and the core leaves the same part out. The `module.conf` keys for this (documented in `modules/hello/module.conf`):

- `core_cflags`: added to the core's flags unless the module is `script` (for `clock`: `-DTCL_MOD_CLOCK`, which leaves the engine out and creates lazy commands that `package require tcl::clock` on first use). For a core module, `script` means "as upstream": the part stays built in.
- `core_make`: a make assignment written into `build-*/modules/modules.mk` unless the module is `script`, to change the core's object list without touching the Tcl Makefile (for `unicode`: `UTF8PROC_OBJS =`, which leaves `utf8proc.o` out of `libtcl`).
- `shared_sources`: sources only the shared build needs (for `zlib`: the inflate half of the bundled zlib, which the core keeps for zipfs but a shared module cannot take from `tclsh`).
- `skip_tests`: tests of the Tcl suite that check that the part is built in (for `zlib`: `zlib-1.4`, `package present tcl::zlib` at startup), skipped unless the module is `script`.
- `cflags`: for the module's sources (`$(TOP_DIR)` is the Tcl source tree; for `clock`: `-DBUILD_clock`, which selects the engine half of the shared source files).
- `stubs = shared`: core code uses internal functions that no stubs table has. The static objects are then compiled like core code and call the core directly; only the shared library goes through the stubs tables.
- `shared_cflags`: for the shared build only, e.g. `-include clockStubs.h`, a header that maps the missing internal functions to the public API.
- `off_groups`: zip groups that leave the zip, with their tests, only when the module is `off` (for `clock`: `clock.tcl`, `tzdata`, `msgs`).
- `off_testflags`: tcltest flags the test suite and the modules' own tests need when the module is `off` (for `exec`: `-singleproc 1`, because tcltest otherwise starts every test file through a pipe).
- `off_cflags`: added to the core's CFLAGS instead of `core_cflags` when the module is `off`, for a core that leaves the part out without a way to load it (for `compile`: `-DTCL_NO_COLD_COMPILERS`).

Such a module uses the core's internal structures, so its shared library only works with the core it was built with. Its init function starts with `Tclslim_CoreInit(interp, "<package>")` (`sdk/tclslimcore.h`), which asks for the exact Tcl version and compares the core's build ID (interpreter AssocData `tcl::buildid`) with the one the module was compiled with (`build-*/tclBuildId.h`, `tools/lib/buildid.sh`); another ID, or none, fails `load` with `<package> was built for Tcl build <id> but this is <id>` and the error code `TCL PACKAGE BUILDID`. `tools/build.sh` refuses a module with `core_cflags` whose own sources don't call it, and rebuilds its shared library when the ID changes. Every module, static or shared, is also rebuilt when a file its sources include changes, core files included (dependency files written by the compiler: `<module>.so.d` from `sdk/module.mk`, `mod_*.d` in the build directory); a source renamed in `sources` doesn't break the next build. `tools/pintest.sh` checks the build ID, `tools/mktest.sh` the dependencies of `sdk/module.mk`.

Two core helpers (`tclPkg.c`, compiled when a module define needs them) connect such a module to the core:

- `TclCreateLazyCommands` / `TclLazyObjCmd`: commands that run `package require` on their first call and then call the real command, which the package created in their place, in the same frame. `TclLazyObjCmd` also works as the command of an `EnsembleImplMap` entry (the grapheme ensemble).
- `TclGetModuleHooks`: when public C functions stay in the core but call into the module (Unicode normalization), the module's init stores a table of function pointers as interpreter AssocData under its package name, and the core fetches it once (with `package require` when needed) and caches it process-wide. No new stubs slot is needed, so static and shared modules work alike.
- `TclModule`: the descriptor both use (package, init prefix, hook cache). In a safe interpreter, which has no package path, the module is loaded through the nearest ancestor that is not safe, which runs `[load {} <prefix> <child>]`; so a module whose commands are safe needs a `SafeInit`.

A public function that stays in the core under its own name, while the module compiles the original file, needs the module's copy renamed: `modules/zlib/zlibBinding.c` includes `tclZlib.c` after `#define Tcl_ZlibDeflate ZlibModDeflate` etc.

A function the core keeps under its own name can also simply forward to the hook table, if the core reaches all of the module's code that way: `refchan`'s `[chan create]` etc. stay the core's ensemble subcommands, whose functions call the module's (`tclIORChanCore.c`). Such a module can also get core functions that no stubs table has, without a new stubs slot: its hook table has a `setCore` function, which the core calls with a table of its own functions when it first finds the hooks (`TclModule.hooksProc`), before it calls anything else in the module (`modules/refchan/refchanStubs.h`).

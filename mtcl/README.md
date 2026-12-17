# The mtcl build kit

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

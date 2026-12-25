# Build one mtcl module as a shared library (a stubs extension that
# also loads into a stock Tcl 9 tclsh), plus its pkgIndex.tcl.
#
#   make -f sdk/module.mk MODULE_DIR=modules/hello OUT=out/hello NAME=hello \
#       SOURCES=hello.c PACKAGE=hello VERSION=1.0 PREFIX=Hello [PROVIDES=...] \
#       TCL_INCLUDE="-I/path/to/tcl/generic -I/path/to/tcl/unix" \
#       TCL_STUB_LIB=/path/to/libtclstub.a
#
# tools/build.sh calls it for the modules a profile builds "shared". For any
# other Tcl 9, source its tclConfig.sh and pass CC=$TCL_CC and, for an
# installed Tcl, TCL_INCLUDE=$TCL_INCLUDE_SPEC TCL_STUB_LIB=$TCL_STUB_LIB_PATH;
# for a build tree, TCL_INCLUDE="-I$TCL_SRC_DIR/generic -I$TCL_SRC_DIR/unix"
# TCL_STUB_LIB=$TCL_BUILD_STUB_LIB_PATH. macOS: SHLIB_FLAGS="-dynamiclib
# -undefined dynamic_lookup" SHLIB_SUFFIX=.dylib. MODULE_CFLAGS: the module's
# own flags (module.conf cflags and shared_cflags). BUILD_ID_H: the core's
# tclBuildId.h, for a core module (rebuilt when the core's build ID changes).
# The module is also rebuilt when a file its sources include changes
# ($(LIB).d, written by the compiler).

SDK_DIR		:= $(patsubst %/,%,$(dir $(lastword $(MAKEFILE_LIST))))
CFLAGS		= -Os
SHLIB_FLAGS	= -shared -fPIC
SHLIB_SUFFIX	= .so

LIB		= $(OUT)/$(NAME)$(SHLIB_SUFFIX)
SRCS		= $(addprefix $(MODULE_DIR)/,$(SOURCES))

CPPFLAGS_MOD	= -DUSE_TCL_STUBS -I$(SDK_DIR) -I$(MODULE_DIR) $(TCL_INCLUDE)

# Linker flags among the module's flags are left out where nothing is linked
# (clang warns about them).
comma		:= ,

all: $(LIB) $(OUT)/pkgIndex.tcl

# The headers and the core files that the sources include (a wrapper such as
# modules/zlib/zlibBinding.c includes tcl/generic/tclZlib.c), listed by the
# preprocessor in $(LIB).d before each build, so that a changed core file
# rebuilds the module. -MP: a header that goes away doesn't break the build;
# the printf does the same for the sources (a source renamed in SOURCES).
# A module.conf edit can change the flags or source list without changing
# any source. Standalone SDK users may supply everything on the command line.
$(LIB): $(wildcard $(MODULE_DIR)/module.conf)
$(LIB): $(SRCS) $(SDK_DIR)/tclslim.h $(SDK_DIR)/tclslimcore.h $(SDK_DIR)/module.mk $(BUILD_ID_H)
	@mkdir -p $(OUT)
	$(CC) -MM -MP -MT $@ $(CFLAGS) $(filter-out -Wl$(comma)%,$(MODULE_CFLAGS)) $(CPPFLAGS_MOD) $(SRCS) >$@.d.tmp
	@printf '%s:\n' $(SRCS) >>$@.d.tmp
	@mv -f $@.d.tmp $@.d
	$(CC) $(CFLAGS) $(MODULE_CFLAGS) $(SHLIB_FLAGS) $(CPPFLAGS_MOD) \
		-o $@ $(SRCS) $(TCL_STUB_LIB)

-include $(LIB).d

# Rewritten every time: it is tiny and depends on the command line. One line
# for PACKAGE and one for each package of PROVIDES ("package version prefix"
# triples, module.conf "provides"), all loading the library with PREFIX:
# Tcl loads a file with one prefix only.
$(OUT)/pkgIndex.tcl: FORCE
	@mkdir -p $(OUT)
	@set -- '$(PACKAGE)' '$(VERSION)' '$(PREFIX)' $(PROVIDES); : >$@; \
	while [ $$# -ge 3 ]; do \
		printf 'package ifneeded %s %s [list load [file join $$dir %s] %s]\n' \
			"$$1" "$$2" '$(NAME)$(SHLIB_SUFFIX)' '$(PREFIX)' >>$@; shift 3; \
	done

FORCE:
.PHONY: all FORCE
.DELETE_ON_ERROR:

ACLOCAL_AMFLAGS = -I m4 -I ${LIBVARNISHAPI_DATAROOTDIR}/aclocal

SUBDIRS = src/dd src/ipi

DISTCHECK_CONFIGURE_FLAGS = \
	--with-config=test \
	--with-vcache=@VCACHE@ \
	--with-datafile=@FIFTYONEDEGREES_DATAFILE_ABSOLUTE@ \
	--with-datafile-ipi=@FIFTYONEDEGREES_DATAFILE_IPI_ABSOLUTE@ \
	VMOD_DIR='$${libdir}/varnish/vmods'

EXTRA_DIST = README.md LICENSE examples tests

doc_DATA = README.md LICENSE

dist_man_MANS = vmod_fiftyonedegrees.4 vmod_fiftyonedegrees_ipi.4
MAINTAINERCLEANFILES = $(dist_man_MANS)

# A build outside the source folder writes its own copy of the man page.
distclean-local:
	if test "$(srcdir)" != "."; then rm -f $(dist_man_MANS); fi

vmod_fiftyonedegrees.4: src/dd/vmod_fiftyonedegrees.man.rst
vmod_fiftyonedegrees_ipi.4: src/ipi/vmod_fiftyonedegrees_ipi.man.rst

%.1 %.2 %.3 %.4 %.5 %.6 %.7 %.8 %.9:
if HAVE_RST2MAN
	${RST2MAN} $< $@
else
	@echo "========================================"
	@echo "You need rst2man installed to make dist"
	@echo "========================================"
	@false
endif

# 51DEGREES_DD_PATH and 51DEGREES_IPI_PATH are the names earlier releases
# read. They still work, and data-files warns with the name to use instead.
# Where both are set, the _51DEGREES_ name is used.
datafile = $(or $(_51DEGREES_DD_PATH),$(51DEGREES_DD_PATH),@FIFTYONEDEGREES_DATAFILE_ABSOLUTE@)
datafile_ipi = $(or $(_51DEGREES_IPI_PATH),$(51DEGREES_IPI_PATH),@FIFTYONEDEGREES_DATAFILE_IPI_ABSOLUTE@)
old_name_used = $(1) is deprecated and will be removed in a future release. Use $(2) instead.
old_name_ignored = $(1) is ignored, because $(2) is also set. Use $(2) only.
old_name_message = $(if $($(1)),$(if $($(2)),$(call old_name_ignored,$(1),$(2)),$(call old_name_used,$(1),$(2))))

# A fresh clone has no data files. When a file in use is the free one that
# configure names by default and it is missing, the data repository's script
# downloads it. A file named any other way is never downloaded.
default_datafile = $(abs_top_builddir)/cxx/data/device-detection/51Degrees-LiteV4.1.hash
default_datafile_ipi = $(abs_top_builddir)/cxx/data/ip-intelligence/51Degrees-IPIV4AsnIpiV41.ipi
get_data_files = sh $(abs_top_srcdir)/cxx/data/get-data-files.sh -s examples-51degrees-varnish

# The IP Intelligence and mixed examples show registration and location
# properties, so with the default file they run on the Lite IP Intelligence
# file, which has the registration properties. A file named any other way is
# used for them as it is.
default_example_datafile_ipi = $(abs_top_builddir)/cxx/data/ip-intelligence/51Degrees-LiteV41.ipi
example_datafile_ipi = $(if $(filter $(default_datafile_ipi),$(datafile_ipi)),$(default_example_datafile_ipi),$(datafile_ipi))

.PHONY: data-files
data-files:
	@for message in "$(call old_name_message,51DEGREES_DD_PATH,_51DEGREES_DD_PATH)" \
		"$(call old_name_message,51DEGREES_IPI_PATH,_51DEGREES_IPI_PATH)"; do \
		if [ -n "$$message" ]; then echo "warning: $$message" >&2; fi; done
	@if [ "$(datafile)" = "$(default_datafile)" ] && [ ! -f "$(datafile)" ]; then \
		$(get_data_files) 51Degrees-LiteV4.1.hash; fi
	@if [ "$(datafile_ipi)" = "$(default_datafile_ipi)" ] && [ ! -f "$(datafile_ipi)" ]; then \
		$(get_data_files) 51Degrees-IPIV4AsnIpiV41.ipi; fi
	@if [ "$(example_datafile_ipi)" = "$(default_example_datafile_ipi)" ] && [ ! -f "$(example_datafile_ipi)" ]; then \
		$(get_data_files) 51Degrees-LiteV41.ipi; fi

# make examples-run writes each VCL example, and the page of the JavaScript
# example, to examples-run in the build folder, with the paths of the data
# files this build uses, so an example runs as it is. The examples pass
# requests to 127.0.0.1 port 80, unless _51DEGREES_EXAMPLE_HOST or
# _51DEGREES_EXAMPLE_PORT names another. The target is not named examples,
# because EXTRA_DIST names that folder, and make dist would then run it. A data
# file path holding a double quote cannot be written into a VCL string, so it
# is not supported.
example_run_dir = $(abs_top_builddir)/examples-run
example_host = $(or $(_51DEGREES_EXAMPLE_HOST),127.0.0.1)
example_port = $(or $(_51DEGREES_EXAMPLE_PORT),80)
# A value in single quotes for the shell, whatever quotes it holds.
shell_quote = '$(subst ','\'',$(1))'

.PHONY: examples-run
examples-run: data-files
	@rm -rf "$(example_run_dir)"
	@for file in $(call shell_quote,$(datafile)) $(call shell_quote,$(datafile_ipi)) \
		$(call shell_quote,$(example_datafile_ipi)); do \
		if [ ! -f "$$file" ]; then \
			echo "The examples were not written, because $$file is missing." >&2; \
			exit 1; \
		fi; \
	done
	@escape() { printf '%s' "$$1" | sed 's/[#&\\]/\\&/g'; }; \
	dd=$$(escape $(call shell_quote,$(datafile))); \
	ipi=$$(escape $(call shell_quote,$(datafile_ipi))); \
	ipiexample=$$(escape $(call shell_quote,$(example_datafile_ipi))); \
	host=$$(escape $(call shell_quote,$(example_host))); \
	port=$$(escape $(call shell_quote,$(example_port))); \
	cd "$(abs_top_srcdir)/examples" && \
	for example in $$(find . -name '*.vcl' -o -name '*.html'); do \
		mkdir -p "$(example_run_dir)/$$(dirname "$$example")" && \
		sed -e "s#/etc/varnish/51Degrees-LiteV4.1.hash#$$dd#" \
			-e "s#/etc/varnish/51Degrees-IPIV4AsnIpiV41.ipi#$$ipi#" \
			-e "s#/etc/varnish/51Degrees-LiteV41.ipi#$$ipiexample#" \
			-e "s#/app/cxx/data/device-detection/51Degrees-LiteV4.1.hash#$$dd#" \
			-e "s#/app/cxx/data/ip-intelligence/51Degrees-IPIV4AsnIpiV41.ipi#$$ipi#" \
			-e "s#\\.host = \"127.0.0.1\"#.host = \"$$host\"#" \
			-e "s#\\.port = \"80\"#.port = \"$$port\"#" \
			"$$example" > "$(example_run_dir)/$$example" || exit 1; \
	done
	@echo "The examples, ready to run, are in $(example_run_dir)"

clean-local:
	rm -rf "$(example_run_dir)"

EXAMPLE_TESTS = $(top_srcdir)/tests/examples/*.vtc
.PHONY: $(EXAMPLE_TESTS)

$(top_srcdir)/tests/examples/*.vtc: data-files examples-run
	@VARNISHTEST@ -Dvarnishd=@VARNISHD@ -Dvcache=@VCACHE@ -Dvmod_ipi_datafile=$(datafile_ipi) -Dvmod_ipi_example_datafile=$(example_datafile_ipi) -Dvmod_fod_datafile=$(datafile) -Dvmod_topbuild=$(abs_top_builddir) -Dvmod_topsrc=$(abs_top_srcdir) $@ \
	|| EC=$$?; if [ "$$EC" != "77" ] ; then (exit $$EC) ; fi;

# Runs each example, so what the examples show stays true.
check-local: $(EXAMPLE_TESTS)

# Builds both modules with the address and undefined behavior sanitizers and
# runs the tests. A test fails at the first undefined behavior. varnishd is
# not built with the sanitizers, so their library has to be loaded first. With
# clang the undefined behavior checks are in the address sanitizer's library,
# and with gcc the modules load their own. Leaks are not checked, as varnishd
# does not free what it holds when it exits, and the two modules define the
# same names on purpose. The sanitizer leaves signal stacks to varnishd
# (use_sigaltstack=0), as varnishd gives all its threads one signal stack and
# the sanitizer would free that stack when any one of those threads exits.
#
# clang names its sanitizer library differently from gcc, and answers
# -print-file-name=libasan.so with gcc's library, so the compiler is told
# apart by its version text. clang links a module to its shared sanitizer
# library only when -shared-libasan asks it to, and the sanitizer finds
# clang's symbolizer, which turns the addresses in a report into file names
# and lines, only when it is named.
#
# gcc's runtime takes the memory for a module's globals and for a new thread's
# record from one place without a lock, so varnishd's child could crash when it
# loaded a module while its threads were starting. report_globals=0 leaves the
# globals out with gcc. Only clang's build finds a read past the end of a
# global.
asan_clang = $(findstring clang,$(shell $(CC) --version))
asan_ldflags = $(if $(asan_clang),-XCClinker -shared-libasan)
asan_library = $(if $(asan_clang),libclang_rt.asan-x86_64.so,libasan.so)
asan_globals = $(if $(asan_clang),,:report_globals=0)
asan_symbolizer = $(if $(asan_clang),ASAN_SYMBOLIZER_PATH=`$(CC) -print-prog-name=llvm-symbolizer`)

mem-check:
	$(MAKE) clean
	$(MAKE) CFLAGS="$(CFLAGS) -fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer -O1" LDFLAGS="$(LDFLAGS) -fsanitize=address,undefined $(asan_ldflags)"
	LD_PRELOAD=`$(CC) -print-file-name=$(asan_library)` $(asan_symbolizer) ASAN_OPTIONS=detect_leaks=0:detect_odr_violation=0:use_sigaltstack=0$(asan_globals) UBSAN_OPTIONS=print_stacktrace=1 $(MAKE) -k check

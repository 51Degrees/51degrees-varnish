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

EXAMPLE_TESTS = $(top_srcdir)/tests/examples/*.vtc
.PHONY: $(EXAMPLE_TESTS)

vtc_args = -Dvarnishd=@VARNISHD@ -Dvcache=@VCACHE@ -Dvmod_ipi_datafile=$(datafile_ipi) -Dvmod_ipi_example_datafile=$(example_datafile_ipi) -Dvmod_fod_datafile=$(datafile) -Dvmod_topbuild=$(abs_top_builddir) -Dvmod_topsrc=$(abs_top_srcdir)

# Measurement for #44: under the sanitizers the ten Varnish test runs 20
# rounds with the sanitizer options as they are, then 20 with
# use_sigaltstack=0, and says how many of each passed. It fails when a round
# with use_sigaltstack=0 fails.
$(top_srcdir)/tests/examples/*.vtc: data-files
	@if [ -n "$(findstring tenAtOnce,$@)" ] && [ -n "$$ASAN_OPTIONS" ]; then \
		failed=0; \
		for arm in as-set use_sigaltstack=0; do \
			if [ "$$arm" = as-set ]; then opts="$$ASAN_OPTIONS"; else opts="$$ASAN_OPTIONS:$$arm"; fi; \
			ASAN_OPTIONS="$$opts" @VARNISHTEST@ $(vtc_args) -k -n 20 $@ > tenAtOnce-$$arm.log 2>&1; \
			p=`grep -c 'tenAtOnce.vtc passed' tenAtOnce-$$arm.log`; \
			f=`grep -c 'tenAtOnce.vtc FAILED' tenAtOnce-$$arm.log`; \
			echo "tenAtOnce, ASAN_OPTIONS=$$opts: $$p passed, $$f failed"; \
			grep -n 'died signal\|AddressSanitizer\|Panic at\|CHECK failed' tenAtOnce-$$arm.log | head -40; \
			if [ "$$arm" != as-set ] && [ "$$f" != 0 ]; then failed=1; fi; \
		done; \
		exit $$failed; \
	fi; \
	@VARNISHTEST@ $(vtc_args) $@ \
	|| EC=$$?; if [ "$$EC" != "77" ] ; then (exit $$EC) ; fi;

# Runs each example, so what the examples show stays true.
check-local: $(EXAMPLE_TESTS)

# Builds both modules with the address and undefined behaviour sanitizers and
# runs the tests. A test fails at the first undefined behaviour. varnishd is
# not built with the sanitizers, so their library has to be loaded first. With
# clang the undefined behaviour checks are in the address sanitizer's library,
# and with gcc the modules load their own. Leaks are not checked, as varnishd
# does not free what it holds when it exits, and the two modules define the
# same names on purpose.
#
# clang names its sanitizer library differently from gcc, and answers
# -print-file-name=libasan.so with gcc's library, so the compiler is told
# apart by its version text. clang links a module to its shared sanitizer
# library only when -shared-libasan asks it to, and the sanitizer finds
# clang's symbolizer, which turns the addresses in a report into file names
# and lines, only when it is named.
asan_clang = $(findstring clang,$(shell $(CC) --version))
asan_ldflags = $(if $(asan_clang),-XCClinker -shared-libasan)
asan_library = $(if $(asan_clang),libclang_rt.asan-x86_64.so,libasan.so)
asan_symbolizer = $(if $(asan_clang),ASAN_SYMBOLIZER_PATH=`$(CC) -print-prog-name=llvm-symbolizer`)

mem-check:
	$(MAKE) clean
	$(MAKE) CFLAGS="$(CFLAGS) -fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer -O1" LDFLAGS="$(LDFLAGS) -fsanitize=address,undefined $(asan_ldflags)"
	LD_PRELOAD=`$(CC) -print-file-name=$(asan_library)` $(asan_symbolizer) ASAN_OPTIONS=detect_leaks=0:detect_odr_violation=0 UBSAN_OPTIONS=print_stacktrace=1 $(MAKE) -k check

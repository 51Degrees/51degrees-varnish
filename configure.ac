AC_PREREQ(2.59)
AC_INIT([51degrees-varnish], [trunk])
AC_CONFIG_MACRO_DIR([m4])
AC_CONFIG_HEADERS([config.h])

AC_CANONICAL_TARGET
AC_LANG(C)

# make dist writes a POSIX (pax) tarball, which has no limit on the length of
# a path or on the user and group IDs. The default format holds paths of up to
# 99 characters, and the folder in the tarball carries the version, which
# names the branch on a branch build.
AM_INIT_AUTOMAKE([foreign subdir-objects tar-pax])

AC_USE_SYSTEM_EXTENSIONS
AC_PROG_CC
if test "x$ac_cv_prog_cc_c99" = xno; then
	AC_MSG_ERROR([Could not find a C99 compatible compiler])
fi
AC_PROG_CPP

LT_INIT([disable-static])
AC_PROG_INSTALL
AC_PROG_MAKE_SET

AC_PROG_EGREP

# Check for rst utilities
AC_CHECK_PROGS(RST2MAN, [rst2man rst2man.py], "no")
if test "x$RST2MAN" = "xno"; then
	AC_MSG_WARN([rst2man not found - not building man pages])
fi
AM_CONDITIONAL(HAVE_RST2MAN, [test "x$RST2MAN" != "xno"])

# Check for python
AC_CHECK_PROGS(PYTHON,
	[python3 python3.1 python3.2 python2.7 python2.6 python2.5 python2 python],
	[AC_MSG_ERROR([Python is needed to build this vmod, please install python.])])

# Checks for header files.
AC_CHECK_HEADERS([sys/stdlib.h])

# backwards compat with older pkg-config
# - pull in AC_DEFUN from pkg.m4
m4_ifndef([PKG_CHECK_VAR], [
# PKG_CHECK_VAR(VARIABLE, MODULE, CONFIG-VARIABLE,
# [ACTION-IF-FOUND], [ACTION-IF-NOT-FOUND])
# -------------------------------------------
# Retrieves the value of the pkg-config variable for the given module.
AC_DEFUN([PKG_CHECK_VAR],
[AC_REQUIRE([PKG_PROG_PKG_CONFIG])dnl
AC_ARG_VAR([$1], [value of $3 for $2, overriding pkg-config])dnl

_PKG_CONFIG([$1], [variable="][$3]["], [$2])
AS_VAR_COPY([$1], [pkg_cv_][$1])

AS_VAR_IF([$1], [""], [$5], [$4])dnl
])# PKG_CHECK_VAR
])

# Varnish Cache installs varnishapi.pc and Vinyl Cache installs vinylapi.pc.
# Varnish Cache is used if both are installed, unless --with-vcache picks one,
# the option the Vinyl Cache build macros use.
PKG_PROG_PKG_CONFIG
AC_ARG_WITH([vcache],
	AS_HELP_STRING([--with-vcache=varnish|vinyl], [The project to build the modules for. By default this is Varnish Cache if it is installed, and Vinyl Cache otherwise.]),
	[vcache=$withval],
	[PKG_CHECK_EXISTS([varnishapi], [vcache=varnish], [vcache=vinyl])])
case "$vcache" in
	varnish)
		vcacheapi=varnishapi
		vcached=varnishd
		vcachetest=varnishtest
		;;
	vinyl)
		vcacheapi=vinylapi
		vcached=vinyld
		vcachetest=vinyltest
		;;
	*)
		AC_MSG_ERROR([--with-vcache must be varnish or vinyl.])
		;;
esac
AC_MSG_NOTICE([Building for $vcacheapi])

# The test command which starts an instance has the project's name.
AC_SUBST([VCACHE], [$vcache])

# Check for Varnish directories
PKG_CHECK_VAR([LIBVARNISHAPI_DATAROOTDIR], [$vcacheapi], [datarootdir])
PKG_CHECK_VAR([LIBVARNISHAPI_BINDIR], [$vcacheapi], [bindir])
PKG_CHECK_VAR([LIBVARNISHAPI_SBINDIR], [$vcacheapi], [sbindir])
PKG_CHECK_VAR([LIBVARNISHAPI_PKGINCLUDEDIR], [$vcacheapi], [pkgincludedir])
AC_SUBST([LIBVARNISHAPI_DATAROOTDIR])

# Define the build configuration
AC_ARG_WITH([config],
			AS_HELP_STRING([--with-config=(release|test)], [The version of fiftyonedegrees vmod. This can be either release or test. Setting to test will add extra functions to get values stored internally. By default, release version will be built]),
    [config=$withval],
    [config=release])

if test "x$config" = "xtest"; then
	AC_MSG_NOTICE([Build test version])
else
	AC_MSG_NOTICE([Build release version])
fi

AM_CONDITIONAL([FIFTYONEDEGREES_TEST], [test x$config = xtest])

# Define the 51Degrees data file path
AC_ARG_WITH([datafile],
			AS_HELP_STRING([--with-datafile=path/to/datafile], [The data file to be bundled into the build, this is used by the tests. By default, Lite data file will be used]),
    [datafile=$withval],
    [datafile=cxx/data/device-detection/51Degrees-LiteV4.1.hash])

if test "x$datafile" = "x"; then
	AC_MSG_NOTICE([Including default data file])
else
	AC_MSG_NOTICE([Including data file at '$datafile'])
fi

case "$datafile" in
	/*) datafileabsolute=$datafile ;;
	*) datafileabsolute=`pwd`/$datafile ;;
esac
AC_SUBST(FIFTYONEDEGREES_DATAFILE_ABSOLUTE, $datafileabsolute)

# Define the 51Degrees IP Intelligence data file path
AC_ARG_WITH([datafile-ipi],
			AS_HELP_STRING([--with-datafile-ipi=path/to/datafile], [The IP Intelligence data file used by the tests. By default, the ASN data file will be used]),
    [datafileipi=$withval],
    [datafileipi=cxx/data/ip-intelligence/51Degrees-IPIV4AsnIpiV41.ipi])

AC_MSG_NOTICE([Including IP Intelligence data file at '$datafileipi'])

case "$datafileipi" in
	/*) datafileipiabsolute=$datafileipi ;;
	*) datafileipiabsolute=`pwd`/$datafileipi ;;
esac
AC_SUBST(FIFTYONEDEGREES_DATAFILE_IPI_ABSOLUTE, $datafileipiabsolute)

# Define the version and add the option to redefine in configure.
AC_ARG_WITH([version],
    AS_HELP_STRING([--with-version=version], [The version of Varnish to build the module for.]),
    [varnishversion=$withval],
	[])

if test "x$varnishversion" = x; then
	# Set the version and the source directory using the installed
	# Varnish
	PKG_CHECK_MODULES([libvarnishapi], [$vcacheapi]);
	AC_PATH_PROG([VARNISHD], [$vcached], [],
    	[$LIBVARNISHAPI_SBINDIR:$LIBVARNISHAPI_BINDIR:$PATH])
	varnishversion=`$VARNISHD -V 2>&1 | tr ' ' '\n' | $EGREP -o '@<:@0-9@:>@+\.@<:@0-9@:>@+\.@<:@0-9@:>@+'`
	if test  ! -d "${VARNISHSRC}"; then
		VARNISHSRC=$LIBVARNISHAPI_PKGINCLUDEDIR
	fi
else
	# Check for wget
	AC_CHECK_PROGS(WGET,
		[wget],
		[AC_MSG_ERROR([Wget is needed to download Varnish source, please install wget.])])

	# Download the source for the requested version and set the path.
	AC_CHECK_FILES(varnish-cache-varnish-$varnishversion,
		[],
		[`$WGET https://github.com/varnishcache/varnish-cache/archive/varnish-$varnishversion.tar.gz && tar -xzf varnish-$varnishversion.tar.gz`])
	`cd varnish-cache-varnish-$varnishversion && ./autogen.sh && ./configure && make`
	VARNISHSRC=`cd varnish-cache-varnish-$varnishversion && pwd`

	# Check that varnishtest is built in the varnish source directory
	AC_CHECK_FILE([$VARNISHSRC/bin/varnishtest/varnishtest],
		[],
		[AC_MSG_WARN([Can't find "$VARNISHSRC/bin/varnishtest/varnishtest". Currently installed varnishtest will be used by 'make check' (this may fail if the version does not match).])]
	)

	AC_PATH_PROG([VARNISHD], [varnishd], [],
	    [$VARNISHSRC/bin/varnishd:$LIBVARNISHAPI_SBINDIR:$LIBVARNISHAPI_BINDIR:$PATH])
fi

# Where modules are installed, and the tool which writes a module's interface
# from its .vcc file. Varnish 9.1 has no VARNISH_VMOD_DIR or VARNISH_VMODTOOL
# macros, so these are read from pkg-config.
PKG_CHECK_VAR([VMOD_DIR], [$vcacheapi], [vmoddir], [],
	[AC_MSG_ERROR([$vcacheapi gives no vmoddir.])])
PKG_CHECK_VAR([VMODTOOL], [$vcacheapi], [vmodtool], [],
	[AC_MSG_ERROR([$vcacheapi gives no vmodtool.])])

# Get the Varnish executable path
AC_PATH_PROG([VARNISHTEST], [$vcachetest], [],
    [$VARNISHSRC/bin/varnishtest:$LIBVARNISHAPI_BINDIR:$LIBVARNISHAPI_SBINDIR:$PATH])

# Set the compile arguments.
CFLAGS+=" -I$VARNISHSRC/include -I$VARNISHSRC -I$VARNISHSRC/bin/varnishd"

# Warnings are errors only in 51Degrees' own builds, which set
# _51DEGREES_WARNINGS_AS_ERRORS to true. A build on a customer's machine shows
# its warnings but does not fail on one, so a newer compiler cannot stop it.
AC_MSG_CHECKING([whether warnings are errors])
AS_CASE([`echo "$_51DEGREES_WARNINGS_AS_ERRORS" | tr 'A-Z' 'a-z'`],
	[true], [WARNINGS_AS_ERRORS=-Werror],
	[WARNINGS_AS_ERRORS=])
AS_IF([test -n "$WARNINGS_AS_ERRORS"], [AC_MSG_RESULT([yes])], [AC_MSG_RESULT([no])])
AC_SUBST([WARNINGS_AS_ERRORS])

AS_MKDIR_P([src/dd])
`cat $srcdir/src/dd/vmod_fiftyonedegrees.vcc.template > src/dd/vmod_fiftyonedegrees.vcc`
if test "x$config" = "xtest"; then
	`cat $srcdir/src/dd/vmod_fiftyonedegrees_extra.h.template | sed 's/OBTAIN_RESULTS_FUNC_NAME/obtainResultsFromAvailableHeadersDecor/g;s/GET_HAS_VALUES_FUNC_NAME/ResultsHashGetHasValuesDecor/g;s/ALLOCATE_HEADER_FUNC_NAME/allocateHeaderDecor/g' > src/dd/vmod_fiftyonedegrees_extra.h`
	# The test functions follow the last function of the template, so the
	# license at the top of their file is left out of the module's documentation.
	`sed '/^#/d' $srcdir/src/dd/vmod_fiftyonedegrees.vcc.template.test >> src/dd/vmod_fiftyonedegrees.vcc`
else
	`cat $srcdir/src/dd/vmod_fiftyonedegrees_extra.h.template | sed 's/OBTAIN_RESULTS_FUNC_NAME/obtainResultsFromAvailableHeaders/g;s/GET_HAS_VALUES_FUNC_NAME/ResultsHashGetHasValues/g;s/ALLOCATE_HEADER_FUNC_NAME/malloc/g' > src/dd/vmod_fiftyonedegrees_extra.h`
fi
AC_CONFIG_SRCDIR(src/dd/vmod_fiftyonedegrees.vcc)

AC_CONFIG_FILES(
    Makefile
    src/dd/Makefile
    src/ipi/Makefile)

missingFileMsg=["source file not found, this is likely because the git submodule has not ben pulled."]
missingDataMsg=["data file '$datafile' not found."]
AC_CHECK_FILES($srcdir/cxx/src/common/fiftyone.h,
    [],
    [AC_MSG_ERROR($missingFileMsg)])
AC_CHECK_FILES($srcdir/cxx/src/dd/dataset-dd.h,
    [],
    [AC_MSG_ERROR($missingFileMsg)])
AC_CHECK_FILES($srcdir/cxx/src/dd/config-dd.h,
    [],
    [AC_MSG_ERROR($missingFileMsg)])
AC_CHECK_FILES($srcdir/cxx/src/dd/results-dd.h,
    [],
    [AC_MSG_ERROR($missingFileMsg)])
AC_CHECK_FILES($srcdir/cxx/src/ipi/ipi.h,
    [],
    [AC_MSG_ERROR($missingFileMsg)])
AC_CHECK_FILES($datafile,
    [],
    [AC_MSG_WARN($missingDataMsg)])
AC_CHECK_FILES($datafileipi,
    [],
    [AC_MSG_WARN([data file '$datafileipi' not found.])])


AC_OUTPUT


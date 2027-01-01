FROM ubuntu:24.04
WORKDIR /app

# Varnish Cache from its GitHub release, checked against the SHA256 GitHub shows
# for the file, as ci/setup-environment.ps1 does. A different version needs its
# own _51DEGREES_VARNISH_SHA256.
ARG _51DEGREES_VARNISH_VERSION=9.1.0
ARG _51DEGREES_VARNISH_SHA256=fe615fa024c801d12928e7eea0e822ba93ab625a585841143c36ae02d5bcc37a

# The package lists, and then the packages, are fetched in up to 10 attempts
# each, with 60 seconds between two attempts. Two builds within 9 minutes have
# both found Ubuntu's archive out of reach, and the 9 waits alone take as long.
# timeout ends an attempt, as apt-get can wait without end on an archive that
# stops sending, and the next attempt carries on from what the last one fetched.
# An attempt at the update has 90 seconds, as this image's update has taken up to
# 65 in CI. One at the download, of 111 MB, has 300. The install from the fetched
# packages uses no network, so it runs once and has no limit here. Without
# Error-Mode=any, an update that fetched no package list only warns.
# timeout-minutes in .github/workflows/docker-example.yml counts on these limits.
RUN packages="git curl ca-certificates \
		build-essential automake autoconf libtool pkg-config cpio libedit-dev libncurses-dev \
		python3 python3-docutils libpcre2-dev libpcre3-dev libssl-dev"; \
	options="-y -o Acquire::Retries=3 -o Acquire::http::Timeout=30 -o Acquire::https::Timeout=30"; \
	fetch() { \
		seconds=$1; shift; \
		attempt=1; \
		until timeout --kill-after=30 "$seconds" apt-get $options "$@"; do \
			if [ "$attempt" -ge 10 ]; then \
				echo "apt-get $* failed 10 times" >&2; \
				return 1; \
			fi; \
			attempt=$((attempt + 1)); \
			echo "apt-get failed, so it runs again in 60 seconds, attempt $attempt of 10"; \
			sleep 60; \
		done; \
	}; \
	fetch 90 -o APT::Update::Error-Mode=any update \
	&& fetch 300 install --no-install-recommends --download-only $packages \
	&& apt-get $options install --no-install-recommends $packages

RUN curl -fLsS -o /tmp/varnish.tgz https://github.com/varnish/varnish/releases/download/varnish-${_51DEGREES_VARNISH_VERSION}/varnish-${_51DEGREES_VARNISH_VERSION}.tar.gz \
	&& echo "${_51DEGREES_VARNISH_SHA256}  /tmp/varnish.tgz" | sha256sum -c - \
	&& mkdir /tmp/varnish && tar xzf /tmp/varnish.tgz --strip-components=1 -C /tmp/varnish \
	&& cd /tmp/varnish && ./configure --without-jemalloc --with-sphinx-build=true && make -j4 && make install && ldconfig \
	&& rm -rf /tmp/varnish /tmp/varnish.tgz

# What to build, the head of main unless --build-arg names another
# _51DEGREES_BRANCH or one _51DEGREES_COMMIT, so a change can be checked before
# it reaches main. _51DEGREES_REPOSITORY is the address it is fetched from.
ARG _51DEGREES_REPOSITORY=https://github.com/51Degrees/51degrees-varnish
ARG _51DEGREES_BRANCH=main
ARG _51DEGREES_COMMIT=
RUN git init -q . && git remote add origin "${_51DEGREES_REPOSITORY}" \
	&& git fetch -q origin "${_51DEGREES_COMMIT:-$_51DEGREES_BRANCH}" && git checkout -q FETCH_HEAD \
	&& git submodule update --init --recursive

# The data submodule holds a link to each data file that default.vcl loads
# rather than the file. A copy put beside this Dockerfile before the build is
# used, read through a bind mount so that it is stored in the image once, and
# any other is downloaded. With _51DEGREES_DOWNLOAD_DATA_FILES=false a missing
# copy fails the build instead, which is how CI builds the image from the data
# files it has fetched.
ARG _51DEGREES_DOWNLOAD_DATA_FILES=true
RUN --mount=type=bind,target=/tmp/context \
	for file in device-detection/51Degrees-LiteV4.1.hash \
		ip-intelligence/51Degrees-IPIV4AsnIpiV41.ipi; do \
		name=$(basename "$file"); \
		if [ -f "/tmp/context/$name" ]; then \
			cp "/tmp/context/$name" "cxx/data/$file" || exit 1; \
		elif [ "$_51DEGREES_DOWNLOAD_DATA_FILES" = true ]; then \
			sh cxx/data/get-data-files.sh -s examples-51degrees-varnish "$name" || exit 1; \
		else \
			echo "$name is not beside the Dockerfile, and" \
				"_51DEGREES_DOWNLOAD_DATA_FILES is not true, so it is not downloaded" >&2; \
			exit 1; \
		fi; \
	done

RUN ./autogen.sh && ./configure && make -j4 && make install

COPY default.vcl /app/default.vcl

EXPOSE 8080

CMD ["varnishd", "-F", "-a", "0.0.0.0:8080", "-f", "/app/default.vcl"]

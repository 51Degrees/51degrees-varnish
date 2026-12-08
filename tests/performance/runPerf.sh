#!/bin/bash
# Times requests through Varnish, each making one detection, and writes the
# results to results.json in the current folder. Run it from the folder CMake
# built in.
#
# The figure is the clock time for every request, the same measure as the
# console performance examples. A run that failed says why and writes no
# results.
#
# The first argument is the engine, hash for device detection or ipi for IP
# Intelligence. The second is the folder holding the built modules.
#
# _51DEGREES_DD_PATH names the device detection data file and
# _51DEGREES_IPI_PATH the IP Intelligence one. _51DEGREES_EVIDENCE_YAML names
# the evidence records file for device detection. When one is not set, the
# test uses the licensed data files in cxx/data, TAC-HashV41.hash for device
# detection and 51Degrees-EnterpriseIpiV41.ipi for IP Intelligence, and the
# free evidence file. The run fails when the data file is missing, rather
# than measuring another in its place. It prints the file's full path, and
# its tier and publish date as read from the data set Varnish loaded, and
# fails unless the tier is TAC, Enterprise or IPIV4Enterprise. IP
# Intelligence sends the addresses of cxx/data/ip-intelligence/evidence.yml.
#
# The names earlier releases read still work, with a warning, after the
# argument or name that replaced each: ENGINE and BUILD_PATH, which give the
# engine (ipi, or else hash) and the folder of the modules and the data
# when there are no arguments, DATA_FILE, EVIDENCE for device detection,
# AB, CONCURRENCY and PASSES_PER_WORKER.
set -u

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" &>/dev/null && pwd)"

earlier=()
for name in ENGINE BUILD_PATH DATA_FILE EVIDENCE AB CONCURRENCY PASSES_PER_WORKER; do
	if [ -n "${!name:-}" ]; then
		earlier+=("$name")
	fi
done
if [ "${#earlier[@]}" -gt 0 ]; then
	echo "Warning: ${earlier[*]} from an earlier release will be removed in a" \
		"future release. Give the engine and the modules folder as arguments," \
		"and name the files with _51DEGREES_DD_PATH, _51DEGREES_IPI_PATH and" \
		"_51DEGREES_EVIDENCE_YAML." >&2
fi
DATA="$HERE/../../../cxx/data"
if [ "$#" -eq 0 ] && [ "${#earlier[@]}" -gt 0 ]; then
	if [ "${ENGINE:-}" == "ipi" ]; then
		set -- ipi "${BUILD_PATH:-$HERE/../../..}"
	else
		set -- hash "${BUILD_PATH:-$HERE/../../..}"
	fi
	DATA="$2/cxx/data"
fi

if [ "$#" -ne 2 ] || { [ "$1" != "hash" ] && [ "$1" != "ipi" ]; }; then
	echo "Usage: $0 hash|ipi /path/to/built/modules" >&2
	exit 2
fi
engine=$1
modules=$2

HOST=127.0.0.1:3000
WORKERS=${CONCURRENCY:-$(nproc)}
PASSES=$((${PASSES_PER_WORKER:-20000} * WORKERS))
AB=${AB:-./ApacheBench-prefix/src/ApacheBench-build/bin/ab}
VCL="$PWD/perf.vcl"
WORK="$PWD/varnish-work"

rm -f results.json

# Stops the run when the data file is missing, so that no other file is
# measured in its place, and prints its full path.
check_data_file() {
	if [ ! -s "$1" ]; then
		echo "The data file $1 is missing or empty"
		exit 1
	fi
	echo "Data file: $(realpath "$1")"
}

if [ "$engine" == "ipi" ]; then
	FILE=${_51DEGREES_IPI_PATH:-${DATA_FILE:-$DATA/ip-intelligence/51Degrees-EnterpriseIpiV41.ipi}}
	check_data_file "$FILE"
	# Varnish works in its own folder, so it is given the full path.
	FILE=$(realpath "$FILE")
	if [ -n "${EVIDENCE:-}" ]; then
		echo "Warning: EVIDENCE is not read for ipi, which sends the" \
			"addresses of cxx/data/ip-intelligence/evidence.yml." >&2
	fi
	# A record of the IP Intelligence evidence file holds one IP address,
	# which is not a header. The address is sent as the User-Agent header,
	# where the VCL reads it, so that each request carries a different
	# address.
	SOURCE=(-E "$PWD/evidence.ipi.yml")
	sed 's/^server\.client-ip: /header.User-Agent: /' \
		"$DATA/ip-intelligence/evidence.yml" > "${SOURCE[1]}"
	IMPORT="import fiftyonedegrees_ipi;"
	INIT='fiftyonedegrees_ipi.set_performance_profile("IN_MEMORY");
	fiftyonedegrees_ipi.start("'"$FILE"'");'
	LOOKUP='set req.http.x-result = fiftyonedegrees_ipi.match("AsnName", req.http.user-agent);'
	VMOD=fiftyonedegrees_ipi
else
	FILE=${_51DEGREES_DD_PATH:-${DATA_FILE:-$DATA/device-detection/TAC-HashV41.hash}}
	check_data_file "$FILE"
	# Varnish works in its own folder, so it is given the full path.
	FILE=$(realpath "$FILE")
	SOURCE=(-E "${_51DEGREES_EVIDENCE_YAML:-${EVIDENCE:-$DATA/device-detection/20000 Evidence Records.yml}}")
	IMPORT="import fiftyonedegrees;"
	INIT='fiftyonedegrees.set_performance_profile("IN_MEMORY");
	fiftyonedegrees.set_properties("IsMobile");
	fiftyonedegrees.start("'"$FILE"'");'
	LOOKUP='set req.http.x-result = fiftyonedegrees.match_all("IsMobile");'
	VMOD=fiftyonedegrees
fi
if [ ! -s "${SOURCE[1]}" ]; then
	echo "The evidence file ${SOURCE[1]} is missing or empty"
	exit 1
fi

cat > "$VCL" <<EOF
vcl 4.0;
$IMPORT
backend default { .host = "127.0.0.1"; .port = "9"; }
sub vcl_init {
	$INIT
}
sub vcl_recv {
	if (req.url == "/data-file") {
		return (synth(200, "data-file"));
	}
	$LOOKUP
	return (synth(200));
}
sub vcl_synth {
	if (resp.reason == "data-file") {
		set resp.http.x-data-file-tier = $VMOD.get_dataset_name();
		set resp.http.x-data-file-published = $VMOD.get_dataset_published_date();
	}
}
EOF

# Stops Varnish and waits for it to end, so that a run straight after this
# one finds the port free and its working folder unused.
stop_varnish() {
	kill "$VARNISH_PID" 2>/dev/null
	wait "$VARNISH_PID" 2>/dev/null
}

# Another Varnish already listening would answer in place of the one this run
# starts, so the run stops rather than measure it.
if curl -s -o /dev/null --max-time 5 "http://$HOST/"; then
	echo "Something is already listening at $HOST"
	exit 1
fi

rm -rf "$WORK"
varnishd -F -n "$WORK" -a "$HOST" -f "$VCL" \
	-p "vmod_path=$modules/src/dd/.libs:$modules/src/ipi/.libs" \
	-s malloc,64m > varnishd.out 2>&1 &
VARNISH_PID=$!
trap 'stop_varnish; exit 1' INT TERM

tries=0
until [ "$(curl -o /dev/null -s -w '%{http_code}' "http://$HOST/")" == "200" ]; do
	tries=$((tries + 1))
	if [ "$tries" -gt 120 ] || ! kill -0 "$VARNISH_PID" 2>/dev/null; then
		echo "Varnish did not start"
		cat varnishd.out
		stop_varnish
		exit 1
	fi
	sleep 1
done

# The tier of the data file Varnish loaded, read from the data set. A run
# that cannot say which file it measured, or that loaded a file other than a
# licensed one, gives no results.
HEADERS=$(curl -s --max-time 10 -o /dev/null -D - "http://$HOST/data-file" |
	tr -d '\r')
TIER=$(echo "$HEADERS" | sed -n 's/^x-data-file-tier: //Ip')
PUBLISHED=$(echo "$HEADERS" | sed -n 's/^x-data-file-published: //Ip')
case "$TIER" in
	TAC|Enterprise|IPIV4Enterprise) ;;
	"")
		echo "Varnish did not give the tier of its data file"
		stop_varnish
		exit 1
		;;
	*)
		echo "Not a licensed data file: $TIER"
		stop_varnish
		exit 1
		;;
esac
if ! kill -0 "$VARNISH_PID" 2>/dev/null; then
	echo "The Varnish this run started has stopped"
	cat varnishd.out
	exit 1
fi
echo "Data file tier: $TIER, published $PUBLISHED"

"$AB" "${SOURCE[@]}" -q -c "$WORKERS" -n "$PASSES" "http://$HOST/" > process.out

stop_varnish

FAILED=$(sed -En 's/Failed requests: *([0-9]+)/\1/p' process.out)
NON200=$(sed -En 's/Non-2xx responses: *([0-9]+)/\1/p' process.out)
TAKEN=$(sed -En 's/Time taken for tests: *([0-9.]+) seconds/\1/p' process.out)
if [ "${FAILED:-1}" != "0" ] || [ -n "$NON200" ] ||
	! awk -v taken="${TAKEN:-0}" 'BEGIN { exit !(taken > 0) }'; then
	echo "No results: ${TAKEN:-unknown} seconds," \
		"${FAILED:-unknown} failed requests, ${NON200:-0} non-2xx responses"
	exit 1
fi

awk -v taken="$TAKEN" -v requests="$PASSES" -v concurrency="$WORKERS" 'BEGIN {
	seconds = taken / requests
	printf "{\n"
	printf "  \"HigherIsBetter\": { \"DetectionsPerSecond\": %.2f },\n", 1 / seconds
	printf "  \"LowerIsBetter\": { \"AvgMillisecsPerDetection\": %.6f },\n", seconds * 1000
	printf "  \"Seconds\": %s,\n", taken
	printf "  \"Requests\": %d,\n", requests
	printf "  \"Concurrency\": %d\n", concurrency
	printf "}\n"
}' > results.json
cat results.json

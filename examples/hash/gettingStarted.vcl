/**
@example hash/gettingStarted.vcl

@include{doc} example-getting-started-hash.txt

This example is available in full on [GitHub](https://github.com/51Degrees/51degrees-varnish/blob/main/examples/hash/gettingStarted.vcl).

@include{doc} example-require-datafile.txt

After the build, `make examples-run`, typed in the build folder, writes this
example to `examples-run` with the paths of the free data files filled in, and
downloads them if they are missing, so it runs as it is. It passes each request
to a web server at 127.0.0.1 port 80, and the output below is with one there.
With none, the status line is `HTTP/1.1 503 Backend fetch failed`, and the
headers the example sets are the same.

In a Linux environment, the following commands:
```
$ curl localhost:8080 -I -A "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/78.0.3904.97 Safari/537.36"
$ curl localhost:8080 -I -A "Mozilla/5.0 (iPhone; CPU iPhone OS 11_2 like Mac OS X) AppleWebKit/604.4.7 (KHTML, like Gecko) Mobile/15C114"
```
Expected output:
```
HTTP/1.1 200 OK
...
X-IsMobile: False
...

...
HTTP/1.1 200 OK
...
X-IsMobile: True
```
The example also asks for HardwareVendor, HardwareName and DeviceType, which
only the Enterprise data file has. On the free Lite data file each reads N/A,
and the X-Enterprise header says where to ask for a copy of the Enterprise
data file:
```
X-Hardware: N/A,N/A,N/A
X-Enterprise: Some of these properties need the Enterprise data file. Contact us for a copy at https://51degrees.com/contact-us?utm_source=code&utm_medium=example&utm_campaign=51degrees-varnish&utm_content=examples-hash-gettingstarted-vcl&utm_term=enterprise-data-file
X-Find-Out-More: This module is at https://github.com/51Degrees/51degrees-varnish and the engine it uses at https://github.com/51Degrees/51degrees-cxx. Read about device detection at https://51degrees.com/device-detection?utm_source=code&utm_medium=example&utm_campaign=51degrees-varnish&utm_content=examples-hash-gettingstarted-vcl&utm_term=device-detection and about data files and pricing at https://51degrees.com/pricing?utm_source=code&utm_medium=example&utm_campaign=51degrees-varnish&utm_content=examples-hash-gettingstarted-vcl&utm_term=pricing
```
With the Enterprise data file X-Hardware holds their values and there is no
X-Enterprise header.

*/
vcl 4.0;

import fiftyonedegrees;

backend default {
	.host = "127.0.0.1";
	.port = "80";
}

sub vcl_recv {
	set req.http.X-IsMobile = fiftyonedegrees.match_single(req.http.user-agent, "IsMobile");
}

sub vcl_deliver {
	set resp.http.X-IsMobile = fiftyonedegrees.match_single(req.http.user-agent, "IsMobile");
	// HardwareVendor, HardwareName and DeviceType are only in the Enterprise
	// data file, and read N/A on a free one. Then X-Enterprise says where to
	// ask for a copy.
	set resp.http.X-Hardware = fiftyonedegrees.match_single(req.http.user-agent, "HardwareVendor,HardwareName,DeviceType");
	if (resp.http.X-Hardware ~ "N/A") {
		set resp.http.X-Enterprise = "Some of these properties need the Enterprise data file. Contact us for a copy at https://51degrees.com/contact-us?utm_source=code&utm_medium=example&utm_campaign=51degrees-varnish&utm_content=examples-hash-gettingstarted-vcl&utm_term=enterprise-data-file";
	}
	// Say where to find out more, after the other headers.
	set resp.http.X-Find-Out-More = "This module is at https://github.com/51Degrees/51degrees-varnish and the engine it uses at https://github.com/51Degrees/51degrees-cxx. Read about device detection at https://51degrees.com/device-detection?utm_source=code&utm_medium=example&utm_campaign=51degrees-varnish&utm_content=examples-hash-gettingstarted-vcl&utm_term=device-detection and about data files and pricing at https://51degrees.com/pricing?utm_source=code&utm_medium=example&utm_campaign=51degrees-varnish&utm_content=examples-hash-gettingstarted-vcl&utm_term=pricing";
}

sub vcl_init {
	fiftyonedegrees.start("/etc/varnish/51Degrees-LiteV4.1.hash");
}

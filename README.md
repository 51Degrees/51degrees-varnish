# 51Degrees Device Detection and IP Intelligence for Varnish

<img src=".github/images/logo.png" alt="51Degrees" title="Data rewards the curious" width="160">

**Device Detection and IP Intelligence in C** Varnish modules

Our User-Agent parser for Varnish supports Device Detection, browser detection, mobile detection, and crawler detection on-premise. IP Intelligence adds IP geolocation, including IP to country data.

An alternative to MaxMind, IP2Location, IPinfo, DB-IP and Digital Element.

It reads User-Agent and User-Agent Client Hints, HTTP request headers that carry browser and device information.

## Install

With the prerequisites below installed, clone the source. Run the installation commands from the cloned repository directory.

```
$ git clone --recursive https://github.com/51Degrees/51degrees-varnish.git
```

```
$ ./autogen.sh

$ ./configure --with-config=release|test --with-datafile=(optional)

$ make

$ sudo make install
```

Try the [User-Agent tester](https://51degrees.com/developers/user-agent-tester?utm_source=github&utm_medium=readme&utm_campaign=51degrees-varnish&utm_content=readme.md&utm_term=install) and [IP tester](https://51degrees.com/developers/ip-tester?utm_source=github&utm_medium=readme&utm_campaign=51degrees-varnish&utm_content=readme.md&utm_term=install).

This repository was renamed from `device-detection-varnish` and continues that work.

### Example

This line of VCL sets the response header `X-Device` to the device's hardware, browser and platform names:

```
set resp.http.X-Device = fiftyonedegrees.match_all("HardwareName,BrowserName,PlatformName");
```

[Developer documentation](https://51degrees.com/documentation/_device_detection__other_integrations__varnish.html?utm_source=github&utm_medium=readme&utm_campaign=51degrees-varnish&utm_content=readme.md&utm_term=51degrees-real-time-data-varnish-modules)

## Introduction

The project contains source code for the Varnish integration of 51Degrees' on-premise Device Detection and IP Intelligence engines, as two modules that can be used together or on their own. The `fiftyonedegrees` module provides Device Detection, and the `fiftyonedegrees_ipi` module provides [IP Intelligence](#ip-intelligence).

The modules are tested on Varnish Cache 6.0.18, 9.0.4 and 9.1.0, the releases the Varnish Cache project supports, as listed on its [releases page](https://www.varnish.org/releases/index.html). They are also tested on Vinyl Cache 9.0.2 and 9.1.0, which the Vinyl Cache project supports, as listed on its [releases page](https://vinyl-cache.org/releases/).

A known issue affects Varnish Cache 9.1.0 and Vinyl Cache 9.1.0. A request hangs if `vcl_synth` sets `resp.body` from more than 16 parts. Each value joined with `+` is a part, except that the strings at the start of the expression count as one part and empty values do not count. The User-Agent Client Hints example uses 13.

## Prerequisites

- gcc
- autoconf
- automake
- libvarnishapi-dev
- Varnish source
- libatomic
  
For Ubuntu based distributions gcc can be found on apt, use

```
$ sudo apt-get install gcc autoconf automake libvarnishapi-dev varnish
```

## Install

### Linux

#### For an existing Varnish deployment

##### Static module

To install the module into an existing Varnish deployment,

first clone 51Degrees/51degrees-varnish repository with

```
$ git clone --recursive https://github.com/51Degrees/51degrees-varnish.git
```

This will also clone the dependent sub-module `cxx`, which holds the [51Degrees C and C++ code](https://github.com/51Degrees/51degrees-cxx), and any of its' recursive sub-modules.

One of those sub-modules is `cxx/data`, the [data](https://github.com/51Degrees/data) repository. It holds a `.link` file in place of each free data file, and a script, `get-data-files.sh`, that downloads the data files. Each data file is saved beside its link, in `cxx/data/device-detection` or `cxx/data/ip-intelligence`. In a clone made before `cxx/data` was added, run `git submodule update --init --recursive` to fetch it.

Move to the Varnish directory with

```
$ cd 51degrees-varnish
```

download the Lite device detection file, the ASN IP Intelligence file and the Lite IP Intelligence file, which the tests use, with

```
$ sh cxx/data/get-data-files.sh 51Degrees-LiteV4.1.hash 51Degrees-IPIV4AsnIpiV41.ipi 51Degrees-LiteV41.ipi
```

and install the module with

```
$ ./autogen.sh

$ ./configure --with-config=release|test --with-datafile=(optional)

$ make

$ sudo make install
```

Where `--with-config`  [optional] sets the version that will be built. `release` and `test` versions are identical, except that the `test` version expose some additional functions to support the testing process. Only `release` version is recommended for production. By default `release` version is built.

`--with-datafile` [optional] sets the data file used by the unit tests. This data file will also be copied on installation.

`--with-datafile-ipi` [optional] sets the IP Intelligence data file used by the unit tests.

`--with-vcache` [optional] sets the project the modules are built for, `varnish` for Varnish Cache or `vinyl` for Vinyl Cache. By default this is Varnish Cache if it is installed, and Vinyl Cache otherwise.

The data files used by the tests can also be set when they are run, with `make check _51DEGREES_DD_PATH=/path/to/file _51DEGREES_IPI_PATH=/path/to/file`, or by setting those two names in the environment. With the default IP Intelligence file the module tests use the ASN file and the IP Intelligence and mixed examples the Lite file, which has the registration properties they show. A file named with `_51DEGREES_IPI_PATH` is used for both, so for the examples it needs `RegisteredName`, which the Lite and Enterprise files have.

`configure` finds the Varnish headers through pkg-config. To use headers from another folder, set the environment variable `VARNISHSRC` to that folder before running `configure` (for example `export VARNISHSRC=/usr/include/varnish`).

The location of where the module will be installed can also be customized by setting the environment variable `VMOD_DIR` before running the `configure`.

Then run the included tests with the following command. A `test` version is required for this to succeed. When the free data files that the tests use by default are missing, `make check` downloads them first with the same script, and it never downloads a file named any other way:

```
$ make check
```

This will all pass if the local installation was successful.

## Configure

Before start matching User-Agents, you may wish to configure the solution to use a different database for example.

### Settings

#### General settings

These settings should be set before calling `fiftyonedegrees.start`.
- ``set_performance_profile`` (defaults to ``DEFAULT``). Set the performance profile.
- ``set_drift`` (defaults to ``0``). Set the drift value.
- ``set_difference`` (defaults to ``0``). Set the difference value.
- ``set_max_concurrency`` (defaults is determined by the performance profile). Set the expected concurrent detection requests.
- ``set_allow_unmatched`` (defaults is ``NO``). Set whether unmatched node should be allowed.
- ``set_use_performance_graph`` (defaults is determined by the performance profile). Set whether the performance optimized graph should be used.
- ``set_use_predictive_graph`` (defaults is determined by the performance profile). Set whether the predictive optimized graph should be used.
-  ``set_delimiter`` (defaults to ``','``). Sets the delimiter to separate values with.
-  ``set_properties`` (defaults to all properties). Sets the properties to initialize.
- ``set_web_bot_auth_clock_skew`` (defaults to ``60``). Sets the number of seconds allowed on the times of a [Web Bot Auth](#web-bot-auth) signature.
- ``set_web_bot_auth_max_lifetime`` (defaults to ``0``, no limit). Sets the longest time, in seconds, that a Web Bot Auth signature can be valid for.
- ``set_web_bot_auth_older_signature_agent`` (defaults to ``YES``). Sets whether the older form of the ``Signature-Agent`` header is read.

## Usage

The easiest way to view full usage information is to run the command:

```
man vmod_fiftyonedegrees
```

to display all the functions with examples.

### The VCL file

An example configuration file is included in this repository. It shows how to add device information to HTTP headers.

#### Initializing the resource manager

In the init block is where you should set any settings and initialize the resource manager.

```
import fiftyonedegrees;

sub vcl_init {
    # Initialise the resource manager with the data file.
    fiftyonedegrees.start("/home/51Degrees/data/51Degrees.dat");
}
```

Each VCL that calls `start` has its own data set, so reloading the VCL (for example with `varnishreload`) loads the new data set before the old one is released. A later `start` outside `vcl_init` replaces the data set as `reload` does, with the settings the data set was loaded with, and requests already running keep the data set they started with, so settings take effect at a `start` in `vcl_init`. A VCL that uses the module without calling `start`, such as a labelled VCL whose top VCL calls it, uses the data set of the VCL that called `start` most recently when it first matches, and keeps that data set until it is discarded. So when the top VCL is reloaded with a new data file, reload the labelled VCL too. Such a VCL joins values with its own delimiter if it set one more recently than the VCL whose data set it uses. Settings belong to the VCL that makes them, so a labelled VCL's settings do not reach its top VCL. The settings are copied when they are made, so a value built from an expression keeps its value. Settings are for `vcl_init`: one changed in request code applies to every request of the VCL from then on, and the VCL keeps a copy of each different value set, for as long as it is loaded.

#### Matching

Matching can be done is two ways.

##### User-Agent match

To get properties using the device's User-Agent use:

```
sub vcl_deliver {
    # This sets resp.http.X-IsMobile to "True"/"False".
    set resp.http.X-IsMobile = fiftyonedegrees.match_single(req.http.user-agent, "IsMobile");
}
```

##### Multiple HTTP header matches

To get properties from all the relevant HTTP headers from the device use:

```
sub vcl_deliver {
    # This sets resp.http.X-IsMobile to "True"/"False".
    set resp.http.X-IsMobile = fiftyonedegrees.match_all("IsMobile");
}
```

##### User-Agent Client Hints

To enable Client Hint matching, add the ``set_resp_headers`` to the ``vcl_deliver`` block. This adds the ``Accept-CH`` header to the response if
it is supported by the browser. The Client Hint headers sent by the browser
are then automatically used by the ``match_all`` method. Only ``vcl_deliver`` and
``vcl_synth`` have a response to the client, so in any other method, ``vcl_recv``
included, ``set_resp_headers`` sets nothing and logs a ``VCL_Error`` record,
and the request carries on. In ``vcl_init``, where there is no log, it writes
the message to standard error.

```
sub vcl_deliver {
    # Enable client-hints
    fiftyonedegrees.set_resp_headers();
    # Use the match_all as above.
    set resp.http.X-IsMobile = fiftyonedegrees.match_all("IsMobile");
}
```

Each header ``set_resp_headers`` sets is one line, built as the
[Set Headers element](https://github.com/51Degrees/specifications/blob/main/pipeline-specification/pipeline-elements/set-headers-element.md)
of the Pipeline specification describes. The value starts with any values the
response already has for the header, in their order. The values the data file
gives for the header follow, split at their commas, with each part added once
and without the spaces or tabs around it. A value of ``Unknown`` adds nothing,
and when nothing is added the response keeps the header as it was. So for
Chrome, a response with ``Accept-CH: existing`` gets
``Accept-CH: existing,Sec-CH-UA,Sec-CH-UA-Full-Version-List,...``.

##### Output format

The value of the header is set to a comma separated list of values (comma delimited is the default behavior, but the delimiter can be set explicitly with ``set_delimiter``), these are in the same order the properties are listed in the config file. So setting a header with the line:

```
set resp.http.X-Device = fiftyonedegrees.match_all("HardwareName,BrowserName,PlatformName");
```

will give a header named ``X-Device`` with a value like ``Desktop,Firefox,Ubuntu``. Alternatively, headers can be set individually like:

```
set resp.http.X-HardwareName = fiftyonedegrees.match_all("HardwareName");
set resp.http.X-BrowserName = fiftyonedegrees.match_all("BrowserName");
set resp.http.X-PlatformName = fiftyonedegrees.match_all("PlatformName");
```

giving three separate headers.

## Example

After the build, in the build folder, write the examples with the paths of the free data files filled in. This downloads the data files if they are missing, and writes each example to `examples-run`, in place of what was there.

```
$ make examples-run
```

Start Varnish with one of them, from the same folder, loading the modules from the build folders. With Vinyl Cache the command is `vinyld`.

```
$ varnishd -f $PWD/examples-run/hash/gettingStarted.vcl -a localhost:8080 -p vmod_path=$PWD/src/dd/.libs:$PWD/src/ipi/.libs -d
```

Then, type `start` to launch the worker process.

The examples pass requests to a web server at 127.0.0.1 port 80. To use another, name it when writing them, for example `make examples-run _51DEGREES_EXAMPLE_PORT=8000`, and `_51DEGREES_EXAMPLE_HOST` names the host. `make check` writes them again, with the default unless it is given the same names.

In a Linux environment, the headers can be viewed with the command:

```
$ curl localhost:8080 -I -A "Mozilla/5.0 (iPhone; CPU iPhone OS 11_2 like Mac OS X) AppleWebKit/604.4.7 (KHTML, like Gecko) Mobile/15C114"
```

which, with a web server at 127.0.0.1 port 80, gives the following response:

```
HTTP/1.1 200 OK
...
X-IsMobile: True
...
```

With no web server there, the status line is `HTTP/1.1 503 Backend fetch failed`, and the headers the example sets are the same.

## Device detection functions

These are the functions of the `fiftyonedegrees` module which find a device. They all return a string, and the properties are a comma separated list, such as `"IsMobile, PlatformName"`. Spaces and tabs around a name are not part of it, and any other character, such as a pipe, is. An empty name gives `N/A` in its place. A list that is not set, such as a header the request does not have, gives `N/A`.

| Function | Evidence it uses |
| --- | --- |
| `match_all(properties)` | All the headers the data file uses, query arguments and cookies. A query argument with the name of a header takes the place of that header, and a cookie or query argument named after a property with the prefix `51D_`, such as `51D_ScreenPixelsWidth`, overrides that property. A [Web Bot Auth](#web-bot-auth) signature makes `IsCrawler` `True`. |
| `match_single(userAgent, properties)` | The User-Agent given. A [Web Bot Auth](#web-bot-auth) signature in the request makes `IsCrawler` `True`. |
| `match_ua_client_hints(properties, userAgent)` | The `User-Agent` and `Sec-CH-UA-*` headers alone, along with query arguments and overrides. The optional second argument gives a User-Agent to use in place of the one in the request. A [Web Bot Auth](#web-bot-auth) signature makes `IsCrawler` `True`. |
| `get_javascript_all(property)` | As `match_all`, returning the JavaScript in the property. |
| `get_javascript_single(userAgent, property)` | As `match_single`, returning the JavaScript in the property. |

Each of them also gives the [AgentSignature properties](#agentsignature-properties), which come from the request's headers and not from the data file.

### Required properties

`set_properties` in `vcl_init` names the properties to load, and with no call every property in the data file is loaded. Naming only the ones needed makes each match faster and reduces memory use. Match metrics do not need to be named.

### Match metrics

Other than device properties, the metrics of a match can be requested in the same way. They are `Drift`, `Difference`, `Method`, `MatchedNodes`, `UserAgents`, `DeviceId` and `Iterations`.

```
set resp.http.x-metrics = fiftyonedegrees.match_all("Drift,Difference,Method,MatchedNodes,DeviceId,UserAgents");
```

### Output format

The result has the values in the same order as the properties, separated by a comma, or by what `set_delimiter` sets. A property with several values has them separated by a pipe. A property which is not available gives `N/A`.

```
set req.http.x-device = fiftyonedegrees.match_all("HardwareName,BrowserName,PlatformName");
```

gives a header like `x-device: Desktop,Firefox,Ubuntu`.

### Header length limit

A single header such as `User-Agent`, or a pseudo header (several headers read as one), is ignored if it is over 500 bytes. Detection carries on with the rest of the evidence, and the response is otherwise unaffected. If no other evidence is usable, the values are empty, as for any request with no match, with `Method` as `NONE` and `DeviceId` as `0-0-0-0`. `match_single` only takes the `User-Agent`, so it gives those empty values over the limit whatever other headers are sent. No VCL function raises the limit.

### Web Bot Auth

A request that carries a Web Bot Auth signature says it was sent by an automated agent, so `match_all`, `match_ua_client_hints`, and `match_single` give `IsCrawler` as `True` for it, whatever `User-Agent` they read.

A request carries one when it has all of these, as section 5.2 of [draft-ietf-webbotauth-httpsig-protocol-01](https://datatracker.ietf.org/doc/html/draft-ietf-webbotauth-httpsig-protocol-01#section-5.2) and [RFC 9421](https://www.rfc-editor.org/rfc/rfc9421.html) have it:

- both a `Signature` and a `Signature-Input` header
- a member of `Signature-Input` that is an Inner List (RFC 9421 section 4.1)
- with the parameter `tag` set to the string `"web-bot-auth"` (RFC 9421 section 2.3)
- and a member of `Signature` with the same label whose value is a Byte Sequence (RFC 9421 section 4.2)

Both headers are read as RFC 8941 dictionaries. A header sent on more than one line is read as one header, with its lines joined by a comma and a space. A signature header with no value is read as if it weren't sent. It doesn't matter whether the signature would verify.

A request is left as Device Detection finds it when the request has only one of the two headers, has a header that can't be read, carries signatures with another tag or none, has a tagged `Signature-Input` member that isn't an Inner List, has a `tag` written as a Token rather than a string, has a `Signature` member for the tagged label that isn't a Byte Sequence, or has a `Signature-Agent` header alone. Headers are read from the request and never from query arguments. `IsCrawler` is `True` for a signed request even when the data file doesn't have the property, as with the Lite file, or when `set_properties` leaves the property out. The signature belongs to the request, so `match_single` gives `True` too, whatever User-Agent it is given.

#### AgentSignature properties

The `AgentSignature` properties say what a request's headers tell about its signature. Ask for them by name, in any letter case, in the same way as a device property. They work with every data file, the Lite file included, and they work for a request with no `User-Agent`.

```
set resp.http.x-agent = fiftyonedegrees.match_all("AgentSignature,AgentSignatureReason,AgentSignatureAgent");
```

gives a header such as `x-agent: Unverified,DirectoryUnavailable,https://signature-agent.example`.

| Property | Value |
| --- | --- |
| `AgentSignature` | `Absent`, `Invalid`, or `Unverified`. Always has a value. |
| `AgentSignatureReason` | Why, as one of the reasons below. Always has a value. |
| `AgentSignatureAgent` | The agent, as the `Signature-Agent` header names it. |
| `AgentSignatureKeyId` | The `keyid` of the signature. |
| `AgentSignatureAlgorithm` | The `alg` of the signature. |
| `AgentSignatureCreated` | When the signature was made, such as `2025-01-01T00:00:00+00:00`. |
| `AgentSignatureExpires` | When the signature expires, in the same form. |
| `AgentSignatureNonce` | The `nonce` of the signature. |
| `AgentSignaturePurpose`, `AgentSignatureName`, `AgentSignatureProductToken`, `AgentSignatureCardUrl` | Never have a value here, as they come from documents the module does not fetch. |

| `AgentSignature` | `AgentSignatureReason` |
| --- | --- |
| `Absent` | `NoSignature` |
| `Invalid` | `Malformed`, `TagMismatch`, `MissingParameter`, `NotYetValid`, `Expired`, `UnboundSignature` |
| `Unverified` | `NoAgent`, `InlineDirectory`, `ComponentUnavailable`, `BaseTooLarge`, `DirectoryUnavailable` |

The module doesn't verify a signature, fetch a key directory, or make a network call, so a signature that passes every check of the headers gives `Unverified` with the reason `DirectoryUnavailable`. The specification defines that reason as "The key directory could not be fetched or could not be read", and the module fetches no key directory. `BaseTooLarge` means that the text the signature covers would be more than 64 KB, so it wasn't checked. The [reason codes](https://github.com/51Degrees/specifications/blob/main/pipeline-specification/pipeline-elements/agent-signature-element.md#reason-codes) table defines the other reasons.

A property with no value gives `N/A`, as any property that isn't available does. The specification's message for why goes to the Varnish log as a `Debug` record, which `varnishd -p vsl_mask=+Debug` turns on. `get_javascript_all` and `get_javascript_single` give their usual comment in its place.

A `set_properties` list can name these properties but doesn't need to. When the list names no property that the data file has, no property of the data file is loaded.

#### Web Bot Auth settings

Set these in `vcl_init` before `start`. A value that can't be used stops the VCL from loading and gives a message that names the setting.

| Function | Default | Value |
| --- | --- | --- |
| `set_web_bot_auth_clock_skew(seconds)` | `60` | The seconds that `created` can be ahead of this server's clock, and `expires` behind it. From 0 to 31536000, which is 365 days. |
| `set_web_bot_auth_max_lifetime(seconds)` | `0` | The longest time from `created` to `expires`. A longer one gives `Expired`. From 0 to 31536000, where 0 is no limit. |
| `set_web_bot_auth_older_signature_agent(allow)` | `"YES"` | Whether a `Signature-Agent` header that is one quoted string, as earlier drafts had it, is read. `"YES"` or `"NO"`. |

```
sub vcl_init {
    fiftyonedegrees.set_web_bot_auth_clock_skew(30);
    fiftyonedegrees.set_web_bot_auth_max_lifetime(86400);
    fiftyonedegrees.set_web_bot_auth_older_signature_agent("NO");
    fiftyonedegrees.start("/home/51Degrees/data/51Degrees.dat");
}
```

#### What is read from the request

The `Signature`, `Signature-Input`, and `Signature-Agent` headers are read from `req` as VCL has left them. The `Host` header, the method, the path, and the query are the ones the request arrived with, whatever VCL has set since. When the request line has a full address, such as `GET http://example.com/a HTTP/1.1`, Varnish puts its host in `Host` before any VCL runs. An ESI include counts as part of the request for its page.

The scheme is the connection's scheme, and no header such as `X-Forwarded-Proto` changes it. A connection that Varnish takes TLS on is `https`. A connection with the PROXY protocol has the scheme its PROXY header gives, and has no scheme where that header says nothing of TLS. Any other connection is `http`. A signature that covers `@scheme` or `@target-uri` gives `ComponentUnavailable` where the scheme isn't known.

There's no `req` in `vcl_backend_fetch` and the other backend methods, so the headers and the request line are read from `bereq`, which Varnish copies from `req`. The scheme isn't known there. Every match function gives the signature's values there, and `match_single` also gives the values of the User-Agent it is given. `match_all` and `match_ua_client_hints` read no other evidence there.

`evidence_used` lists the headers that change these answers, which are `Signature`, `Signature-Input`, `Signature-Agent`, and `Host`. It lists the ones the request has, when the request has a `Signature` or a `Signature-Input` header.

When a cached response depends on these properties or on `IsCrawler`, add the values it depends on to the hash, so each answer has a cached response of its own:

```
sub vcl_recv {
    set req.http.x-agent = fiftyonedegrees.match_all("IsCrawler,AgentSignature,AgentSignatureReason");
}

sub vcl_hash {
    hash_data(req.http.x-agent);
}
```

Use these values for this, and not a `Vary` header that names the signature headers.

### Passing values to the backend

A header set on `req` in `vcl_recv` goes to the backend along with the request, as the header from `match_all` above does. Set it on `resp` in `vcl_deliver` to send it to the client. If the backend's response depends on the header and Varnish caches it, add the header to the hash with `hash_data` in `vcl_hash`.

### Serving the JavaScript

Some evidence is only known to the browser, such as the width of the screen. The JavaScript properties hold a script which gets that evidence and sets a cookie, for `match_all` to read on the next request. Serve one from `vcl_synth`:

```
sub vcl_recv {
	if (req.url == "/51D.js") {
		return (synth(200));
	}
}

sub vcl_synth {
	if (req.url == "/51D.js") {
		set resp.http.Content-Type = "application/x-javascript";
		set resp.body = fiftyonedegrees.get_javascript_all("ScreenPixelsWidthJavascript");
		return (deliver);
	}
}
```

If the property is not available, the result is a JavaScript comment, so a page loading it does not get a syntax error. The script is written to the workspace, so a script larger than the remaining workspace gives the comment too, along with a message in the log. In that case raise the `workspace_client` parameter.

## Examples

All the examples are in the `examples` folder. Device detection examples are in `hash`, IP Intelligence examples are in `ipi`, and examples using both are in `mixed`.

| Example | What it shows |
| --- | --- |
| `hash/gettingStarted.vcl` | `match_single` |
| `hash/matchAll.vcl` | `match_all` |
| `hash/clientHints.vcl` | User-Agent Client Hints |
| `hash/config.vcl` | Configuration, such as drift and difference |
| `hash/metadata.vcl` | Information about the data file |
| `hash/matchMetrics.vcl` | The metrics of a match |
| `hash/matchQuery.vcl` | Evidence from the query string |
| `hash/responseHeaders/responseHeader.vcl` | Asking a browser for User-Agent Client Hints with `set_resp_headers` |
| `hash/jsExample` | Serving the JavaScript and using what it sends back |
| `ipi/gettingStarted.vcl` | IP Intelligence on its own |
| `mixed/gettingStarted.vcl` | Both modules for the same request |
| `curl` | Sending evidence with cURL, with a Docker image |

`make examples-run` writes each of them to `examples-run` with the paths of the free data files filled in, so they run as they are, as the [Example](#example) section shows. `make check` runs each of them, apart from the browser side of `hash/jsExample`. The integration tests (`ci/run-integration-tests.ps1`) check the browser side in Chrome and Firefox with the `ModuleJavaScript` tests of the shared browser test suite, [selenium-api-tests](https://github.com/51Degrees/selenium-api-tests), which they check out beside this repository. They give the suite the page's address in `_51DEGREES_EXAMPLE_URL`. That suite finds and starts the browsers and their drivers.

## Tests

| Command | What it does |
| --- | --- |
| `make check` | Runs the tests of both modules and each example. The `test` version is needed. |
| `make mem-check` | Builds both modules with the address and undefined behaviour sanitizers, then runs the same tests. A test fails at the first undefined behaviour. |
| `tests/performance` | Measures the clock time of each request through Varnish, with each request making one detection. Run `cmake ..` and `cmake --build .` in a `build` folder there, then `./runPerf.sh ipi /path/to/repository` for IP Intelligence, or `./runPerf.sh hash /path/to/repository` for Device Detection, where the folder is the one the modules were built in. The names below choose its files. It needs `cmake`, `libapr1-dev` and `libaprutil1-dev`, and writes `results.json`. The names the last release's script read, `ENGINE`, `BUILD_PATH`, `DATA_FILE`, `EVIDENCE`, `AB`, `CONCURRENCY` and `PASSES_PER_WORKER`, still work, with a warning, apart from `EVIDENCE` for IP Intelligence, as the test sends the addresses of `cxx/data/ip-intelligence/evidence.yml`. |

### Names the tests read

The tests read these names from the environment, and `make check` also takes the first two on its command line. The modules read none, as each VCL names its data file.

| Name | What it holds |
| --- | --- |
| `_51DEGREES_DD_PATH` | The path of the Device Detection data file, for `make check` and the performance test. |
| `_51DEGREES_IPI_PATH` | The path of the IP Intelligence data file, for `make check` and the performance test. |
| `_51DEGREES_EVIDENCE_YAML` | The path of the YAML evidence file whose records the Device Detection performance test sends. |

With a name not set, `make check` uses the file `configure` was given. The performance test then uses the licensed data files in `cxx/data`, `device-detection/TAC-HashV41.hash` for Device Detection and `ip-intelligence/51Degrees-EnterpriseIpiV41.ipi` for IP Intelligence, with the free evidence file. It fails when its data file is missing or empty, and prints the file's path and the tier of the data set it loaded. It also fails unless that tier is TAC, Enterprise or IPIV4Enterprise. CI needs the secrets that [ci/README.md](ci/README.md) lists.

`make check` still reads `51DEGREES_DD_PATH` and `51DEGREES_IPI_PATH`, the names earlier releases used, and warns with the name to use instead. Where both are set, the `_51DEGREES_` name is used. The earlier names will be removed in a future release.

## IP Intelligence

The `fiftyonedegrees_ipi` module looks up an IP address and returns the properties of the network it belongs to. It is a separate module because IP Intelligence needs the common C code compiled differently from Device Detection, so one library cannot hold both. `make install` installs both modules, and each VCL imports the ones it uses.

### Data files

The module reads version 4.6 data files. A data file of another version is refused when the VCL loads.

| Data file | Where to get it | Properties |
| --- | --- | --- |
| ASN | `sh cxx/data/get-data-files.sh 51Degrees-IPIV4AsnIpiV41.ipi` downloads it to `cxx/data/ip-intelligence/51Degrees-IPIV4AsnIpiV41.ipi` | `AsnName` and `Asn` |
| Lite | `sh cxx/data/get-data-files.sh 51Degrees-LiteV41.ipi` downloads it to `cxx/data/ip-intelligence/51Degrees-LiteV41.ipi` | `RegisteredName`, `RegisteredCountry` and `RegisteredOwner` |
| Enterprise | See the [data file options](https://51degrees.com/pricing?utm_source=github&utm_medium=readme&utm_campaign=51degrees-varnish&utm_content=readme.md&utm_term=ip-intelligence-data-files) | Many more, such as `Country`, `Latitude` and `Longitude` |

### The VCL file

```
import fiftyonedegrees_ipi;

sub vcl_init {
	fiftyonedegrees_ipi.set_properties("AsnName,Asn");
	fiftyonedegrees_ipi.start("/path/to/51Degrees-IPIV4AsnIpiV41.ipi");
}

sub vcl_recv {
	set req.http.x-asn = fiftyonedegrees_ipi.match("AsnName");
}
```

| Function | What it does |
| --- | --- |
| `start(filePath)` | Loads the data file. If the file cannot be used the VCL does not load, and Varnish carries on with the VCL it had. |
| `reload(filePath)` | Reloads the data, from the original file if no path is given. If that fails the data already loaded stays in use. |
| `match(properties, ip)` | Returns the values of the comma separated properties for an IP address. Every character between the commas is part of a name, spaces included. |
| `set_properties(properties)` | Before `start`, sets the properties to load. Loading only the ones needed reduces memory use and makes each match faster. With the default profile only what they read is held in memory. By default all of them are loaded. |
| `set_delimiter(delimiter)` | Before `start`, sets what separates the values of different properties. By default this is a comma. |
| `set_performance_profile(profile)` | Before `start`, sets how much of the data is held in memory, one of `DEFAULT`, `IN_MEMORY`, `HIGH_PERFORMANCE`, `LOW_MEMORY` or `BALANCED`. By default `DEFAULT` is used, which is `HIGH_PERFORMANCE`, as [Performance profile](#performance-profile) explains. |
| `set_max_concurrency(concurrency)` | Before `start`, sets the maximum number of expected concurrent requests. |
| `get_dataset_name()`, `get_dataset_format()`, `get_dataset_published_date()` | Describe the data file loaded. |

### Performance profile

With no profile set, or with `DEFAULT`, the module uses `HIGH_PERFORMANCE`. It holds in memory only what the properties named with `set_properties` read, being the graphs and profiles of their components and their values, so a match of those properties reads nothing from the data file. With no properties named it holds the whole data file in memory, so name only the ones you use. `BALANCED` holds the same whatever is named, and reads values and profiles through caches. `LOW_MEMORY` reads them from the file. A name that is not a profile is logged, and `DEFAULT` is used.

How much `HIGH_PERFORMANCE` holds depends on the components of the properties named. The location properties, such as `Country`, `Latitude` and `Longitude`, share one large component, so naming any of them holds most of it. These measurements used the Enterprise data file of 19 November 2026 and the 20,000 addresses in the [data repository](https://github.com/51Degrees/data/blob/main/ip-intelligence/evidence.csv). Memory is that of the Varnish 7.1.1 child process once the file had loaded, which is 6 MB with no data file. The time is the middle of five alternating rounds of 400,000 lookups on one thread, reading the text of each value, with the C library's [performance example](https://github.com/51Degrees/51degrees-cxx/blob/178371ac8d5dec71e625fcdcb833d1dcd1ce3480/examples/ipi/C/IpIntelligence/Performance.c).

| Properties named | Memory, `HIGH_PERFORMANCE` | Memory, `BALANCED` | Time a lookup, `HIGH_PERFORMANCE` | Time a lookup, `BALANCED` |
| --- | ---: | ---: | ---: | ---: |
| `Asn` and `AsnName` | 114 MB | 2,193 MB | 2.46 µs | 2.89 µs |
| `RegisteredName`, `RegisteredCountry` and `RegisteredOwner` | 835 MB | 2,193 MB | Not measured | Not measured |
| `Country`, `Latitude` and `Longitude` | 4,480 MB | 2,193 MB | 4.85 µs | 5.48 µs |
| None | 6,324 MB | 2,193 MB | Not measured | Not measured |

Where memory is short and location properties are needed, `BALANCED` holds less, for slower lookups.

This is the IP Intelligence module's default only. The Device Detection module's `DEFAULT` profile is `BALANCED`.

### Choosing the address

With no second argument `match` looks up `client.ip`. When Varnish sits behind a proxy or a load balancer, pass the address to use instead, for example `fiftyonedegrees_ipi.match("AsnName", req.http.X-Real-IP)`.

Pass one address. The value is read only when all of it is one IPv4 or IPv6 address, which may have a port, as in `212.58.224.22:80` or `[2001:db8::1]:80`, as the [IP Intelligence specification](https://github.com/51Degrees/specifications/blob/main/ip-intelligence-specification/pipeline-elements/ip-intelligence-on-premise.md#reading-the-client-ip-value) says. Anything else gives `N/A`, such as a list like the value of `X-Forwarded-For`, a prefix length like `/24`, or text after the address. The first address in a list is not always one you can trust, so choose the address in VCL.

### Values

Each value takes the form `"value":weight`, where the weight is a number between 0 and 1 showing the confidence in the value. A property with several values has them separated by a pipe. The double quotes are escaped with a backslash, so the string can be used as a header value, in the same way as the [NGINX module](https://github.com/51Degrees/51degrees-nginx). For example, `fiftyonedegrees_ipi.match("AsnName,Asn", "212.58.224.22")` returns `\"BBC\":1,\"AS2818\":1` with the ASN data file.

`N/A` is returned in place of a value when the property was not loaded, the property has no value, or there is no address to read. None of these is logged. An address that is missing, empty or not one address is not an error, as the specification says. A failure in the lookup itself, or in reading a value, is logged as a `VCL_Error` record. Either way the request carries on. If the values do not fit in the workspace, the result is not set.

## History

This repository was renamed from `device-detection-varnish` and continues that work. The old address redirects here, and the repository retains its history, stars, and issues.

## Find out more

- [Device Detection](https://51degrees.com/device-detection?utm_source=github&utm_medium=readme&utm_campaign=51degrees-varnish&utm_content=readme.md&utm_term=find-out-more)
- [IP Intelligence](https://51degrees.com/ip-intelligence?utm_source=github&utm_medium=readme&utm_campaign=51degrees-varnish&utm_content=readme.md&utm_term=find-out-more)
- [Documentation](https://51degrees.com/documentation/index.html?utm_source=github&utm_medium=readme&utm_campaign=51degrees-varnish&utm_content=readme.md&utm_term=find-out-more)
- https://github.com/51Degrees/51degrees-cxx

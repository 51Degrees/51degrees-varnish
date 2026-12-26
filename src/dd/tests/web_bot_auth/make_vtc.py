#
# This Original Work is copyright of 51 Degrees Mobile Experts Limited.
# Copyright 2026 51 Degrees Mobile Experts Limited, 5 Charlotte Close,
# Caversham, Reading, Berkshire, United Kingdom RG4 7BY.
#
# This Original Work is licensed under the European Union Public Licence (EUPL) 
# v.1.2 and is subject to its terms as set out below.
#
# If a copy of the EUPL was not distributed with this file, You can obtain
# one at https://opensource.org/licenses/EUPL-1.2.
#
# The 'Compatible Licences' set out in the Appendix to the EUPL (as may be
# amended by the European Commission) shall be deemed incompatible for
# the purposes of the Work and the provisions of the compatibility
# clause in Article 5 of the EUPL shall not apply.
# 
# If using the Work as, or as part of, a network application, by 
# including the attribution notice(s) required under Article 5 of the EUPL
# in the end user terms of the application under an appropriate heading, 
# such notice(s) shall fulfill the requirements of that article.
#

"""Writes the web_bot_auth_corpus_<n>.vtc tests from corpus.json.

corpus.json holds requests and, in setsIsCrawler, whether each carries a Web
Bot Auth signature under RFC 9421 and section 5.2 of
draft-ietf-webbotauth-httpsig-protocol-01. In module it holds the
AgentSignature properties the headers alone give, where null is no value. Each
test sends its requests through Varnish and expects match_all,
match_ua_client_hints, and match_single to read IsCrawler as True where
setsIsCrawler is true, and as the same request with no signature headers reads
otherwise. It expects all three to give the AgentSignature properties in module.

A header value can hold a time, such as <now-300> for 300 seconds before the
test, and <a*66000> for the letter a 66000 times. The VCL replaces them before
the module reads the headers.

Run it from this folder after changing the corpus:

    python3 make_vtc.py
"""

import glob
import json
import os
import re
import urllib.parse

HERE = os.path.dirname(os.path.abspath(__file__))

# The requests in one test. varnishtest stops a test whose log is over 1 MB.
CASES_IN_A_TEST = 35


def license_text():
    """The license at the top of this file, which the test carries too."""
    with open(os.path.abspath(__file__), encoding="utf-8") as f:
        lines = f.read().splitlines()
    return "\n".join(lines[:lines.index("", 1)])


def header(name, value):
    """A -hdr argument. vtc reads {} as a string with no escapes."""
    if "{" in value or "}" in value:
        raise ValueError("A header value cannot hold a brace: " + value)
    return "\t\t-hdr {%s: %s}" % (name, value)


# The properties read, and the response header each is put in.
PROPERTIES = {
    "AgentSignature": "wba-status",
    "AgentSignatureReason": "wba-reason",
    "AgentSignatureAgent": "wba-agent",
    "AgentSignatureKeyId": "wba-key-id",
    "AgentSignatureAlgorithm": "wba-algorithm",
    "AgentSignatureCreated": "wba-created",
    "AgentSignatureExpires": "wba-expires",
    "AgentSignatureNonce": "wba-nonce",
}

# What the module gives for a property with no value.
NO_VALUE = "N/A"


def times(cases):
    """Every time a header value of the cases holds, in seconds from now."""
    found = set()
    for case in cases:
        for _, value in case["headers"]:
            found.update(re.findall(r"<now([+-]\d+)>", value))
    return sorted(found, key=int)


def write_times(cases):
    """The shell command that writes the VCL which puts each time in place.

    Varnish 6.0 and 9.1 have no function in common that gives the time as a
    number, so the shell writes it.
    """
    out = ["shell {", "\tnow=$(date +%s)", "\t{"]
    out.append('\t\techo "sub replace_times {"')
    for offset in times(cases):
        sign, seconds = offset[0], offset[1:]
        out.append('\t\techo "set req.http.signature-input = regsuball('
                   'req.http.signature-input, \\"<now[%s]%s>\\", '
                   '\\"$((now %s %s))\\");"' % (sign, seconds, sign, seconds))
    out.append('\t\techo "}"')
    out.append('\t} > "${tmpdir}/times.vcl"')
    out.append("}")
    return out


def replacements():
    """The VCL that replaces what a header value holds the place of."""
    out = ["\tsub vcl_recv {"]
    out.append("\t\t# Newer versions of varnishtest add this User-Agent to a request that")
    out.append("\t\t# gives none.")
    out.append('\t\tif (req.http.user-agent == "c1") {')
    out.append("\t\t\tunset req.http.user-agent;")
    out.append("\t\t}")
    out.append('\t\tif (req.http.signature-input ~ "<now") {')
    out.append("\t\t\tcall replace_times;")
    out.append("\t\t}")
    out.append('\t\tif (req.http.signature-input ~ "<a[*]66000>") {')
    out.append('\t\t\tset req.http.x-long = "%s";' % ("a" * 66))
    for _ in range(3):
        out.append('\t\t\tset req.http.x-long = regsuball('
                   'req.http.x-long, "a", "%s");' % ("a" * 10))
    out.append('\t\t\tset req.http.signature-input = regsub('
               'req.http.signature-input, "<a[*]66000>", req.http.x-long);')
    out.append("\t\t\tunset req.http.x-long;")
    out.append("\t\t}")
    out.append("\t}")
    return out


def write_test(cases, number):
    """The test that sends the cases, as text."""
    out = [license_text(), ""]
    out.append('varnishtest "A request reads IsCrawler and the AgentSignature '
               'properties as web_bot_auth/corpus.json has them, part %d"' % number)
    out.append("")
    out.append("# Written by web_bot_auth/make_vtc.py from web_bot_auth/corpus.json.")
    out.append("# Change those, not this file.")
    out.append("")
    out.append("server s1 -repeat %d {" % len(cases))
    out.append("\trxreq")
    out.append("\ttxresp")
    out.append("} -start")
    out.append("")
    out += write_times(cases)
    out.append("")
    out.append("# The longest header needs more workspace than the default.")
    out.append('${vcache} v1 -arg "-p workspace_client=2m" -vcl+backend {')
    out.append('\tinclude "${tmpdir}/times.vcl";')
    out.append('\timport fiftyonedegrees from "${vmod_topbuild}/src/dd/.libs/libvmod_fiftyonedegrees.so";')
    out.append("")
    out.append("\tsub vcl_init {")
    out.append('\t\tfiftyonedegrees.start("${vmod_fod_datafile}");')
    out.append("\t}")
    out.append("")
    out += replacements()
    out.append("")
    out.append("\tsub vcl_deliver {")
    out.append('\t\tset resp.http.all = fiftyonedegrees.match_all("IsCrawler");')
    out.append('\t\tset resp.http.hints = fiftyonedegrees.match_ua_client_hints("IsCrawler");')
    out.append('\t\tset resp.http.single = fiftyonedegrees.match_single(req.http.user-agent, "IsCrawler");')
    for name, header_name in PROPERTIES.items():
        out.append('\t\tset resp.http.%s = fiftyonedegrees.match_all("%s");'
                   % (header_name, name))
    out.append('\t\tset resp.http.hints-reason = fiftyonedegrees.match_ua_client_hints("AgentSignature,AgentSignatureReason");')
    out.append('\t\tset resp.http.single-reason = fiftyonedegrees.match_single(req.http.user-agent, "AgentSignature,AgentSignatureReason");')
    out.append("\t\t# What Device Detection gives for the same request with no")
    out.append("\t\t# signature headers.")
    out.append("\t\tunset req.http.signature;")
    out.append("\t\tunset req.http.signature-input;")
    out.append('\t\tset resp.http.dd = fiftyonedegrees.match_all("IsCrawler");')
    out.append("\t}")
    out.append("} -start")
    out.append("")
    out.append("client c1 {")
    for case in cases:
        url = case["path"]
        if case.get("query"):
            url += "?" + "&".join(
                "%s=%s" % (n, urllib.parse.quote(v, safe=""))
                for n, v in case["query"])
        out.append("\t# %s: %s" % (case["id"], case["about"]))
        args = ['\ttxreq -url "%s"' % url]
        args += [header(n, v) for n, v in case["headers"]]
        out.append(" \\\n".join(args))
        out.append("\trxresp")
        out.append("\texpect resp.status == 200")
        for lookup in ("all", "hints", "single"):
            if case["setsIsCrawler"]:
                out.append('\texpect resp.http.%s == "True"' % lookup)
            else:
                out.append("\texpect resp.http.%s == resp.http.dd" % lookup)
        for name, header_name in PROPERTIES.items():
            if name in case["module"]:
                value = case["module"][name]
                out.append("\texpect resp.http.%s == {%s}" % (
                    header_name, NO_VALUE if value is None else value))
        both = "%s,%s" % (case["module"]["AgentSignature"],
                          case["module"]["AgentSignatureReason"])
        for lookup in ("hints", "single"):
            out.append('\texpect resp.http.%s-reason == "%s"' % (lookup, both))
        out.append("")
    out[-1] = "} -run"
    return "\n".join(out) + "\n"


def main():
    with open(os.path.join(HERE, "corpus.json"), encoding="utf-8") as f:
        cases = json.load(f)["cases"]
    tests = os.path.dirname(HERE)
    for old in glob.glob(os.path.join(tests, "web_bot_auth_corpus_*.vtc")):
        os.remove(old)
    for start in range(0, len(cases), CASES_IN_A_TEST):
        number = start // CASES_IN_A_TEST + 1
        path = os.path.join(tests, "web_bot_auth_corpus_%d.vtc" % number)
        with open(path, "w", encoding="utf-8") as f:
            f.write(write_test(cases[start:start + CASES_IN_A_TEST], number))


if __name__ == "__main__":
    main()

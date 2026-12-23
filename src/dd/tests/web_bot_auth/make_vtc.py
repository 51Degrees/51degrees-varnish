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

"""Writes web_bot_auth_corpus.vtc from corpus.json.

corpus.json holds requests and, in setsIsCrawler, whether each carries a Web
Bot Auth signature under RFC 9421 and section 5.2 of
draft-ietf-webbotauth-httpsig-protocol-01. In dotnet it holds what the .NET
agent signature element gives for the same headers. The test sends each
request through Varnish and expects match_all, match_ua_client_hints and
match_single to read IsCrawler as True where setsIsCrawler is true, and as
the same request with no signature headers reads otherwise.

Run it from this folder after changing the corpus:

    python3 make_vtc.py > ../web_bot_auth_corpus.vtc
"""

import json
import os
import sys
import urllib.parse

HERE = os.path.dirname(os.path.abspath(__file__))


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


def main():
    with open(os.path.join(HERE, "corpus.json"), encoding="utf-8") as f:
        corpus = json.load(f)
    cases = corpus["cases"]
    out = [license_text(), ""]
    out.append('varnishtest "A request reads IsCrawler True for each case in '
               'web_bot_auth/corpus.json that counts"')
    out.append("")
    out.append("# Written by web_bot_auth/make_vtc.py from web_bot_auth/corpus.json.")
    out.append("# Change those, not this file.")
    out.append("")
    out.append("server s1 -repeat %d {" % len(cases))
    out.append("\trxreq")
    out.append("\ttxresp")
    out.append("} -start")
    out.append("")
    out.append("${vcache} v1 -vcl+backend {")
    out.append('\timport fiftyonedegrees from "${vmod_topbuild}/src/dd/.libs/libvmod_fiftyonedegrees.so";')
    out.append("")
    out.append("\tsub vcl_init {")
    out.append('\t\tfiftyonedegrees.start("${vmod_fod_datafile}");')
    out.append("\t}")
    out.append("\tsub vcl_deliver {")
    out.append('\t\tset resp.http.all = fiftyonedegrees.match_all("IsCrawler");')
    out.append('\t\tset resp.http.hints = fiftyonedegrees.match_ua_client_hints("IsCrawler");')
    out.append('\t\tset resp.http.single = fiftyonedegrees.match_single(req.http.user-agent, "IsCrawler");')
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
        out.append("\t# %s: %s .NET gives %s, %s." % (
            case["id"], case["about"],
            case["dotnet"]["agentSignature"], case["dotnet"]["reason"]))
        if "setsIsCrawler" in case["dotnet"]:
            out.append("\t# The .NET element differs here, and sets IsCrawler %s."
                       % case["dotnet"]["setsIsCrawler"])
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
        out.append("")
    out[-1] = "} -run"
    sys.stdout.write("\n".join(out) + "\n")


if __name__ == "__main__":
    main()

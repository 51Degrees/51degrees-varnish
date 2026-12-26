..
.. NB:  This file is machine generated, DO NOT EDIT!
..
.. Edit ./vmod_fiftyonedegrees.vcc and run make instead
..


:tocdepth: 1

.. _vmod_fiftyonedegrees(3):

======================================================
VMOD fiftyonedegrees - 51Degrees Device Detection VMOD
======================================================

SYNOPSIS
========

.. parsed-literal::

  import fiftyonedegrees [as name] [from "path"]
  
  :ref:`fiftyonedegrees.start()`
   
  :ref:`fiftyonedegrees.reload()`
   
  :ref:`fiftyonedegrees.match_all()`
   
  :ref:`fiftyonedegrees.match_single()`
   
  :ref:`fiftyonedegrees.match_ua_client_hints()`
   
  :ref:`fiftyonedegrees.get_javascript_all()`
   
  :ref:`fiftyonedegrees.get_javascript_single()`
   
  :ref:`fiftyonedegrees.evidence_used()`
   
  :ref:`fiftyonedegrees.set_resp_headers()`
   
  :ref:`fiftyonedegrees.set_properties()`
   
  :ref:`fiftyonedegrees.set_web_bot_auth_clock_skew()`
   
  :ref:`fiftyonedegrees.set_web_bot_auth_max_lifetime()`
   
  :ref:`fiftyonedegrees.set_web_bot_auth_older_signature_agent()`
   
  :ref:`fiftyonedegrees.set_delimiter()`
   
  :ref:`fiftyonedegrees.set_performance_profile()`
   
  :ref:`fiftyonedegrees.set_drift()`
   
  :ref:`fiftyonedegrees.set_difference()`
   
  :ref:`fiftyonedegrees.set_max_concurrency()`
   
  :ref:`fiftyonedegrees.set_allow_unmatched()`
   
  :ref:`fiftyonedegrees.set_use_performance_graph()`
   
  :ref:`fiftyonedegrees.set_use_predictive_graph()`
   
  :ref:`fiftyonedegrees.get_dataset_name()`
   
  :ref:`fiftyonedegrees.get_dataset_format()`
   
  :ref:`fiftyonedegrees.get_dataset_published_date()`
   
DESCRIPTION
===========

Prototype 51Degrees device detection module for Varnish 6.0

Implements the 51Degrees match functionality as a VMOD.
Initialise the data set with
fiftyonedegrees.start(datafilepath),
then get a match property from a requesting device with
fiftyonedegrees.match_*(propertyname).

.. _fiftyonedegrees.start():

VOID start(STRING filePath)
---------------------------

Return value
	VOID
Description
	Initialises the 51Degrees resource manager with the data file path
	provided. If the file cannot be used, in vcl_init the VCL does not
	load and Varnish carries on with the VCL it had. Outside vcl_init a
	VCL that has a data set of its own keeps it, and one that has
	none of its own fails the request.
Example
        ::

                fiftyonedegrees.start("/path/to/51Degrees.dat");

.. _fiftyonedegrees.reload():

VOID reload([STRING filePath])
------------------------------

Return value
	VOID
Description
	Reload the data set being used by the resource manager by using
	the given data file path. If no data file path is given, or it is
	empty, the original file path will be used. The data set is reloaded
	with the configuration used when the resource manager was first
	initialized.

.. _fiftyonedegrees.match_all():

STRING match_all(STRING properties)
-----------------------------------

Return value
	STRING The value of the requested property or properties for the
	matched device. Multiple values for the name property are separated
	with "|", and values for different properties are separated by the
	delimiter set with set_delimiter or "," by default.
Description
	Returns the values(s) of property provided for the requesting device
	using all important HTTP headers. Multiple properties should be
	separated with a comma. A request that carries a Web Bot Auth
	signature, being a Signature and a Signature-Input header with a
	signature tagged web-bot-auth, gives IsCrawler as True, whether or
	not the signature would verify.

	The properties AgentSignature, AgentSignatureReason,
	AgentSignatureAgent, AgentSignatureKeyId, AgentSignatureAlgorithm,
	AgentSignatureCreated, AgentSignatureExpires, and AgentSignatureNonce
	say what the headers of the request tell about the signature, with any
	data file. AgentSignaturePurpose, AgentSignatureName,
	AgentSignatureProductToken, and AgentSignatureCardUrl never have a
	value. One with no value gives N/A, and the reason goes to the Varnish
	log as a Debug record.

	No signature is verified and no key directory is fetched. A signature
	that passes every check of the headers gives AgentSignature as
	Unverified and AgentSignatureReason as DirectoryUnavailable. The
	specification defines that reason as "The key directory could not be
	fetched or could not be read". See
	https://github.com/51Degrees/specifications/blob/main/pipeline-specification/pipeline-elements/agent-signature-element.md#reason-codes
Example
	::

		set req.http.X-IsMobile = fiftyonedegrees.match_all("IsMobile");

.. _fiftyonedegrees.match_single():

STRING match_single(STRING userAgent, STRING properties)
--------------------------------------------------------

Return value
	STRING The value of the requested property or properties for the
	matched device. Multiple values for the same property are separated
	with "|", and values for different properties are separated by the
	delimiter set with set_delimiter or "," by default.
Description
	Returns the value of property provided for the requesting device
	using the User-Agent provided. Multiple properties should be
	separated with a comma. A request that carries a Web Bot Auth
	signature gives IsCrawler as True, as match_all does, whatever
	User-Agent is provided. The AgentSignature properties are given as
	match_all gives them. In the backend methods the signature is read from
	bereq.
Example
	::

		set req.http.X-IsMobile = fiftyonedegrees.match_single(req.http.user-agent, "IsMobile");

.. _fiftyonedegrees.match_ua_client_hints():

STRING match_ua_client_hints(STRING properties, [STRING userAgent])
-------------------------------------------------------------------

::

   STRING match_ua_client_hints(
      STRING properties,
      [STRING userAgent]
   )

Return value
	STRING
Description
	Gets the values of the properties, as match_all does, from the
	User-Agent and User-Agent client hint headers alone. The optional
	second argument gives a User-Agent to use in place of the one in the
	request. A request that carries a Web Bot Auth signature gives
	IsCrawler as True, as match_all does, and the AgentSignature properties
	are given as match_all gives them.
Example
	::

		set req.http.X-Model = fiftyonedegrees.match_ua_client_hints("HardwareModel");

.. _fiftyonedegrees.get_javascript_all():

STRING get_javascript_all(STRING property)
------------------------------------------

Return value
	STRING
Description
	Gets the JavaScript in a property, using the same evidence as
	match_all, for serving to a browser so that it can send back further
	evidence. Use it in vcl_synth to set resp.body. If the
	property is not available, or the value does not fit in the workspace,
	a JavaScript comment is returned, so a page loading it does not get a
	syntax error. A value which does not fit is logged, and needs a larger
	workspace_client parameter.
Example
	::

		sub vcl_recv {
			if (req.url == "/51D.js") {
				return (synth(200));
			}
		}
		sub vcl_synth {
			if (req.url == "/51D.js") {
				set resp.http.Content-Type = "application/x-javascript";
				set resp.body = fiftyonedegrees.get_javascript_all("JavascriptHardwareProfile");
				return (deliver);
			}
		}

.. _fiftyonedegrees.get_javascript_single():

STRING get_javascript_single(STRING userAgent, STRING property)
---------------------------------------------------------------

::

   STRING get_javascript_single(STRING userAgent, STRING property)

Return value
	STRING
Description
	Gets the JavaScript in a property for the User-Agent given, as
	get_javascript_all does for all the evidence.
Example
	::

		set resp.body = fiftyonedegrees.get_javascript_single(req.http.user-agent, "ScreenPixelsWidthJavascript");

.. _fiftyonedegrees.evidence_used():

STRING evidence_used()
----------------------

Return value
	STRING List of evidence from the request which will be used by the
	match_all function, formatted as a JSON string.
Description
	Gets the evidence used for matching. For a request with a Signature or
	a Signature-Input header, the Signature, Signature-Input,
	Signature-Agent, and Host headers it has are listed too, as they change
	IsCrawler or the AgentSignature properties.
Example
	::

		set evidence = fiftyonedegrees.evidence_used();

.. _fiftyonedegrees.set_resp_headers():

VOID set_resp_headers()
-----------------------

Description
	Set the response headers which are supported by the requesting browser. For example,
	client-hint headers on newer versions of Chrome. Call it in vcl_deliver or
	vcl_synth, which have a response to the client. Elsewhere it sets nothing
	and logs a VCL_Error record, or in vcl_init, where there is no log, writes
	the message to standard error.
Example
	::

		fiftyonedegrees.set_resp_headers();

.. _fiftyonedegrees.set_properties():

VOID set_properties(STRING properties)
--------------------------------------

Description
	Limits the properties which are initialised to the ones set
	in this function. The function takes a comma separted lisst of
	properties.
Example
	::

		fiftyonedegrees.set_properties("IsMobile,BrowserName");

.. _fiftyonedegrees.set_web_bot_auth_clock_skew():

VOID set_web_bot_auth_clock_skew(INT seconds)
---------------------------------------------

Description
	Sets the seconds that the created time of a Web Bot Auth signature can
	be ahead of this server's clock, and the expires time behind it. The
	value is from 0 to 31536000, and is 60 by default. Call it in vcl_init
	before start. In vcl_init any other value stops the VCL from loading.
Example
	::

		fiftyonedegrees.set_web_bot_auth_clock_skew(30);

.. _fiftyonedegrees.set_web_bot_auth_max_lifetime():

VOID set_web_bot_auth_max_lifetime(INT seconds)
-----------------------------------------------

Description
	Sets the longest time in seconds from the created time of a Web Bot
	Auth signature to its expires time. A signature valid for longer gives
	AgentSignatureReason as Expired. The value is from 0 to 31536000, and
	is 0 by default, which is no limit. Call it in vcl_init before start.
	In vcl_init any other value stops the VCL from loading.
Example
	::

		fiftyonedegrees.set_web_bot_auth_max_lifetime(86400);

.. _fiftyonedegrees.set_web_bot_auth_older_signature_agent():

VOID set_web_bot_auth_older_signature_agent(STRING allow)
---------------------------------------------------------

Description
	Sets whether a Signature-Agent header that is one quoted string, as
	earlier drafts of Web Bot Auth had it, is read. The value is "YES" or
	"NO", and is "YES" by default. Call it in vcl_init before start. In
	vcl_init any other value stops the VCL from loading.
Example
	::

		fiftyonedegrees.set_web_bot_auth_older_signature_agent("NO");

.. _fiftyonedegrees.set_delimiter():

VOID set_delimiter(STRING delimiter)
------------------------------------

Description
	Sets the delimiter to use when returning values for multiple properties.
	If not set, then a comma is used by default.
Example
	::

		fiftyonedegrees.set_delimiter("/");

.. _fiftyonedegrees.set_performance_profile():

VOID set_performance_profile(STRING performanceProfile)
-------------------------------------------------------

Descripton
	Dictates how device detection allocates memory and manage data.
	The possible profiles are "DEFAULT", "IN_MEMORY", "HIGH_PERFORMANCE",
	"LOW_MEMORY", "BALANCED". By default the "DEFAULT" profile is used.
Example
	::

		fiftyonedegrees.set_performance_profile("IN_MEMORY")

.. _fiftyonedegrees.set_drift():

VOID set_drift(INT drift)
-------------------------

Description
	Set the drift value to allow the sub-strings to be matched in
	a wider range of character positions. By default the value is 0.
Example
	::

		fiftyonedegrees.set_drift(10)

.. _fiftyonedegrees.set_difference():

VOID set_difference(INT difference)
-----------------------------------

Description
	Set the difference value to allow User-Agents where characters are
	slightly different from what is expected. By default the value is 0.
Example
	::

		fiftyonedegrees.set_difference(10)

.. _fiftyonedegrees.set_max_concurrency():

VOID set_max_concurrency(INT concurrency)
-----------------------------------------

Description
	Set the expected concurrent detection requests. This will allow
	the internal caches, used by the detection process to be constructed
	in a way that will allow this level of concurrency. This should
	be the expected frequency of number of worker threads being deployed.
	This will override what being set by the performance profile.
Example
	::

		fiftyeonedegrees.set_max_concurrency(10)

.. _fiftyonedegrees.set_allow_unmatched():

VOID set_allow_unmatched(STRING allowUnmatched)
-----------------------------------------------

Description
	Set whether unmatched node should be allowed. Potential values are
	"YES" and "NO". If this value is set to "YES", which meansthe
	unmatched node will be used and a default value is returned in
	the case no match is found. If "NO" is set, an empty string will
	returned. By default "NO" is used.
Example
	::

		fiftyonedegrees.set_allow_unmatched("NO")

.. _fiftyonedegrees.set_use_performance_graph():

VOID set_use_performance_graph(STRING usePerformanceGraph)
----------------------------------------------------------

Description
	Set whether performance optimized graph should be used. The
	potential values are "YES" and "NO". The default value is determined
	by the performance profile being used.
Example
	::

		fiftyonedegrees.set_use_performance_graph("NO")

.. _fiftyonedegrees.set_use_predictive_graph():

VOID set_use_predictive_graph(STRING usePredictiveGraph)
--------------------------------------------------------

Description
	Set whether predictive optimized graph should be used. The potentinal
	values are "YES" and "NO". The default value is determinedby the
	performance profile being used.
Example
	::

		fiftyonedegrees.set_use_predictive_graph("NO")

.. _fiftyonedegrees.get_dataset_name():

STRING get_dataset_name()
-------------------------

Description
	Returns the name of the dataset being used e.g. Premium.

.. _fiftyonedegrees.get_dataset_format():

STRING get_dataset_format()
---------------------------

Description
	Returns the format of the dataset being used e.g. HashV41.

.. _fiftyonedegrees.get_dataset_published_date():

STRING get_dataset_published_date()
-----------------------------------

Description
	Returns the date the dataset was published in the format YYYY-MM-DD.

COPYRIGHT
=========

::

  This Original Work is copyright of 51 Degrees Mobile Experts Limited.
  Copyright 2020 51 Degrees Mobile Experts Limited, 5 Charlotte Close,
  Caversham, Reading, Berkshire, United Kingdom RG4 7BY.
 
  This Original Work is licensed under the European Union Public Licence (EUPL) 
  v.1.2 and is subject to its terms as set out below.
 
  If a copy of the EUPL was not distributed with this file, You can obtain
  one at https://opensource.org/licenses/EUPL-1.2.
 
  The 'Compatible Licences' set out in the Appendix to the EUPL (as may be
  amended by the European Commission) shall be deemed incompatible for
  the purposes of the Work and the provisions of the compatibility
  clause in Article 5 of the EUPL shall not apply.
  
  If using the Work as, or as part of, a network application, by 
  including the attribution notice(s) required under Article 5 of the EUPL
  in the end user terms of the application under an appropriate heading, 
  such notice(s) shall fulfill the requirements of that article.
 

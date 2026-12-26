/* *********************************************************************
 * This Original Work is copyright of 51 Degrees Mobile Experts Limited.
 * Copyright 2020 51 Degrees Mobile Experts Limited, 5 Charlotte Close,
 * Caversham, Reading, Berkshire, United Kingdom RG4 7BY.
 *
 * This Original Work is the subject of the following patents and patent
 * applications, owned by 51 Degrees Mobile Experts Limited of 5 Charlotte
 * Close, Caversham, Reading, Berkshire, United Kingdom RG4 7BY:
 * European Patent No. 2871816; and 
 * United States Patent Nos. 9,332,086 and 9,350,823.
 *
 * This Original Work is licensed under the European Union Public Licence (EUPL) 
 * v.1.2 and is subject to its terms as set out below.
 *
 * If a copy of the EUPL was not distributed with this file, You can obtain
 * one at https://opensource.org/licenses/EUPL-1.2.
 *
 * The 'Compatible Licences' set out in the Appendix to the EUPL (as may be
 * amended by the European Commission) shall be deemed incompatible for
 * the purposes of the Work and the provisions of the compatibility
 * clause in Article 5 of the EUPL shall not apply.
 * 
 * If using the Work as, or as part of, a network application, by 
 * including the attribution notice(s) required under Article 5 of the EUPL
 * in the end user terms of the application under an appropriate heading, 
 * such notice(s) shall fulfill the requirements of that article.
 * ********************************************************************* */

#ifndef VMOD_FIFTYONEDEGREES_VARNISH_H
#define VMOD_FIFTYONEDEGREES_VARNISH_H

#include <string.h>

/**
 * @file
 * Differences between the versions of Varnish the modules build against, kept
 * in one place. VRT_MAJOR_VERSION is 7 for Varnish 6.0, 21 for 7.7, 22 for 8.0
 * and 9.1, and 23 for 9.0, so a newer release does not always have a higher
 * number. It is 23 for Vinyl Cache 9.0 and 24 for 9.1. Include this after
 * cache/cache.h and vcc_if.h.
 */

/**
 * Name of the function the $Event line in the .vcc file declares.
 */
#ifdef VPFX
#define VMODFOD_EVENT(name) VPFX(name)
#else
#define VMODFOD_EVENT(name) name
#endif

/**
 * Name of the structure holding a function's optional arguments.
 */
#ifndef VARGS
#define VARGS(name) vmod_##name##_arg
#endif

/**
 * Declares what is needed for VMODFOD_PRIV_SET_FREE to call a function which
 * takes a pointer to the private memory, when the module is discarded.
 */
#if VRT_MAJOR_VERSION >= 13U
#define VMODFOD_PRIV_FREE(freeFunction) \
static void freeFunction##Fini(const struct vrt_ctx *ctx, void *ptr) \
{ \
	(void)ctx; \
	freeFunction(ptr); \
} \
static const struct vmod_priv_methods freeFunction##Methods[1] = {{ \
	.magic = VMOD_PRIV_METHODS_MAGIC, \
	.type = #freeFunction, \
	.fini = freeFunction##Fini \
}};
#define VMODFOD_PRIV_SET_FREE(priv, freeFunction) \
	(priv)->methods = freeFunction##Methods
#else
#define VMODFOD_PRIV_FREE(freeFunction)
#define VMODFOD_PRIV_SET_FREE(priv, freeFunction) \
	(priv)->free = freeFunction
#endif

/**
 * Reserve all the remaining workspace. Release it with WS_Release.
 * @param ws the workspace to reserve
 * @param p set to the start of the reserved memory
 * @return the number of bytes reserved
 */
static inline unsigned vmodfodReserve(struct ws *ws, char **p)
{
	unsigned u = WS_ReserveAll(ws);
#if VRT_MAJOR_VERSION >= 12U
	*p = WS_Reservation(ws);
#else
	*p = ws->f;
#endif
	return u;
}

/**
 * Remove a header.
 * @param hp the headers to remove it from
 * @param name the name of the header including a trailing colon, prefixed with
 * a byte holding the length of the name
 */
static inline void vmodfodUnsetHeader(struct http *hp, const char *name)
{
#if VRT_MAJOR_VERSION >= 22U
	hdr_t hdr;
	CAST_HDR(hdr, name);
	http_Unset(hp, hdr);
#else
	http_Unset(hp, name);
#endif
}

/**
 * Find the length of the values the 51Degrees library wrote to a buffer. The
 * count it returns includes the null terminator when there is room for one, and
 * is the length of all the values when they do not fit, so the string is measured
 * and the count only shows whether the values were cut short.
 * @param p the buffer, with the last byte cleared before the library was called
 * @param u the size of the buffer
 * @param count the count the library returned
 * @return the length excluding the null terminator, or u if the values do not fit
 */
static inline unsigned vmodfodValueLength(char *p, unsigned u, size_t count)
{
	const char *end = (const char *)memchr(p, '\0', u);
	if (end == NULL || count > (size_t)(end - p) + 1) {
		p[u - 1] = '\0';
		return u;
	}
	return (unsigned)(end - p);
}

/** The TLV of the PROXY protocol, version 2, that says how TLS was used. */
#define VMODFOD_PROXY_TLV_SSL 0x20
/** The bit of its first byte that says the client connected with TLS. */
#define VMODFOD_PROXY_CLIENT_SSL 0x01

/**
 * Finds a TLV of the PROXY protocol header of a connection. varnishd exports
 * it, as its own proxy VMOD calls it, but no installed header declares it. It
 * is weak, so a version without it still loads the module.
 */
#if VRT_MAJOR_VERSION >= 12U
int VPX_tlv(const struct req *req, int tlv, const void **dst, int *len)
	__attribute__((weak));
typedef const void *vmodfodTlv;
#else
int VPX_tlv(const struct req *req, int tlv, void **dst, int *len)
	__attribute__((weak));
typedef void *vmodfodTlv;
#endif

/**
 * Get the request as the client sent it, before VCL changed it. An ESI
 * include is part of the request for the page that has it, so that is the
 * request given. On the backend side it is the request to the backend.
 * @param ctx the context
 * @return the request, or NULL if there is none
 */
static inline const struct http *vmodfodReceivedRequest(
	const struct vrt_ctx *ctx)
{
	if (ctx->req == NULL) {
		return ctx->http_bereq;
	}
#ifdef IS_TOPREQ
	return ctx->req->top->topreq->http0;
#else
	return ctx->req->top->http0;
#endif
}

/**
 * Get the scheme of the connection the request arrived on. Varnish Cache from
 * version 9.0 can take TLS itself. A connection with the PROXY protocol has the
 * scheme the PROXY header gives, as the connection it describes is the one the
 * client made. The address of the client is then kept apart from that of the
 * proxy, where the two are otherwise one. No header of the request is read.
 * @param ctx the context
 * @return http or https, or NULL where it is not known, which is on the backend
 * side, and where a PROXY header says nothing of TLS
 */
static inline const char *vmodfodReceivedScheme(const struct vrt_ctx *ctx)
{
	vmodfodTlv tlv = NULL;
	int length = 0;
	if (ctx->req == NULL || ctx->req->sp == NULL) {
		return NULL;
	}
#ifdef BSSL_F_ENABLE
	if (ctx->req->sp->tls != NULL) {
		return "https";
	}
#endif
	if (ctx->req->sp->sattr[SA_CLIENT_ADDR] ==
		ctx->req->sp->sattr[SA_REMOTE_ADDR]) {
		return "http";
	}
	if (VPX_tlv != NULL &&
		VPX_tlv(ctx->req, VMODFOD_PROXY_TLV_SSL, &tlv, &length) == 0 &&
		length > 0) {
		return (*(const unsigned char *)tlv & VMODFOD_PROXY_CLIENT_SSL) != 0 ?
			"https" : "http";
	}
	return NULL;
}

#endif

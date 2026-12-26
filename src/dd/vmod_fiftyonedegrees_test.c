/* *********************************************************************
 * This Source Code Form is copyright of 51Degrees Mobile Experts Limited.
 * Copyright 2020 51Degrees Mobile Experts Limited, 5 Charlotte Close,
 * Caversham, Reading, Berkshire, United Kingdom RG4 7BY
 *
 * This Source Code Form is the subject of the following patents and patent
 * applications, owned by 51Degrees Mobile Experts Limited of 5 Charlotte
 * Close, Caversham, Reading, Berkshire, United Kingdom RG4 7BY:
 * European Patent No. 2871816;
 * European Patent Application No. 17184134.9;
 * United States Patent Nos. 9,332,086 and 9,350,823; and
 * United States Patent Application No. 15/686,066.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0.
 *
 * If a copy of the MPL was not distributed with this file, You can obtain
 * one at http://mozilla.org/MPL/2.0/.
 *
 * This Source Code Form is "Incompatible With Secondary Licenses", as
 * defined by the Mozilla Public License, v. 2.0.
 ********************************************************************** */
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <stdbool.h>

#include "cache/cache.h"
#include "string.h"
#include "vcc_if.h"
#include "../vmod_fiftyonedegrees_varnish.h"
#include "vmod_fiftyonedegrees_interface.h"

/**
 * Global test object structure. This is used to hold expected test results
 */
typedef struct vmodfod_global_test_t {
	vmodfod_config_int expectedDrift; /**< Expected drift value */
	vmodfod_config_int expectedDifference; /**< Expected difference value */
	vmodfod_config_bool expectedHasValues; /**< Expected hasValues */
} vmodfod_global_test;

/**
 * Set default test expected value
 */
vmodfod_global_test globalTest = {{false, 0}, {false, 0}, {false, false}};

/* Forward declaration of the main function*/
ResultsHash *obtainResultsFromAvailableHeaders(
	const struct vrt_ctx *ctx,
	ResourceManager *manager,
	Exception *exception);

/**
 * Wrapper method for ResultsHashGetHasValues to enable
 * setting of the expected hasValues in testing configuration.
 * @param results the match results
 * @param requiredPropertyIndex the index of the required property
 * @param exception the exception object
 * @return expected hasValues if it is set explicitly.
 */
bool ResultsHashGetHasValuesDecor(
	ResultsHash *results,
	int requiredPropertyIndex,
	Exception *exception)
{
	bool hasValues = ResultsHashGetHasValues(results, requiredPropertyIndex, exception);
	if (globalTest.expectedHasValues.set)
		hasValues = globalTest.expectedHasValues.value;
	return hasValues;
}

/**
 * Wrapper method for obtainResultsFromAvailableHeaders
 * to enable setting of the expected values in testing configuration.
 * @param ctx the context
 * @param manager the manager holding the data set of the VCL
 * @param exception the exception object
 * @return results with expected properties if they are set explicitly.
 */
ResultsHash *obtainResultsFromAvailableHeadersDecor(
	const struct vrt_ctx *ctx,
	ResourceManager *manager,
	Exception *exception)
{
	// Obtain results as does in release version
	ResultsHash *results = obtainResultsFromAvailableHeaders(
		ctx,
		manager,
		exception);
	if (results == NULL)
		return results;
	// Walk every graph first, as the walk of a graph sets the drift and
	// difference of the result it is for, so a walk on a later read would
	// replace the values set here.
	if (globalTest.expectedDrift.set || globalTest.expectedDifference.set)
		ResultsEvaluateAll(&results->b.b, exception);
	// Modify drift and difference
	if (globalTest.expectedDrift.set)
		results->items->drift = globalTest.expectedDrift.value;
	if (globalTest.expectedDifference.set)
		results->items->difference = globalTest.expectedDifference.value;
	return results;
}

/**
 * The number of copies made of headers sent on more than one line.
 */
static unsigned long headerCopies = 0;

/**
 * Whether there is no memory for a copy, as a test asks for.
 */
static bool headerCopiesFail = false;

/**
 * Wrapper method for malloc to count the copies made of headers sent on more
 * than one line.
 * @param size the number of bytes to allocate
 * @return the memory, or NULL if there is not enough
 */
void *allocateHeaderDecor(size_t size)
{
	__atomic_add_fetch(&headerCopies, 1, __ATOMIC_RELAXED);
	if (__atomic_load_n(&headerCopiesFail, __ATOMIC_RELAXED)) {
		return NULL;
	}
	return malloc(size);
}

/**
 * VMOD Function
 * Set whether there is no memory for the copies made of headers sent on more
 * than one line, so that a test can check the answer a request then gets.
 * @param ctx the context
 * @param fail whether each copy fails
 */
void vmod_fail_header_copies(const struct vrt_ctx *ctx, VCL_BOOL fail)
{
	(void)ctx;
	__atomic_store_n(&headerCopiesFail, fail != 0, __ATOMIC_RELAXED);
}

/**
 * VMOD Function
 * Get the number of copies made of headers sent on more than one line, so that
 * a test can check which requests need one.
 * @param ctx the context
 * @return the number of copies made since the module was loaded
 */
VCL_INT vmod_get_header_copies(const struct vrt_ctx *ctx)
{
	(void)ctx;
	return (VCL_INT)__atomic_load_n(&headerCopies, __ATOMIC_RELAXED);
}

/**
 * VMOD Function
 * Set the expected drift returned in the match results
 * @param ctx the context
 * @param drift the expected drift value
 */
void vmod_set_expected_drift(const struct vrt_ctx *ctx, VCL_INT drift)
{
	(void)ctx;
	globalTest.expectedDrift.value = drift;
	globalTest.expectedDrift.set = true;
}

/**
 * VMOD Function
 * Set the expected difference returned in the match results
 * @param ctx the context
 * @param difference the expected difference value
 */
void vmod_set_expected_difference(const struct vrt_ctx *ctx, VCL_INT difference)
{
	(void)ctx;
	globalTest.expectedDifference.value = difference;
	globalTest.expectedDifference.set = true;
}

/**
 * VMOD Function
 * Set the expected hasValues in the match results.
 * hasValues is checked to determined if the required property has any values
 * or not. If not, an empty string will be returned for that property.
 * This applies for all properties
 * @param ctx the context
 * @param hasValues the expected hasValues
 */
void vmod_set_expected_has_values(const struct vrt_ctx *ctx, VCL_STRING hasValues)
{
	(void)ctx;
	globalTest.expectedHasValues.value = VMODFOD_GET_BOOL(hasValues);
	globalTest.expectedHasValues.set = true;
}

/**
 * Returns true if the config holds the data as the profile does. In memory
 * and low memory hold the strings in the same way, so whether all of the data
 * is in memory tells them apart.
 * @param config the config the data set was loaded with
 * @param profile the preset configuration to compare with
 * @return true if the config matches the profile
 */
static bool isPerformanceProfile(
	const ConfigHash *config,
	const ConfigHash *profile)
{
	return config->b.b.allInMemory == profile->b.b.allInMemory
		&& config->strings.loaded == profile->strings.loaded
		&& config->strings.capacity == profile->strings.capacity
		&& config->strings.concurrency == profile->strings.concurrency;
}

/**
 * Gets the config the data set of the VCL was loaded with.
 * @param priv the private memory pointer for the VCL
 * @return the config
 */
static const ConfigHash *getConfig(struct vmod_priv *priv)
{
	return &((vmodfod_state *)priv->priv)->config;
}

/**
 * VMOD Function
 * Get the performance profile set in the config instance
 * This should be used in vcl_recv and vcl_deliver only
 * @param ctx the context
 * @param priv the private memory pointer for the VCL
 * @return the performance profile
 */
VCL_STRING vmod_get_performance_profile(
	const struct vrt_ctx *ctx,
	struct vmod_priv *priv)
{
	// The pointer in workspace memory to print to
	char *p;
	// The length of memory reserved, and the length that has been
	// printed respectively
	unsigned u, v;
	const ConfigHash *config = getConfig(priv);

	// Reserved some workspace
	u = vmodfodReserve(ctx->ws, &p);

	if (isPerformanceProfile(config, &HashInMemoryConfig))
	{
		v = snprintf(p, u, "IN_MEMORY");
	}
	else if (isPerformanceProfile(config, &HashHighPerformanceConfig))
	{
		v = snprintf(p, u, "HIGH_PERFORMANCE");
	}
	else if (isPerformanceProfile(config, &HashLowMemoryConfig))
	{
		v = snprintf(p, u, "LOW_MEMORY");
	}
	else
	{
		v = snprintf(p, u, "DEFAULT");
	}
	// Skip over the null terminator
	v++;
	if (v == 0 || v > u) {
		// No space, reset and leave
		WS_Release(ctx->ws, 0);
		return(NULL);
	}
	// Update work space with what has been used.
	WS_Release(ctx->ws, v);
	return (p);
}

/**
 * VMOD Function
 * Get the drift value set in the config instance
 * This should be used in vcl_recv and vcl_deliver only
 * @param ctx the context
 * @param priv the private memory pointer for the VCL
 * @return the drift value
 */
VCL_INT vmod_get_drift(const struct vrt_ctx *ctx, struct vmod_priv *priv)
{
	(void)ctx;
	return getConfig(priv)->drift;
}

/**
 * VMOD Function
 * Get the difference value set in the config instance
 * This should be used in vcl_recv and vcl_deliver only
 * @param ctx the context
 * @param priv the private memory pointer for the VCL
 * @return the difference value
 */
VCL_INT vmod_get_difference(const struct vrt_ctx *ctx, struct vmod_priv *priv)
{
	(void)ctx;
	return getConfig(priv)->difference;
}

/**
 * VMOD Function
 * Get the max concurrency set in the config instance
 * This should be used in vcl_recv and vcl_deliver only
 * @param ctx the context
 * @param priv the private memory pointer for the VCL
 * @return the max concurrency
 */
VCL_INT vmod_get_max_concurrency(
	const struct vrt_ctx *ctx,
	struct vmod_priv *priv)
{
	(void)ctx;
	return getConfig(priv)->strings.concurrency;
}

/**
 * VMOD Function
 * Get the allowUnmatched option set in the config instance
 * This should be used in vcl_recv and vcl_deliver only
 * @param ctx the context
 * @param priv the private memory pointer for the VCL
 * @return the allowUnmatched option
 */
VCL_BOOL vmod_get_allow_unmatched(
	const struct vrt_ctx *ctx,
	struct vmod_priv *priv)
{
	(void)ctx;
	return getConfig(priv)->b.allowUnmatched;
}

/**
 * VMOD Function
 * Get whether performance optimized graph is enabled in the config instance
 * This should be used in vcl_recv and vcl_deliver only
 * @param ctx the context
 * @param priv the private memory pointer for the VCL
 * @return the whether performance optimized graph is enabled
 */
VCL_BOOL vmod_get_use_performance_graph(
	const struct vrt_ctx *ctx,
	struct vmod_priv *priv)
{
	(void)ctx;
	return getConfig(priv)->usePerformanceGraph;
}

/**
 * VMOD Function
 * Get whether predictive optimized graph is enabled in the config instance
 * This should be used in vcl_recv and vcl_deliver only
 * @param ctx the context
 * @param priv the private memory pointer for the VCL
 * @return the whether predictive optimized graph is enabled
 */
VCL_BOOL vmod_get_use_predictive_graph(
	const struct vrt_ctx *ctx,
	struct vmod_priv *priv)
{
	(void)ctx;
	return getConfig(priv)->usePredictiveGraph;
}

/**
 * VMOD Function
 * Track every allocation the 51Degrees library makes from now on. Call it
 * first in vcl_init, before the data set is loaded, so that everything the
 * library frees was tracked when it was allocated. Tracking is left off
 * otherwise, as it slows every allocation down.
 * @param ctx the context
 */
void vmod_track_allocations(const struct vrt_ctx *ctx)
{
	(void)ctx;
	SetUpMemoryTracking();
}

/**
 * VMOD Function
 * Get the number of bytes the 51Degrees library has allocated, since
 * track_allocations was called, and not yet freed. A test can then check
 * that a function frees everything it allocates for a request, such as the
 * results which hold a reference to the data set.
 * @param ctx the context
 * @return the bytes allocated and not yet freed
 */
VCL_INT vmod_get_allocated(const struct vrt_ctx *ctx)
{
	(void)ctx;
	return (VCL_INT)MemoryTrackingGetAllocated();
}

/**
 * VMOD Function
 * Get the number of references to the active data set that are held. A
 * reference is a count rather than an allocation, so this lets a test check
 * that a function releases the data set it takes.
 * @param ctx the context
 * @param priv the private memory pointer for the VCL
 * @return the references to the active data set held, or 0 if the VCL has
 * no data set
 */
VCL_INT vmod_get_dataset_in_use(
	const struct vrt_ctx *ctx,
	struct vmod_priv *priv)
{
	vmodfod_state *state = (vmodfod_state *)priv->priv;
	(void)ctx;
	if (state->status != SUCCESS) {
		return 0;
	}
	return (VCL_INT)fiftyoneDegreesResourceHandleGetUse(
		(fiftyoneDegreesResourceHandle *)state->manager.active);
}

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

#ifndef VMOD_FIFTYONEDEGREES_INTERFACE_H
#define VMOD_FIFTYONEDEGREES_INTERFACE_H

#include <stdio.h>
#include <string.h>
#include <pthread.h>

#ifndef FIFTYONEDEGREES_PROPERTY_NOT_FOUND
#define FIFTYONEDEGREES_PROPERTY_NOT_FOUND "N/A"
#endif

#include "../../cxx/src/dd/hash/fiftyone.h"
#include "../../cxx/src/dd/hash/hash.h"
#include "vmod_fiftyonedegrees_extra.h"

#define CONFIG_OPTION(t) \
typedef struct vmodfod_config_##t##_t{ \
	bool set; \
	t value; \
} vmodfod_config_##t;

CONFIG_OPTION(int)
CONFIG_OPTION(bool)

/**
 * State of the module for one VCL. Each VCL loads its own data set, so one
 * VCL can be discarded whilst another keeps running. A VCL that never calls
 * start uses the state of the VCL that started most recently, and holds a
 * reference to it so that state stays until both VCLs are discarded.
 */
typedef struct vmodfod_state_t {
	ResourceManager manager; /**< Holds the data set. */
	ConfigHash config; /**< Configuration for the data set. */
	vmodfod_config_int drift; /**< Drift value that allows substrings to be matched in a 
								 wider range of character positions. */
	vmodfod_config_int difference; /**< Difference value to allow User-Agents where the character
									  is slightly different from what is expected. */
	vmodfod_config_int maxConcurrency; /**< Max number of concurrent requests to be expected. */
	vmodfod_config_bool allowUnmatched; /**< Allow unmatched results. */
	vmodfod_config_bool usePerformanceGraph; /**< Use performance optimized graph. */
	vmodfod_config_bool usePredictiveGraph; /**< Use predictive optimized graph. */
	WebBotAuthOptions signatureSettings; /**< The Web Bot Auth settings, which the next start
											in vcl_init takes. */
	WebBotAuthOptions signatureOptions; /**< The Web Bot Auth settings start took, which
										   requests read. */
	char *performanceProfile; /**< The performance profile name, owned by the state. */
	char *requiredProperties; /**< The required properties, owned by the state, or NULL for
								 every property. */
	char *propertyDelimiter; /**< The delimiter to use when returning value strings, owned by
								the state. */
	unsigned long delimiterOrder; /**< When the VCL last set the delimiter, as a count of
									 sets in every VCL, or 0 if it never has. */
	char **retired; /**< Settings replaced outside vcl_init, kept until the state is freed
					   because a request may still be reading them. */
	size_t retiredCount; /**< Number of strings in retired. */
	StatusCode status; /**< SUCCESS once start has loaded the data set. */
	pthread_mutex_t lock; /**< Held by start and reload, so they run one at a time. */
	long refs; /**< The VCL that owns the state, and each VCL using it, hold one reference.
				  Changed under the lock of the started states. */
	struct vmodfod_state_t *borrowed; /**< The state of another VCL this VCL uses, because
										 it has not called start itself, or NULL. */
	bool warm; /**< Whether the VCL is warm. */
	bool listed; /**< Whether the state is in the list of started states. */
	unsigned long startOrder; /**< When start last loaded the data set, as a count of starts. */
	struct vmodfod_state_t *next; /**< The next state in the list of started states. */
} vmodfod_state;

/*
 * Convert string 'YES'|'NO' to corresponding boolean value. A string that is
 * not set, such as a header the request does not have, is 'NO'.
 */
#define VMODFOD_GET_BOOL(s) ((s) != NULL && strcmp((s), "YES") == 0)

/* Forward declarations */
bool RESULTS_HASH_GET_HAS_VALUES(
	ResultsHash *results,
	int requiredPropertyIndex,
	Exception *exception);

ResultsHash *OBTAIN_RESULTS_FROM_AVAILABLE_HEADERS(
	const struct vrt_ctx *ctx,
	ResourceManager *manager,
	Exception *exception);

void *ALLOCATE_HEADER(size_t size);

#endif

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
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <stdbool.h>
#include <time.h>

#include "cache/cache.h"
#include "vcl.h"
#include "string.h"
#include "vcc_if.h"
#include "../vmod_fiftyonedegrees_varnish.h"
#include "vmod_fiftyonedegrees_interface.h"


/**
 * @defgroup vmod_fiftyonedegrees 51Degrees VMOD Internals
 *
 * @{
 */

/**
 * Guards the list of started states, and every state's refs and borrowed.
 */
static pthread_mutex_t startedLock = PTHREAD_MUTEX_INITIALIZER;

/**
 * The states of the warm VCLs whose start has loaded a data set.
 */
static vmodfod_state *started = NULL;

/**
 * Counts the starts, so the state started most recently can be found.
 */
static unsigned long startCount = 0;

/**
 * Counts the calls of set_delimiter in every VCL, so the delimiter set most
 * recently can be found.
 */
static unsigned long delimiterCount = 0;

/**
 * Adds the state to the list of started states. Call with startedLock held.
 * @param state the state of the module for the VCL
 */
static void listState(vmodfod_state *state)
{
	if (state->listed == false) {
		state->next = started;
		started = state;
		state->listed = true;
	}
}

/**
 * Removes the state from the list of started states. Call with startedLock
 * held.
 * @param state the state of the module for the VCL
 */
static void unlistState(vmodfod_state *state)
{
	vmodfod_state **current;
	if (state->listed == true) {
		for (current = &started; *current != NULL; current = &(*current)->next) {
			if (*current == state) {
				*current = state->next;
				break;
			}
		}
		state->next = NULL;
		state->listed = false;
	}
}

/**
 * Frees the data set, if start loaded one.
 * @param state the state of the module for the VCL
 */
static void freeDataSet(vmodfod_state *state)
{
	if (state->status == SUCCESS) {
		ResourceManagerFree(&state->manager);
	}
	state->status = NOT_SET;
}

/**
 * Releases a reference to the state, and frees it with its data set when
 * no VCL holds one any more.
 * @param state the state of the module for a VCL
 */
static void releaseState(vmodfod_state *state)
{
	size_t i;
	bool last;
	pthread_mutex_lock(&startedLock);
	last = --state->refs == 0;
	pthread_mutex_unlock(&startedLock);
	if (last) {
		freeDataSet(state);
		free(state->performanceProfile);
		free(state->requiredProperties);
		free(state->propertyDelimiter);
		for (i = 0; i < state->retiredCount; i++) {
			free(state->retired[i]);
		}
		free(state->retired);
		pthread_mutex_destroy(&state->lock);
		free(state);
	}
}

/**
 * Called when the VCL is discarded. Releases the VCL's own state and any
 * state it was using of another VCL.
 * @param ptr the state of the module for the VCL
 */
static void stateFree(void *ptr)
{
	vmodfod_state *state = (vmodfod_state *)ptr, *borrowed;
	pthread_mutex_lock(&startedLock);
	unlistState(state);
	borrowed = state->borrowed;
	state->borrowed = NULL;
	pthread_mutex_unlock(&startedLock);
	if (borrowed != NULL) {
		releaseState(borrowed);
	}
	releaseState(state);
}

VMODFOD_PRIV_FREE(stateFree)

/**
 * Allocates the state of the module when a VCL is loaded, and lists it for
 * VCLs that do not call start while the VCL is warm.
 * @param ctx the context
 * @param priv the private memory pointer for the VCL
 * @param e the event identifier
 * @return zero, or non-zero if the VCL must not be loaded
 */
int VMODFOD_EVENT(init_function)(
	const struct vrt_ctx *ctx,
	struct vmod_priv *priv,
	enum vcl_event_e e)
{
	vmodfod_state *state;
	(void)ctx;
	switch (e) {
	case VCL_EVENT_LOAD:
		state = (vmodfod_state *)calloc(1, sizeof(vmodfod_state));
		if (state != NULL) {
			state->performanceProfile = strdup("DEFAULT");
			state->propertyDelimiter = strdup(",");
		}
		if (state == NULL ||
			state->performanceProfile == NULL ||
			state->propertyDelimiter == NULL ||
			pthread_mutex_init(&state->lock, NULL) != 0) {
			fprintf(stderr,
				"vmod_fiftyonedegrees: Insufficient memory allocated.\n");
			if (state != NULL) {
				free(state->performanceProfile);
				free(state->propertyDelimiter);
				free(state);
			}
			return (-1);
		}
		state->status = NOT_SET;
		state->signatureSettings = WebBotAuthDefaultOptions;
		state->signatureOptions = WebBotAuthDefaultOptions;
		state->refs = 1;
		priv->priv = state;
		VMODFOD_PRIV_SET_FREE(priv, stateFree);
		break;
	case VCL_EVENT_WARM:
		state = (vmodfod_state *)priv->priv;
		pthread_mutex_lock(&startedLock);
		state->warm = true;
		if (__atomic_load_n(&state->status, __ATOMIC_ACQUIRE) == SUCCESS) {
			listState(state);
		}
		pthread_mutex_unlock(&startedLock);
		break;
	case VCL_EVENT_COLD:
		state = (vmodfod_state *)priv->priv;
		pthread_mutex_lock(&startedLock);
		state->warm = false;
		unlistState(state);
		pthread_mutex_unlock(&startedLock);
		break;
	default:
		break;
	}
	return (0);
}

/**
 * Records a call the VCL cannot make where it made it, as a VCL_Error record
 * in the log of the request, or on standard error where there is no log. The
 * request carries on.
 * @param ctx the context
 * @param message what is wrong
 */
static void logVclError(const struct vrt_ctx *ctx, const char *message)
{
	if (ctx->vsl != NULL) {
		VSLb(ctx->vsl, SLT_VCL_Error, "vmod_fiftyonedegrees: %s", message);
	}
	else {
		fprintf(stderr, "vmod_fiftyonedegrees: %s\n", message);
	}
}

/**
 * Gets the state whose data set the VCL uses. That is the VCL's own state
 * once start has loaded a data set. A VCL that has not called start uses
 * the state of the warm VCL that started most recently, so a labelled VCL
 * whose top VCL calls start gets values. It keeps using that state until it
 * is discarded or calls start itself. In vcl_init a VCL uses only its own.
 * @param ctx the context
 * @param priv the private memory pointer for the VCL
 * @return the state, or NULL if there is no data set
 */
static vmodfod_state *getStarted(
	const struct vrt_ctx *ctx,
	struct vmod_priv *priv)
{
	vmodfod_state *state = (vmodfod_state *)priv->priv, *candidate, *used = NULL;
	if (state != NULL &&
		__atomic_load_n(&state->status, __ATOMIC_ACQUIRE) == SUCCESS) {
		return state;
	}
	if (state != NULL && ctx->method != VCL_MET_INIT) {
		pthread_mutex_lock(&startedLock);
		if (state->borrowed == NULL) {
			for (candidate = started; candidate != NULL; candidate = candidate->next) {
				if (candidate != state &&
					(state->borrowed == NULL ||
					candidate->startOrder > state->borrowed->startOrder)) {
					state->borrowed = candidate;
				}
			}
			if (state->borrowed != NULL) {
				state->borrowed->refs++;
			}
		}
		used = state->borrowed;
		pthread_mutex_unlock(&startedLock);
	}
	if (used == NULL) {
		logVclError(ctx, "start has not loaded a data set");
	}
	return used;
}

/**
 * Gets the delimiter a VCL's values are joined with. That is the delimiter
 * of the state whose data set the VCL uses. A VCL that uses another VCL's
 * state, such as a labelled VCL, uses its own delimiter instead when it set
 * one more recently than that VCL did, as the delimiter set last applied
 * when every VCL shared one.
 * @param priv the private memory pointer for the VCL
 * @param used the state getStarted returned for the VCL
 * @return the delimiter
 */
static const char *getDelimiter(struct vmod_priv *priv, vmodfod_state *used)
{
	vmodfod_state *own = (vmodfod_state *)priv->priv;
	if (own != NULL && own != used &&
		__atomic_load_n(&own->delimiterOrder, __ATOMIC_ACQUIRE) >
		__atomic_load_n(&used->delimiterOrder, __ATOMIC_ACQUIRE)) {
		return own->propertyDelimiter;
	}
	return used->propertyDelimiter;
}

/**
 * Replaces a setting with a copy of the value VCL passes, as VCL keeps the
 * strings it passes only for as long as it needs them. Outside vcl_init a
 * request may still be reading the setting it replaces, so that string is
 * kept until the state is freed, and a value kept that way is used again
 * when it is set again. The strings kept then number no more than the
 * different values set, however many requests set them.
 * @param ctx the context
 * @param state the state of the module for the VCL
 * @param setting the setting to replace
 * @param value the value VCL passes, or NULL
 * @param allowNull whether NULL clears the setting, rather than leaving it
 * as it is
 */
static void setString(
	const struct vrt_ctx *ctx,
	vmodfod_state *state,
	char **setting,
	const char *value,
	bool allowNull)
{
	char *copy = NULL, **retired;
	size_t i;
	if (value == NULL && allowNull == false) {
		return;
	}
	if (value != NULL && *setting != NULL && strcmp(value, *setting) == 0) {
		return;
	}
	if (value == NULL && *setting == NULL) {
		return;
	}
	pthread_mutex_lock(&state->lock);
	if (value != NULL && ctx->method != VCL_MET_INIT) {
		for (i = 0; i < state->retiredCount; i++) {
			if (strcmp(state->retired[i], value) == 0) {
				// Swap the kept value with the one it replaces, which
				// stays kept as a request may still be reading it.
				copy = state->retired[i];
				if (*setting != NULL) {
					state->retired[i] = *setting;
				}
				else {
					state->retired[i] =
						state->retired[--state->retiredCount];
				}
				*setting = copy;
				pthread_mutex_unlock(&state->lock);
				return;
			}
		}
	}
	if (value != NULL) {
		copy = strdup(value);
		if (copy == NULL) {
			pthread_mutex_unlock(&state->lock);
			fprintf(stderr,
				"vmod_fiftyonedegrees: Insufficient memory allocated.\n");
			return;
		}
	}
	if (*setting != NULL && ctx->method != VCL_MET_INIT) {
		retired = (char **)realloc(
			state->retired,
			sizeof(char *) * (state->retiredCount + 1));
		if (retired == NULL) {
			pthread_mutex_unlock(&state->lock);
			free(copy);
			fprintf(stderr,
				"vmod_fiftyonedegrees: Insufficient memory allocated.\n");
			return;
		}
		state->retired = retired;
		state->retired[state->retiredCount++] = *setting;
	}
	else {
		free(*setting);
	}
	*setting = copy;
	pthread_mutex_unlock(&state->lock);
}

/**
 * Method used to get string from the strings collection of the 51Degrees dataset.
 * @param manager the manager holding the data set
 * @param offset the offset of the string in the strings collection
 * @param buffer the buffer to store the string
 * @param bufferSize the size of the buffer
 * @return the number of written characters or 0 if no characters
 * has been written.
 */
static unsigned getString(
	ResourceManager *manager,
	const int32_t offset,
	char *buffer,
	unsigned bufferSize)
{
	// Number of written characters
	unsigned n;

	DataSetHash *dataset;
	Item item;
	const String *itemData;

	// Reset the data structure in the item
	DataReset(&item.data);
	// Fetch a safe reference to the dataset
	dataset = DataSetHashGet(manager);
	
	// Obtain the string item
	EXCEPTION_CREATE;
	itemData = StringGet(
		dataset->strings,
		offset,
		&item,
		exception);
	if (EXCEPTION_FAILED) {
		// Release the safe reference
		DataSetHashRelease(dataset);
		return 0;
	}

	// Copy the obtained string to the work space memory
	n = snprintf(buffer, bufferSize, "%s", STRING(itemData));
	// Release the string item
	COLLECTION_RELEASE(dataset->strings, &item);
	// Release the safe reference to the dataset
	DataSetHashRelease(dataset);

	// Return the number of written characters including the null terminator
	return (++n);
}

/**
 * VMOD function
 * Get the name of the dataset
 * @param ctx the context
 * @param priv the private memory pointer for the VCL
 * @return dataset name
 */
VCL_STRING vmod_get_dataset_name(
	const struct vrt_ctx *ctx,
	struct vmod_priv *priv)
{
	// The pointer in workspace memory to print to
	char *p;
	// The length of memory reserved, and the length that has been
	// printed respectively
	unsigned u, v;

	DataSetHash *dataset;
	vmodfod_state *state = getStarted(ctx, priv);
	if (state == NULL) {
		return (NULL);
	}

	// Reserved some workspace
	u = vmodfodReserve(ctx->ws, &p);

	// Get a safe reference to the dataset
	dataset = DataSetHashGet(&state->manager);

	v = getString(&state->manager, dataset->header.nameOffset, p, u);
	if (v == 0 || v > u) {
		// Release the safe reference
		DataSetHashRelease(dataset);
		// No space, reset and leave
		WS_Release(ctx->ws, 0);
		return(NULL);
	}
	// Release the safe reference
	DataSetHashRelease(dataset);
	// Update work space with what has been used.
	WS_Release(ctx->ws, v);
	return (p);
}

/**
 * VMOD function
 * Get the format of the dataset
 * @param ctx the context
 * @param priv the private memory pointer for the VCL
 * @return format
 */
VCL_STRING vmod_get_dataset_format(
	const struct vrt_ctx *ctx,
	struct vmod_priv *priv)
{
	// The pointer in workspace memory to print to
	char *p;
	// The length of memory reserved, and the length that has been
	// printed respectively
	unsigned u, v;

	DataSetHash *dataset;
	vmodfod_state *state = getStarted(ctx, priv);
	if (state == NULL) {
		return (NULL);
	}

	// Reserved some workspace
	u = vmodfodReserve(ctx->ws, &p);

	// Get a safe reference to the dataset
	dataset = DataSetHashGet(&state->manager);

	v = getString(&state->manager, dataset->header.formatOffset, p, u);
	if (v == 0 || v > u) {
		// Release the safe reference
		DataSetHashRelease(dataset);
		// No space, reset and leave
		WS_Release(ctx->ws, 0);
		return(NULL);
	}
	// Release the safe reference
	DataSetHashRelease(dataset);
	// Update work space with what has been used.
	WS_Release(ctx->ws, v);
	return (p);
}

/**
 * VMOD function
 * Get the published date of the dataset
 * @param ctx the context
 * @param priv the private memory pointer for the VCL
 * @return published date
 */
VCL_STRING vmod_get_dataset_published_date(
	const struct vrt_ctx *ctx,
	struct vmod_priv *priv)
{
	char *p;
	unsigned u, v;

	DataSetHash *dataset;
	vmodfod_state *state = getStarted(ctx, priv);
	if (state == NULL) {
		return (NULL);
	}

	u = vmodfodReserve(ctx->ws, &p);

	dataset = DataSetHashGet(&state->manager);
	v = snprintf(p, u, "%d-%d-%d",
		dataset->header.published.year,
		(int)dataset->header.published.month,
		(int)dataset->header.published.day);
	// Skip over the null terminator
	v++;
	if (v > u) {
		DataSetHashRelease(dataset);
		WS_Release(ctx->ws, 0);
		return (NULL);
	}
	DataSetHashRelease(dataset);
	WS_Release(ctx->ws, v);
	return (p);
}

/**
 * VMOD Function
 * Set the properties which should be initialised in the dataset.
 * @param ctx the context
 * @param priv the private memory pointer for the VCL
 * @param properties the list of required properties
 */
void vmod_set_properties(
	const struct vrt_ctx *ctx,
	struct vmod_priv *priv,
	VCL_STRING properties)
{
	vmodfod_state *state = (vmodfod_state *)priv->priv;
	setString(ctx, state, &state->requiredProperties, properties, true);
}

/**
 * VMOD Function
 * Set the delimiter to use when returning values for multiple properties.
 * @param ctx the context
 * @param priv the private memory pointer for the VCL
 * @param delimiter the delimiter string to use
 */
void vmod_set_delimiter(
	const struct vrt_ctx *ctx,
	struct vmod_priv *priv,
	VCL_STRING delimiter)
{
	vmodfod_state *state = (vmodfod_state *)priv->priv;
	setString(ctx, state, &state->propertyDelimiter, delimiter, false);
	if (delimiter != NULL) {
		__atomic_store_n(
			&state->delimiterOrder,
			__atomic_add_fetch(&delimiterCount, 1, __ATOMIC_ACQ_REL),
			__ATOMIC_RELEASE);
	}
}

/**
 * VMOD Function
 * Set the performance profile which dictates how Device Detection 
 * allocates memory and manage data.
 * @param ctx the context
 * @param priv the private memory pointer for the VCL
 * @param performanceProfile the performance profile string
 */
void vmod_set_performance_profile(
	const struct vrt_ctx *ctx,
	struct vmod_priv *priv,
	VCL_STRING performanceProfile)
{
	vmodfod_state *state = (vmodfod_state *)priv->priv;
	setString(ctx, state, &state->performanceProfile, performanceProfile, false);
}

/**
 * VMOD Function
 * Set the drift value to allow substrings to be matched at a wider range.
 * @param ctx the context
 * @param priv the private memory pointer for the VCL
 * @param drift the drift value
 */
void vmod_set_drift(
	const struct vrt_ctx *ctx,
	struct vmod_priv *priv,
	VCL_INT drift)
{
	vmodfod_state *state = (vmodfod_state *)priv->priv;
	(void)ctx;
	state->drift.value = drift;
	state->drift.set = true;
}

/**
 * VMOD Function
 * Set the difference value to allow User-Agents where characters are slightly
 * different from what is expected.
 * @param ctx the context
 * @param priv the private memory pointer for the VCL
 * @param difference the difference value
 */
void vmod_set_difference(
	const struct vrt_ctx *ctx,
	struct vmod_priv *priv,
	VCL_INT difference)
{
	vmodfod_state *state = (vmodfod_state *)priv->priv;
	(void)ctx;
	state->difference.value = difference;
	state->difference.set = true;
}

/**
 * VMOD Function
 * Set whether unmatched result should be allowed.
 * @param ctx the context
 * @param priv the private memory pointer for the VCL
 * @param allowUnmatched the indication string (YES/NO)
 */ 
void vmod_set_allow_unmatched(
	const struct vrt_ctx *ctx,
	struct vmod_priv *priv,
	VCL_STRING allowUnmatched)
{
	vmodfod_state *state = (vmodfod_state *)priv->priv;
	(void)ctx;
	state->allowUnmatched.value = VMODFOD_GET_BOOL(allowUnmatched);
	state->allowUnmatched.set = true;
}

/**
 * VMOD Function
 * Set whether performance optimized graph should be used.
 * @param ctx the context
 * @param priv the private memory pointer for the VCL
 * @param usePerformanceGraph the indication string (YES/NO)
 */
void vmod_set_use_performance_graph(
	const struct vrt_ctx *ctx,
	struct vmod_priv *priv,
	VCL_STRING usePerformanceGraph)
{
	vmodfod_state *state = (vmodfod_state *)priv->priv;
	(void)ctx;
	state->usePerformanceGraph.value = VMODFOD_GET_BOOL(usePerformanceGraph);
	state->usePerformanceGraph.set = true;
}

/**
 * VMOD Function
 * Set whether predictive optimized graph should be used.
 * @param ctx the context
 * @param priv the private memory pointer for the VCL
 * @param usePredictiveGraph the indication string (YES/NO)
 */
void vmod_set_use_predictive_graph(
	const struct vrt_ctx *ctx,
	struct vmod_priv *priv,
	VCL_STRING usePredictiveGraph)
{
	vmodfod_state *state = (vmodfod_state *)priv->priv;
	(void)ctx;
	state->usePredictiveGraph.value = VMODFOD_GET_BOOL(usePredictiveGraph);
	state->usePredictiveGraph.set = true;
}

/**
 * VMOD Function
 * Set the maximum number of expected concurrent requests.
 * @param ctx the context
 * @param priv the private memory pointer for the VCL
 * @param concurrency the maximum number of expected concurrent requests
 */
void vmod_set_max_concurrency(
	const struct vrt_ctx *ctx,
	struct vmod_priv *priv,
	VCL_INT concurrency)
{
	vmodfod_state *state = (vmodfod_state *)priv->priv;
	(void)ctx;
	state->maxConcurrency.value = concurrency;
	state->maxConcurrency.set = true;
}

/**
 * Set a period of the Web Bot Auth settings. A period that cannot be used
 * fails the VCL method that set it, so in vcl_init the VCL does not load.
 * @param ctx the context
 * @param state the state of the module for the VCL
 * @param name the name of the VCL function, for the message
 * @param period the period in the settings of the state to set
 * @param seconds the value VCL passes
 */
static void setSignaturePeriod(
	const struct vrt_ctx *ctx,
	vmodfod_state *state,
	const char *name,
	int64_t *period,
	VCL_INT seconds)
{
	int64_t previous = *period;
	*period = seconds;
	if (WebBotAuthOptionsCheck(&state->signatureSettings) == false) {
		*period = previous;
		VRT_fail(ctx,
			"vmod_fiftyonedegrees: %s needs a number of seconds from 0 to %d, "
			"and was given %jd.",
			name,
			FIFTYONE_DEGREES_WEB_BOT_AUTH_MAX_PERIOD_SECONDS,
			(intmax_t)seconds);
	}
}

/**
 * VMOD Function
 * Set how far the created and expires times of a Web Bot Auth signature can
 * be from the time of this server's clock.
 * @param ctx the context
 * @param priv the private memory pointer for the VCL
 * @param seconds the tolerance in seconds
 */
void vmod_set_web_bot_auth_clock_skew(
	const struct vrt_ctx *ctx,
	struct vmod_priv *priv,
	VCL_INT seconds)
{
	vmodfod_state *state = (vmodfod_state *)priv->priv;
	setSignaturePeriod(
		ctx,
		state,
		"set_web_bot_auth_clock_skew",
		&state->signatureSettings.clockSkewSeconds,
		seconds);
}

/**
 * VMOD Function
 * Set the longest time from created to expires of a Web Bot Auth signature.
 * @param ctx the context
 * @param priv the private memory pointer for the VCL
 * @param seconds the longest time in seconds, or 0 for no limit
 */
void vmod_set_web_bot_auth_max_lifetime(
	const struct vrt_ctx *ctx,
	struct vmod_priv *priv,
	VCL_INT seconds)
{
	vmodfod_state *state = (vmodfod_state *)priv->priv;
	setSignaturePeriod(
		ctx,
		state,
		"set_web_bot_auth_max_lifetime",
		&state->signatureSettings.maxLifetimeSeconds,
		seconds);
}

/**
 * VMOD Function
 * Set whether a Signature-Agent header that is one quoted string, as earlier
 * drafts of Web Bot Auth had it, is read. A value other than YES or NO fails
 * the VCL method that set it.
 * @param ctx the context
 * @param priv the private memory pointer for the VCL
 * @param allow the indication string (YES/NO)
 */
void vmod_set_web_bot_auth_older_signature_agent(
	const struct vrt_ctx *ctx,
	struct vmod_priv *priv,
	VCL_STRING allow)
{
	vmodfod_state *state = (vmodfod_state *)priv->priv;
	if (allow == NULL ||
		(strcmp(allow, "YES") != 0 && strcmp(allow, "NO") != 0)) {
		VRT_fail(ctx,
			"vmod_fiftyonedegrees: set_web_bot_auth_older_signature_agent "
			"needs YES or NO, and was given \"%s\".",
			allow == NULL ? "" : allow);
		return;
	}
	state->signatureSettings.allowOlderSignatureAgent =
		VMODFOD_GET_BOOL(allow);
}

/**
 * Method used to log the exception message to the standard error
 * @param exception the exception
 */
static void logExceptionMessage(Exception *exception)
{
	const char *message = ExceptionGetMessage(exception);
	if (message != NULL) {
		fputs(message, stderr);
		fiftyoneDegreesFree((void*)message);
	}
}

/**
 * Error message format
 */
#define VMODFOD_MSG_FORMAT "vmod_fiftyonedegrees: %s\n"
/**
 * Property has no values message format
 */
#define VMODFOD_PROP_NO_VALUES_MSG_FORMAT \
"vmod_fiftyonedegrees: Property %s has no values (Reason: %s)\n"
/**
 * Performance profile is not recognized
 */
#define VMODFOD_UNRECOGNIZED_PERF_PROFILE_MSG_FORMAT \
"vmod_fiftyonedegrees: Cannot recognize the performance profile %s. Revert to DEFAULT\n"

/**
 * Method to print appropriate error message
 * @param status the status returned when the data file was loaded
 * @param filePath path to the data file
 */
static void loadFileError(StatusCode status, const char *filePath)
{
	const char *message = StatusGetMessage(status, filePath);
	fprintf(stderr,
		VMODFOD_MSG_FORMAT,
		message == NULL ? "The data file could not be used." : message);
	if (message != NULL) {
		fiftyoneDegreesFree((void *)message);
	}
}

/**
 * Method used to init a ConfigHash object
 * @param state the state of the module for the VCL
 */
static void initConfig(vmodfod_state *state)
{
	ConfigHash *config = &state->config;

	// Init the base config using the performance profile
	if (strcmp(state->performanceProfile, "IN_MEMORY") == 0)
	{
		*config = HashInMemoryConfig;
	}
	else if (strcmp(state->performanceProfile, "HIGH_PERFORMANCE") == 0)
	{
		*config = HashHighPerformanceConfig;
	}
	else if (strcmp(state->performanceProfile, "LOW_MEMORY") == 0)
	{
		*config = HashLowMemoryConfig;
	}
	else if (strcmp(state->performanceProfile, "BALANCED") == 0)
	{
		*config = HashBalancedConfig;
	}
	else
	{
		if (strcmp(state->performanceProfile, "DEFAULT") != 0)
			fprintf(stderr,
				VMODFOD_UNRECOGNIZED_PERF_PROFILE_MSG_FORMAT,
				state->performanceProfile);
		*config = HashDefaultConfig;
	}

	// Update the config options with explicitly set values
	if (state->drift.set) {
		config->drift = state->drift.value;
	}
	if (state->difference.set) {
		config->difference = state->difference.value;
	}
	if (state->usePerformanceGraph.set) {
		config->usePerformanceGraph = state->usePerformanceGraph.value;
	}
	if (state->usePredictiveGraph.set) {
		config->usePredictiveGraph = state->usePredictiveGraph.value;
	}
	if (state->allowUnmatched.set) {
		config->b.allowUnmatched = state->allowUnmatched.value;
	}
	if (state->maxConcurrency.set) {
		config->strings.concurrency = state->maxConcurrency.value;
		config->components.concurrency = state->maxConcurrency.value;
		config->maps.concurrency = state->maxConcurrency.value;
		config->properties.concurrency = state->maxConcurrency.value;
		config->values.concurrency = state->maxConcurrency.value;
		config->profiles.concurrency = state->maxConcurrency.value;
		config->nodes.concurrency = state->maxConcurrency.value;
		config->profileOffsets.concurrency = state->maxConcurrency.value;
	}

	// Each setting was checked when it was made.
	state->signatureOptions = state->signatureSettings;
}

static const char* skipComponentName(const char *headerName)
{
	// Skip the first uppercase character.
	headerName++;
	while (headerName[0] >= 'a' && headerName[0] <= 'z') {
		headerName++;
	}
	return headerName;
}

/**
 * Gets the name of the response header a SetHeader property gives values
 * for, such as Accept-CH for SetHeaderBrowserAccept-CH.
 * @param available the properties available in the data set
 * @param index the index of the property in available
 * @return the header name, or NULL if the property is not a SetHeader one
 */
static const char *getSetHeaderName(
	PropertiesAvailable *available,
	uint32_t index)
{
	const char *propertyName = STRING(available->items[index].name.data.ptr);
	if (propertyName == NULL ||
		strncmp(propertyName, "SetHeader", strlen("SetHeader")) != 0 ||
		propertyName[strlen("SetHeader")] == '\0') {
		return NULL;
	}
	return skipComponentName(propertyName + strlen("SetHeader"));
}

/**
 * Logs the exception and the status, if a load or reload failed.
 * @param exception the exception
 * @param status the status of the load or reload
 * @param filePath the path to the data file
 */
static void logReloadFailure(
	Exception *exception,
	StatusCode status,
	const char *filePath)
{
	if (EXCEPTION_FAILED) {
		logExceptionMessage(exception);
	}
	if (status != SUCCESS) {
		// The data set already loaded stays in use.
		loadFileError(status, filePath);
	}
}

/**
 * Fails the VCL method that called start, with the reason the data file
 * could not be used. In vcl_init this stops the VCL loading, and Varnish
 * carries on with the VCL it had. Elsewhere the request fails.
 * @param ctx the context
 * @param status the status of the load
 * @param filePath the path to the data file
 */
static void startFailed(
	const struct vrt_ctx *ctx,
	StatusCode status,
	const char *filePath)
{
	const char *message = StatusGetMessage(status, filePath);
	VRT_fail(ctx, "vmod_fiftyonedegrees: %s",
		message == NULL ? "The data file could not be used." : message);
	if (message != NULL) {
		fiftyoneDegreesFree((void *)message);
	}
}

/**
 * Whether a list of properties names one that the signature headers of a
 * request give, being an AgentSignature property or IsCrawler. The data file
 * does not need to have it.
 * @param names the list, or NULL
 * @return true if the list names one
 */
static bool namesSignatureProperty(const char *names)
{
	bool found = false;
	char *copy, *name, *next = NULL;
	if (names == NULL) {
		return false;
	}
	copy = strdup(names);
	if (copy == NULL) {
		return false;
	}
	for (name = strtok_r(copy, FIFTYONE_DEGREES_PROPERTIES_SEPARATORS, &next);
		name != NULL && found == false;
		name = strtok_r(NULL, FIFTYONE_DEGREES_PROPERTIES_SEPARATORS, &next)) {
		found = WebBotAuthGetPropertyFromName(name) !=
				FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY_UNKNOWN ||
			StringCompare(name, FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY) == 0;
	}
	free(copy);
	return found;
}

/**
 * The name to initialise a data set with where every property named comes from
 * the signature headers. The device id is not a property of the data file, so
 * the data set then has no properties, as none of its own were named.
 */
#define VMODFOD_NO_PROPERTIES "DeviceId"

/**
 * VMOD Function
 * Start the 51Degrees module using the data file provided. In vcl_init, or
 * when the VCL has no data set, this loads the data set with the settings
 * made before it. Elsewhere requests may be using the data set, so a later
 * start replaces it with the given file as reload does, and keeps the data
 * set in use if the file cannot be used. A load that cannot use the file
 * fails the method that called start, as startFailed describes.
 * @param ctx the context
 * @param priv the private memory pointer for the VCL
 * @param filePath the path to the data file to be used
 */
void vmod_start(
	const struct vrt_ctx *ctx,
	struct vmod_priv *priv,
	VCL_STRING filePath)
{
	vmodfod_state *state = (vmodfod_state *)priv->priv;
	StatusCode status;
	EXCEPTION_CREATE;
	PropertiesRequired properties = PropertiesDefault;

	pthread_mutex_lock(&state->lock);

	if (filePath == NULL || *filePath == '\0') {
		if (state->status == SUCCESS && ctx->method != VCL_MET_INIT) {
			// The data set already loaded stays in use.
			fprintf(stderr, VMODFOD_MSG_FORMAT,
				"start needs the path of a data file.");
		}
		else {
			VRT_fail(ctx,
				"vmod_fiftyonedegrees: start needs the path of a data file.");
		}
		pthread_mutex_unlock(&state->lock);
		return;
	}

	if (state->status == SUCCESS && ctx->method != VCL_MET_INIT) {
		status = HashReloadManagerFromFile(
			&state->manager,
			filePath,
			exception);
		logReloadFailure(exception, status, filePath);
		pthread_mutex_unlock(&state->lock);
		return;
	}

	// In vcl_init no request uses the VCL, and the state is not yet listed
	// for other VCLs, so the data set can be freed and loaded again.
	freeDataSet(state);

	// Initialise the config object
	initConfig(state);
	properties.string = state->requiredProperties;

	// Initialise the resource manager
	status = HashInitManagerFromFile(
		&state->manager,
		&state->config,
		&properties,
		filePath,
		exception);
	if (status == REQ_PROP_NOT_PRESENT &&
		namesSignatureProperty(state->requiredProperties)) {
		EXCEPTION_CLEAR;
		properties.string = VMODFOD_NO_PROPERTIES;
		status = HashInitManagerFromFile(
			&state->manager,
			&state->config,
			&properties,
			filePath,
			exception);
	}
	if (status != SUCCESS) {
		// The library gives a failure in the exception as the status too.
		startFailed(ctx, status, filePath);
		pthread_mutex_unlock(&state->lock);
		return;
	}
	__atomic_store_n(&state->status, SUCCESS, __ATOMIC_RELEASE);

	pthread_mutex_lock(&startedLock);
	state->startOrder = ++startCount;
	if (state->warm == true) {
		listState(state);
	}
	pthread_mutex_unlock(&startedLock);

	pthread_mutex_unlock(&state->lock);
}

/**
 * VMOD Function
 * Reload resource manager using the input file path. If no file path is given,
 * or it is empty, the original data file will be used.
 * @param ctx the context
 * @param a the vmod argument which contains the private memory pointer for
 * the VCL and the file path.
 */
void vmod_reload(const struct vrt_ctx *ctx, struct VARGS(reload) *a) {
	StatusCode status;
	DataSetBase *dataset;
	char *filePath = NULL;
	vmodfod_state *state = getStarted(ctx, a->arg1);
	if (state == NULL) {
		return;
	}

	EXCEPTION_CREATE
	pthread_mutex_lock(&state->lock);
	// A path that is not given, or is empty, reloads the original file, as
	// in the IP Intelligence module.
	if (a->valid_filePath && a->filePath != NULL && *a->filePath != '\0') {
		// Reload the manager from the given file
		status = HashReloadManagerFromFile(
			&state->manager,
			a->filePath,
			exception);
		logReloadFailure(exception, status, a->filePath);
	}
	else
	{
		// Keep the name of the original file for a message, as the reload
		// releases the data set that holds it.
		dataset = DataSetGet(&state->manager);
		filePath = strdup(dataset->masterFileName);
		DataSetRelease(dataset);
		// Reload the manager from the original file
		status = HashReloadManagerFromOriginalFile(
			&state->manager,
			exception);
		logReloadFailure(
			exception,
			status,
			filePath == NULL ? "the original data file" : filePath);
		free(filePath);
	}
	pthread_mutex_unlock(&state->lock);
}

/** The character between the names in a list of properties. */
#define VMODFOD_PROPERTY_SEPARATOR ','

/**
 * Whether a character is white space around a name in a list of properties.
 * @param c the character
 * @return true for a space or a tab
 */
static bool isSpaceAroundName(char c)
{
	return c == ' ' || c == '\t';
}

/**
 * Finds the names in a comma separated list of properties. Spaces and tabs
 * around a name are not part of it. An empty name is kept, so that each value
 * stays in the place of the name it is for, and an empty list has no names.
 * Counting and splitting both happen here, so the array is always the size
 * the count gives.
 * @param names the list, which is changed only when an array is given
 * @param array NULL to count the names, or an array the size of the count, to
 * end each name in place and point an element at it
 * @return the number of names
 */
static int findPropertyNames(char *names, char **array)
{
	int count = 0;
	char *start, *end, *next;
	if (names == NULL || *names == '\0') {
		return 0;
	}
	for (start = names; ; start = next + 1) {
		next = strchr(start, VMODFOD_PROPERTY_SEPARATOR);
		end = next == NULL ? start + strlen(start) : next;
		while (start < end && isSpaceAroundName(*start)) {
			start++;
		}
		while (end > start && isSpaceAroundName(end[-1])) {
			end--;
		}
		if (array != NULL) {
			*end = '\0';
			array[count] = start;
		}
		count++;
		if (next == NULL) {
			return count;
		}
	}
}

/**
 * Copies a list of properties to the start of reserved workspace, and points
 * an array of names at the copy. The copy can be changed, unlike the list.
 * The array follows the copy, aligned for a pointer as the workspace is.
 * @param list the list, where NULL is a list of one empty name, which gives
 * N/A as a name that is not a property does
 * @param p the start of the reserved workspace
 * @param u the length of the reserved workspace
 * @param array set to the array of names
 * @param count set to the number of names
 * @return the length used by the copy and the array, or 0 if they do not fit
 */
static unsigned copyPropertyNames(
	const char *list,
	char *p,
	unsigned u,
	char ***array,
	int *count)
{
	unsigned v;
	bool notSet = list == NULL;
	// A length of u or more means the copy and its null terminator do not
	// fit.
	v = snprintf(p, u, "%s", notSet ? "" : list);
	if (v >= u) {
		return 0;
	}
	// Skip over the null terminator.
	v = PRNDUP(v + 1);
	*count = notSet ? 1 : findPropertyNames(p, NULL);
	if (v > u || (unsigned)*count > (u - v) / sizeof(char *)) {
		return 0;
	}
	*array = (char **)(p + v);
	if (notSet) {
		(*array)[0] = p;
	}
	else {
		findPropertyNames(p, *array);
	}
	return v + sizeof(char *) * *count;
}

/**
 * Method used to get the number of required properties
 * @param results
 * @return number of required properties
 */
static int getRequiredPropertyCount(
	ResultsHash *results) {
	return ((DataSetHash *)results->b.b.dataSet)->b.b.available->count;
}

/**
 * Method used to get the name of the required property at the given index
 * @param results the match results
 * @param index index of the target property
 * @return the required property name
 */
static const char *getRequiredPropertyName(
	ResultsHash *results,
	int index) {
	return STRING(((DataSetHash *)results->b.b.dataSet)->b.b.available->items[index].name.data.ptr);
}

/**
 * Method used to get the index the reads take for the required property at
 * the given index. The required properties are sorted by name, and the reads
 * take the place of the property among the names the module was started
 * with, which is the same place only when no names were given.
 * @param results the match results
 * @param index index of the target property
 * @return the index to read the property with
 */
static int getRequiredPropertyReadIndex(
	ResultsHash *results,
	int index) {
	return ((DataSetHash *)results->b.b.dataSet)->b.b.available->items[index].requiredPropertyIndex;
}

/** The string between the values of a property with several values. */
#define VMODFOD_VALUE_SEPARATOR "|"

/** The string between the parts of a header value. */
#define VMODFOD_HEADER_SEPARATOR ","

/**
 * Method used to obtain the required property value by using its' index.
 * The buffer is always left null terminated if it has any space.
 * @param results the match results
 * @param requiredPropertyIndex the index to read the property with, from
 * getRequiredPropertyReadIndex
 * @param p buffer which will hold the value
 * @param u the size of the buffer
 * @param logMissing true if missing values should be logged
 * @param separator the string to write between the values of a property with
 * several values
 * @return the number of characters written, excluding the null terminator,
 * or u if the value does not fit in the buffer
 */
static unsigned writeValue(
	ResultsHash *results,
	int requiredPropertyIndex,
	char *p,
	unsigned u,
	bool logMissing,
	char *separator) {
	size_t count;
	unsigned length = 0;
	bool hasValues = false;

	if (u == 0) {
		// Not even a null terminator fits.
		return u;
	}
	// The value is empty unless values are written below. The last byte is
	// cleared too, so the string is terminated even when the values fill all
	// the bytes before it and no terminator is written after them.
	p[0] = '\0';
	p[u - 1] = '\0';

	EXCEPTION_CREATE;
	// Get property hasValues status
	hasValues = RESULTS_HASH_GET_HAS_VALUES(results, requiredPropertyIndex, exception);
	if (EXCEPTION_OKAY) {
		// Check if property has values
		if (hasValues) {
			// Print value to buffer
			count = ResultsHashGetValuesStringByRequiredPropertyIndex(
				results,
				requiredPropertyIndex,
				p,
				u,
				separator,
				exception);
			if (EXCEPTION_FAILED) {
				logExceptionMessage(exception);
				p[0] = '\0';
			}
			else {
				length = vmodfodValueLength(p, u, count);
			}
		}
		else
		{
			if (logMissing == true) {
				// Get the reason message for property having no values
				const char *reasonMessage = fiftyoneDegreesResultsHashGetNoValueReasonMessage(
						fiftyoneDegreesResultsHashGetNoValueReason(results, 
							requiredPropertyIndex,
							exception));
				// Check exception and set message appropriately.
				if (EXCEPTION_FAILED)
					reasonMessage = "Failed to obtain the reason";

				// Print a message to indicate that property has no values.
				String *name = PropertiesGetNameFromRequiredIndex(
					((DataSetHash *)results->b.b.dataSet)->b.b.available,
					requiredPropertyIndex);
				fprintf(stderr,
					VMODFOD_PROP_NO_VALUES_MSG_FORMAT,
					STRING(name),
					reasonMessage);
			}
		}
	}
	else
	{
		logExceptionMessage(exception);
	}

	return length;
}

/**
 * Method used to check whether the name is one of the match metrics, which
 * are read from the results rather than from the properties of the data set.
 * @param name the name to check
 * @return true if the name is a match metric
 */
static bool isMatchMetric(const char *name) {
	return StringCompare(name, "Iterations") == 0 ||
		StringCompare(name, "Drift") == 0 ||
		StringCompare(name, "Difference") == 0 ||
		StringCompare(name, "Method") == 0 ||
		StringCompare(name, "UserAgents") == 0 ||
		StringCompare(name, "MatchedNodes") == 0;
}

/**
 * Method used to walk every graph the results have not yet walked, so that
 * the match metrics, which the walks set in the results, can be read. Unless
 * the module was started with its properties named, a graph is walked only
 * when a property of its component is first read.
 * @param results the match results
 * @return true if no walk failed, otherwise false, with the failure logged
 */
static bool evaluateAll(ResultsHash *results) {
	EXCEPTION_CREATE;
	ResultsEvaluateAll(&results->b.b, exception);
	if (EXCEPTION_FAILED) {
		logExceptionMessage(exception);
		return false;
	}
	return true;
}

/**
 * Get the value of a header line, if the line is the header named.
 * @param hp the request or response the line is in
 * @param index the index of the line in hp
 * @param headerName the name of the header
 * @param length the length of the name
 * @return the value without the white space before it, or NULL if the line is
 * another header
 */
static char *getHeaderValueAt(
	const struct http *hp,
	int index,
	const char *headerName,
	size_t length)
{
	char *value = (char *)hp->hd[index].b;
	if (value == NULL ||
		StringCompareLength(value, headerName, length) != 0 ||
		value[length] != ':') {
		return NULL;
	}
	value += length + 1;
	while (*value == ' ' || *value == '\t') {
		value++;
	}
	return value;
}

/** The name of the header that holds the signatures of a request. */
#define VMODFOD_SIGNATURE "Signature"
/** The name of the header that says what each signature covers. */
#define VMODFOD_SIGNATURE_INPUT "Signature-Input"
/** The name of the header that says who made each signature. */
#define VMODFOD_SIGNATURE_AGENT "Signature-Agent"
/** The name of the header that says which host the request is for. */
#define VMODFOD_HOST "Host"
/** What joins the lines of a header sent on more than one. */
#define VMODFOD_LINE_SEPARATOR ", "
/** The number of headers whose lines are joined to read a signature. */
#define VMODFOD_SIGNATURE_HEADERS 3

/**
 * What the headers of a request say about its Web Bot Auth signature. Set it
 * up with initSignature. The headers are read by getSignature the first time a
 * property needs them, and freeSignature frees what that took.
 */
typedef struct vmodfod_signature_t {
	const struct vrt_ctx *ctx; /**< The context the request is in */
	const WebBotAuthOptions *options; /**< The settings the VCL started with */
	bool read; /**< Whether the headers have been read */
	WebBotAuthResult result; /**< What they say. Its text is part of the
							 headers, or of the copies in joined. */
	char *joined[VMODFOD_SIGNATURE_HEADERS]; /**< Copies of the headers sent
											 on more than one line */
	int joinedCount; /**< Number of copies */
} vmodfod_signature;

/**
 * Set up a signature to be read when a property needs it.
 * @param signature the signature to set up
 * @param ctx the context
 * @param state the state whose data set and settings the VCL uses
 */
static void initSignature(
	vmodfod_signature *signature,
	const struct vrt_ctx *ctx,
	const vmodfod_state *state)
{
	signature->ctx = ctx;
	signature->options = &state->signatureOptions;
	signature->read = false;
	signature->joinedCount = 0;
}

/**
 * Free what reading a signature took.
 * @param signature the signature
 */
static void freeSignature(vmodfod_signature *signature)
{
	while (signature->joinedCount > 0) {
		free(signature->joined[--signature->joinedCount]);
	}
}

/**
 * Get the headers the signature is read from, as VCL has left them. On the
 * backend side these are the headers of the request to the backend, which
 * Varnish copies from those of the client. There are none in vcl_init.
 * @param ctx the context
 * @return the headers, or NULL if there is no request
 */
static const struct http *getSignatureHeaders(const struct vrt_ctx *ctx)
{
	return ctx->http_req != NULL ? ctx->http_req : ctx->http_bereq;
}

/**
 * Find the next line of a header.
 * @param hp the request
 * @param index the index of the line to start at, moved past the line found
 * @param headerName the name of the header
 * @param line set to the value without the spaces and tabs around it
 * @return true if there is such a line
 */
static bool nextHeaderLine(
	const struct http *hp,
	int *index,
	const char *headerName,
	WebBotAuthField *line)
{
	const size_t nameLength = strlen(headerName);
	const char *value, *end;
	while (*index < hp->nhd) {
		value = getHeaderValueAt(hp, *index, headerName, nameLength);
		end = hp->hd[(*index)++].e;
		if (value != NULL) {
			while (end > value && (end[-1] == ' ' || end[-1] == '\t')) {
				end--;
			}
			line->text = value;
			line->length = (size_t)(end - value);
			return true;
		}
	}
	return false;
}

/**
 * Measure a header as one value. The lines of a header sent on more than one
 * are joined with a comma and a space in the order they came, as RFC 9110
 * section 5.2 says. An empty line is a value too, so it keeps its comma, and a
 * value with a leading, trailing, or double comma can't be read, by RFC 9651
 * section 4.2.2. A header whose whole value is empty is the same as none, as
 * RFC 9651 section 3.2 has no header for an empty Dictionary. Nothing is
 * allocated.
 * @param hp the request
 * @param headerName the name of the header
 * @param field set to the length of the whole value and the text of the first
 * line, which is the whole value where there is only one. The text is NULL if
 * the request does not have the header, or has it with no value.
 * @return the number of lines
 */
static int measureHeader(
	const struct http *hp,
	const char *headerName,
	WebBotAuthField *field)
{
	WebBotAuthField line;
	int index = HTTP_HDR_FIRST, lines = 0;
	field->text = NULL;
	field->length = 0;
	while (nextHeaderLine(hp, &index, headerName, &line)) {
		if (lines == 0) {
			field->text = line.text;
		}
		else {
			field->length += sizeof(VMODFOD_LINE_SEPARATOR) - 1;
		}
		field->length += line.length;
		lines++;
	}
	if (field->length == 0) {
		field->text = NULL;
	}
	return lines;
}

/**
 * Write a header as the one value measureHeader measured.
 * @param hp the request
 * @param headerName the name of the header
 * @param to where to write the value, which gets no null terminator
 */
static void writeHeader(const struct http *hp, const char *headerName, char *to)
{
	WebBotAuthField line;
	int index = HTTP_HDR_FIRST;
	bool first = true;
	while (nextHeaderLine(hp, &index, headerName, &line)) {
		if (first == false) {
			memcpy(to,
				VMODFOD_LINE_SEPARATOR,
				sizeof(VMODFOD_LINE_SEPARATOR) - 1);
			to += sizeof(VMODFOD_LINE_SEPARATOR) - 1;
		}
		memcpy(to, line.text, line.length);
		to += line.length;
		first = false;
	}
}

/**
 * Read a header as one value. A copy is made only where it is on more than
 * one line.
 * @param signature the signature the header is for, which keeps any copy
 * @param hp the request
 * @param headerName the name of the header
 * @param field set to the value, with NULL text if the request does not have
 * the header
 * @return false if there was not enough memory
 */
static bool readHeader(
	vmodfod_signature *signature,
	const struct http *hp,
	const char *headerName,
	WebBotAuthField *field)
{
	char *copy;
	if (measureHeader(hp, headerName, field) <= 1) {
		return true;
	}
	copy = (char *)ALLOCATE_HEADER(field->length);
	if (copy == NULL) {
		return false;
	}
	writeHeader(hp, headerName, copy);
	signature->joined[signature->joinedCount++] = copy;
	field->text = copy;
	return true;
}

/**
 * Set a value of the request from a string.
 * @param field the value to set
 * @param text the string, or NULL where the request does not have the value
 */
static void setField(WebBotAuthField *field, const char *text)
{
	field->text = text;
	field->length = text == NULL ? 0 : strlen(text);
}

/**
 * Read the parts of the request other than the signature headers that a
 * signature can cover. On the client side they are those of the request as it
 * arrived, so a change VCL makes to them changes no answer.
 * @param ctx the context
 * @param request the request to set the parts of
 */
static void readRequestLine(
	const struct vrt_ctx *ctx,
	WebBotAuthRequest *request)
{
	int index = HTTP_HDR_FIRST;
	const char *mark;
	const struct http *hp = vmodfodReceivedRequest(ctx);

	setField(&request->protocol, vmodfodReceivedScheme(ctx));
	if (hp == NULL) {
		return;
	}
	nextHeaderLine(hp, &index, VMODFOD_HOST, &request->host);
	setField(&request->method, hp->hd[HTTP_HDR_METHOD].b);
	setField(&request->path, hp->hd[HTTP_HDR_URL].b);
	if (request->path.text == NULL) {
		return;
	}
	mark = (const char *)memchr(
		request->path.text, '?', request->path.length);
	if (mark == NULL) {
		// A request with no query has an empty one, as the Pipeline
		// specification's server.request-query is.
		setField(&request->query, "");
	}
	else {
		setField(&request->query, mark + 1);
		request->path.length = (size_t)(mark - request->path.text);
	}
}

/**
 * Set the answer for headers there was not enough memory to join, which is
 * the one WebBotAuthEvaluate gives where it runs out of memory: Unverified
 * with the reason DirectoryUnavailable, and no other values. The headers
 * could not be read, so the request is not known to carry a signature.
 * @param result the answer to set
 */
static void setNotRead(WebBotAuthResult *result)
{
	const fiftyoneDegreesWebBotAuthNoValue noValue =
		FIFTYONE_DEGREES_WEB_BOT_AUTH_NO_VALUE_NOT_CARRIED;
	memset(result, 0, sizeof(*result));
	result->status = FIFTYONE_DEGREES_WEB_BOT_AUTH_STATUS_UNVERIFIED;
	result->reason =
		FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_DIRECTORY_UNAVAILABLE;
	result->agent.noValue = noValue;
	result->keyId.noValue = noValue;
	result->algorithm.noValue = noValue;
	result->nonce.noValue = noValue;
	result->created.noValue = noValue;
	result->expires.noValue = noValue;
}

/**
 * Get what the headers of the request say about its Web Bot Auth signature,
 * reading them the first time, so one lookup reads them once however many
 * properties it gives. No signature is verified and no key directory is
 * fetched. A request with neither signature header is answered before
 * anything is read or allocated.
 * @param signature the signature
 * @return the answer
 */
static const WebBotAuthResult *getSignature(vmodfod_signature *signature)
{
	WebBotAuthRequest request;
	const struct http *hp = getSignatureHeaders(signature->ctx);

	if (signature->read) {
		return &signature->result;
	}
	signature->read = true;
	memset(&request, 0, sizeof(request));
	if (hp != NULL) {
		measureHeader(hp, VMODFOD_SIGNATURE, &request.signature);
		measureHeader(hp, VMODFOD_SIGNATURE_INPUT, &request.signatureInput);
	}
	if (request.signature.text != NULL && request.signatureInput.text != NULL) {
		if (readHeader(
				signature,
				hp,
				VMODFOD_SIGNATURE,
				&request.signature) == false ||
			readHeader(
				signature,
				hp,
				VMODFOD_SIGNATURE_INPUT,
				&request.signatureInput) == false ||
			readHeader(
				signature,
				hp,
				VMODFOD_SIGNATURE_AGENT,
				&request.signatureAgent) == false) {
			fprintf(stderr,
				"vmod_fiftyonedegrees: Insufficient memory allocated.\n");
			setNotRead(&signature->result);
			return &signature->result;
		}
		readRequestLine(signature->ctx, &request);
	}
	else {
		// One header without the other is malformed whatever it holds, so
		// its lines are not joined.
		request.signature.length = 0;
		request.signatureInput.length = 0;
	}

	EXCEPTION_CREATE;
	WebBotAuthEvaluate(
		&request,
		signature->options,
		(int64_t)time(NULL),
		&signature->result,
		exception);
	if (EXCEPTION_FAILED) {
		logExceptionMessage(exception);
	}
	return &signature->result;
}

/**
 * Record why the request gives no value for a property, as a Debug record in
 * the Varnish log. There is no log in vcl_init, so nothing is recorded there.
 * @param ctx the context
 * @param name the name of the property
 * @param message why there is no value
 */
static void logNoValue(
	const struct vrt_ctx *ctx,
	const char *name,
	const char *message)
{
	if (ctx->vsl != NULL) {
		VSLb(ctx->vsl,
			SLT_Debug,
			"vmod_fiftyonedegrees: %s has no value: %s",
			name,
			message);
	}
}

/**
 * Write what is given for a property that is not available, being one the
 * module does not have, or an AgentSignature property that the request gives
 * no value for. This is the one place that says what that looks like.
 * @param p pointer to the point in workspace memory to print to
 * @param u the length of the available memory to write to
 * @return the number of characters written, excluding the null terminator.
 * A result of u or more means the text does not fit.
 */
static unsigned writeNotAvailable(char *p, unsigned u)
{
	return snprintf(p, u, FIFTYONEDEGREES_PROPERTY_NOT_FOUND);
}

/**
 * Get why the request gives no value for an AgentSignature property.
 * @param signature the signature of the request
 * @param property the property
 * @return the message, or NULL if there is a value
 */
static const char *getNoSignatureValueMessage(
	vmodfod_signature *signature,
	WebBotAuthProperty property)
{
	const WebBotAuthResult *result = getSignature(signature);
	return WebBotAuthNoValueGetMessage(WebBotAuthGetNoValue(result, property));
}

/**
 * Write the value of an AgentSignature property, which comes from the headers
 * of the request and not from the data file. Why there is no value goes to the
 * log.
 * @param signature the signature of the request
 * @param property the property
 * @param p pointer to the point in workspace memory to print the value
 * @param u the length of the available memory to write to
 * @param written set to the number of characters written, excluding the null
 * terminator. A result of u or more means the value does not fit.
 * @return false if there is no value, where nothing is written
 */
static bool writeSignatureValue(
	vmodfod_signature *signature,
	WebBotAuthProperty property,
	char *p,
	unsigned u,
	unsigned *written)
{
	bool hasValue;
	const char *message = getNoSignatureValueMessage(signature, property);
	if (message != NULL) {
		logNoValue(
			signature->ctx,
			WebBotAuthGetPropertyName(property),
			message);
		return false;
	}
	*written = (unsigned)WebBotAuthGetValueString(
		getSignature(signature),
		property,
		p,
		u,
		&hasValue);
	return true;
}

/**
 * Whether the request carries a Web Bot Auth signature, being a Signature and
 * a Signature-Input header with at least one signature tagged web-bot-auth,
 * whether or not it would verify.
 * @param signature the signature of the request
 * @return true if the request carries one
 */
static bool carriesSignature(vmodfod_signature *signature)
{
	return getSignature(signature)->carriesSignature;
}

/**
 * Write the values for the required property to the workspace memory.
 * @param results the results to get the values from
 * @param requiredPropertyName name of the required property
 * @param p pointer to the point in workspace memory to print the values
 * @param u the length of the available memory to write to
 * @param signature the signature of the request, which gives the AgentSignature
 * properties, and makes IsCrawler True where the request carries a Web Bot Auth
 * signature, whatever the results say and whether or not the data set has it
 * @return the number of characters written, excluding the null terminator.
 * A result of u or more means the value does not fit.
 */
unsigned getValue(
	ResultsHash *results,
	char *requiredPropertyName,
	char *p,
	unsigned u,
	vmodfod_signature *signature)
{
	int i;
	unsigned v;
	char *currentPropertyName;
	bool found = false;
	WebBotAuthProperty signatureProperty =
		WebBotAuthGetPropertyFromName(requiredPropertyName);

	if (signatureProperty != FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY_UNKNOWN)
	{
		if (writeSignatureValue(
			signature, signatureProperty, p, u, &v) == false) {
			v = writeNotAvailable(p, u);
		}
	}
	else if (StringCompare(
		requiredPropertyName,
		FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY) == 0 &&
		carriesSignature(signature))
	{
		v = snprintf(p, u, "%s", FIFTYONE_DEGREES_WEB_BOT_AUTH_VALUE);
	}
	else if (isMatchMetric(requiredPropertyName) && evaluateAll(results) == false)
	{
		// The metrics are not known if a walk failed, so the value is empty.
		snprintf(p, u, "%c", '\0');
		v = 0;
	}
	else if (StringCompare(requiredPropertyName, "Iterations") == 0)
	{
		v = snprintf(p, u, "%d", results->items->iterations);
	}
	else if (StringCompare(requiredPropertyName, "Drift") == 0)
	{
		v = snprintf(p, u, "%d", results->items->drift);
	}
	else if (StringCompare(requiredPropertyName, "Difference") == 0)
	{
		v = snprintf(p, u, "%d", results->items->difference);
	}
	else if (StringCompare(requiredPropertyName, "Method") == 0)
	{
		const char *method;
		switch (results->items->method) {
			case FIFTYONE_DEGREES_HASH_MATCH_METHOD_PERFORMANCE:
				method = "PERFORMANCE";
				break;
			case FIFTYONE_DEGREES_HASH_MATCH_METHOD_COMBINED:
				method = "COMBINED";
				break;
			case FIFTYONE_DEGREES_HASH_MATCH_METHOD_PREDICTIVE:
				method = "PREDICTIVE";
				break;
			case FIFTYONE_DEGREES_HASH_MATCH_METHOD_NONE:
			default:
				method = "NONE";
				break;
		}
		v = snprintf(p, u, "%s", method);	
	}
	else if (StringCompare(requiredPropertyName, "UserAgents") == 0)
	{
		v = snprintf(p, u, "%s", results->items->b.matchedUserAgent);
	}
	else if (StringCompare(requiredPropertyName, "MatchedNodes") == 0)
	{
		v = snprintf(p, u, "%d", results->items->matchedNodes);
	}
	else if (StringCompare(requiredPropertyName, "DeviceId") == 0)
	{
		EXCEPTION_CREATE;
		char deviceId[40];
		HashGetDeviceIdFromResults(
			results,
			deviceId,
			sizeof(deviceId),
			exception);
		if (EXCEPTION_FAILED) {
			logExceptionMessage(exception);
			// Print a null terminator to indicate that the value is empty
			snprintf(p, u, "%c", '\0');
			v = 0;
		}
		else
		{
			v = snprintf(p, u, "%s", deviceId);
		}	
	}
	else {
		v = 0;
		// Property is not a match metric, so search the required properties.
		for (i = 0; i < getRequiredPropertyCount(results); i++)
		{
			currentPropertyName =
				(char*)getRequiredPropertyName(results, i);
			if (StringCompare(currentPropertyName, requiredPropertyName) == 0)
			{
				// This if the property we want, so write the values to the
				// workspace
				v += writeValue(
					results,
					getRequiredPropertyReadIndex(results, i),
				    p,
					u,
					true,
					VMODFOD_VALUE_SEPARATOR);
				// Found the property, so stop looking.
				found = true;
				break;
			}
		}
		if (!found)
			// Property was not found, so set value accordingly.
			v = writeNotAvailable(p, u);
	}
	return v;
}

/**
 * Write the values for all the requested properties to the workspace memory.
 * @param p pointer to the point in workspace memory to print the values
 * @param u the length of the available memory to write to
 * @param results the matched results to get the values from
 * @param propertiesArray the array of property names to write the values of
 * @param propertiesCount the number of properties in the array
 * @param delimiter the string to write between the values of properties
 * @param signature the signature of the request
 * @return the number of characters written, excluding the null terminator,
 * or u if the values do not fit
 */
static unsigned printValuesToWorkspace(
	char *p,
	unsigned u,
	ResultsHash *results,
	char **propertiesArray,
	int propertiesCount,
	const char *delimiter,
	vmodfod_signature *signature)
{
	int i;
	unsigned v = 0;
	if (u == 0) {
		return u;
	}
	// The string is empty if there are no properties.
	p[0] = '\0';
	for (i = 0; i < propertiesCount; i++)
	{
		if (i != 0) {
			v += snprintf(p + v, u - v, "%s", delimiter);
			if (v >= u) {
				// No space left for the rest of the values.
				return u;
			}
		}
		v += getValue(
			results,
			propertiesArray[i],
			p + v,
			u - v,
			signature);
		if (v >= u) {
			// No space left for the rest of the values.
			return u;
		}
	}

	return v;
}

/**
 * VMOD Function
 * Match the User-Agent provided, and return the values for the properties
 * requested for the matched device
 * @param ctx the context (the User-Agent does not come from here in this
 * instance, it is instead provided as an argument)
 * @param priv the private memory pointer for the VCL
 * @param userAgent the User-Agent string to match
 * @param propertyInputString the list of property names to return the values
 * @return the values of the requested properties for the device matched with
 * the supplied User-Agent
 */
VCL_STRING vmod_match_single(
	const struct vrt_ctx *ctx,
	struct vmod_priv *priv,
	VCL_STRING userAgent,
	VCL_STRING propertyInputString)
{
	// The pointer in workspace memory to print to.
	char *p;
	// The length of memory reserved, and the length that has been
	// printed respectively.
	unsigned u, v = 0;

	int propertiesCount;
	char **propertiesArray;
	char *returnString;

	vmodfod_signature signature;
	vmodfod_state *state = getStarted(ctx, priv);
	if (state == NULL) {
		return (NULL);
	}

	// Reserve some workspace.
	u = vmodfodReserve(ctx->ws, &p);

	v = copyPropertyNames(
		propertyInputString,
		p,
		u,
		&propertiesArray,
		&propertiesCount);
	if (v == 0) {
		WS_Release(ctx->ws, 0);
		return (NULL);
	}
	// Move over the names.
	returnString = p + v;

	// Get a results instance to work on.
	ResultsHash *results = ResultsHashCreate(&state->manager, 0);
	if (results == NULL) {
		fprintf(stderr, "vmod_fiftyonedegrees: Insufficient memory allocated.\n");
		WS_Release(ctx->ws, 0);
		return (NULL);
	}

	EXCEPTION_CREATE;
	// Carries out a match for the input User-Agent. VCL gives no string for a
	// header which is not in the request.
	if (userAgent == NULL) {
		userAgent = "";
	}
	ResultsHashFromUserAgent(
		results,
		userAgent,
		strlen(userAgent),
		exception);
	// Check exception and return
	if (EXCEPTION_FAILED) {
		logExceptionMessage(exception);
		ResultsHashFree(results);
		WS_Release(ctx->ws, 0);
		return (NULL);
	}

	// Only the User-Agent given is matched, but a Web Bot Auth signature
	// belongs to the request, so it counts here as it does for every lookup.
	initSignature(&signature, ctx, state);
	v += printValuesToWorkspace(
		p + v,
		u - v,
		results,
		propertiesArray,
		propertiesCount,
		getDelimiter(priv, state),
		&signature);
	freeSignature(&signature);
	// Skip over the null terminator
	v++;

	ResultsHashFree(results);

	if (v > u) {
		// No space, reset and leave.
		WS_Release(ctx->ws, 0);
		return (NULL);
	}

	WS_Release(ctx->ws, v);
	return (returnString);
}

/**
 * Get the value of the header for the request or response context.
 * @param reqOrResp the request or response from the context (e.g.
 * ctx->http_req)
 * @param headerName the name of the header to get the value for
 * @return the value of the header
 */
static char *searchHeaders(const struct http *reqOrResp, const char *headerName)
{
	char *value;
	size_t length = strlen(headerName);
	int i;
	for (i = 0; i < reqOrResp->nhd; i++)
	{
		value = getHeaderValueAt(reqOrResp, i, headerName, length);
		if (value != NULL) {
			return value;
		}
	}
	return NULL;
}

/** Start of the name of a cookie or query argument which overrides a property. */
#define VMODFOD_OVERRIDE_PREFIX "51D_"
/** The name of the User-Agent header. */
#define VMODFOD_USER_AGENT "User-Agent"
/** Start of the names of the User-Agent client hint headers. */
#define VMODFOD_CLIENT_HINT_PREFIX "Sec-CH-UA"

/**
 * Evidence from a request, with the strings made for it.
 */
typedef struct vmodfod_evidence_t {
	EvidenceKeyValuePairArray *pairs; /**< The evidence */
	char **strings; /**< Keys and values to free along with the evidence */
	int stringCount; /**< Number of strings */
} vmodfod_evidence;

/**
 * Convert a hexadecimal digit to its value.
 * @param c the digit
 * @return the value, or -1 if the character is not a hexadecimal digit
 */
static int hexValue(char c)
{
	if (c >= '0' && c <= '9') {
		return c - '0';
	}
	if (c >= 'a' && c <= 'f') {
		return c - 'a' + 10;
	}
	if (c >= 'A' && c <= 'F') {
		return c - 'A' + 10;
	}
	return -1;
}

/**
 * Find the value of a name in a list of name=value pairs, comparing the names
 * without regard to case.
 * @param list the start of the list
 * @param end the end of the list
 * @param separator the character between pairs
 * @param name the name to find
 * @param decode true to decode percent encoded characters in the value
 * @return a copy of the value to free, or NULL if the name is not found or the
 * value is empty
 */
static char *findPairValue(
	const char *list,
	const char *end,
	char separator,
	const char *name,
	bool decode)
{
	size_t nameLength = strlen(name);
	const char *pair = list, *pairEnd, *value;
	char *result, *to;

	while (pair < end) {
		while (pair < end && (*pair == ' ' || *pair == '\t')) {
			pair++;
		}
		pairEnd = memchr(pair, separator, (size_t)(end - pair));
		if (pairEnd == NULL) {
			pairEnd = end;
		}
		value = pair + nameLength;
		if (value < pairEnd
			&& *value == '='
			&& StringCompareLength(pair, name, nameLength) == 0) {
			value++;
			if (value == pairEnd) {
				return NULL;
			}
			result = (char *)malloc((size_t)(pairEnd - value) + 1);
			if (result == NULL) {
				return NULL;
			}
			to = result;
			while (value < pairEnd) {
				if (decode
					&& *value == '%'
					&& pairEnd - value > 2
					&& hexValue(value[1]) >= 0
					&& hexValue(value[2]) >= 0) {
					*to++ = (char)(hexValue(value[1]) * 16 + hexValue(value[2]));
					value += 3;
				}
				else {
					*to++ = *value++;
				}
			}
			*to = '\0';
			return result;
		}
		pair = pairEnd + 1;
	}
	return NULL;
}

/**
 * Find a query argument in the URL of the request.
 * @param ctx the context
 * @param name the name of the argument
 * @return a copy of the decoded value to free, or NULL if there is none
 */
static char *findQueryValue(const struct vrt_ctx *ctx, const char *name)
{
	const char *url = ctx->http_req->hd[HTTP_HDR_URL].b;
	const char *query, *end;
	if (url == NULL) {
		return NULL;
	}
	query = strchr(url, '?');
	if (query == NULL) {
		return NULL;
	}
	query++;
	end = strchr(query, '#');
	if (end == NULL) {
		end = query + strlen(query);
	}
	return findPairValue(query, end, '&', name, true);
}

/**
 * Find a cookie in the request. A request can have more than one Cookie header.
 * @param ctx the context
 * @param name the name of the cookie
 * @return a copy of the value to free, or NULL if there is none
 */
static char *findCookieValue(const struct vrt_ctx *ctx, const char *name)
{
	static const char cookie[] = "Cookie:";
	const struct http *req = ctx->http_req;
	const char *header;
	char *value;
	int i;
	for (i = HTTP_HDR_FIRST; i < req->nhd; i++) {
		header = req->hd[i].b;
		if (header != NULL
			&& StringCompareLength(header, cookie, sizeof(cookie) - 1) == 0) {
			header += sizeof(cookie) - 1;
			value = findPairValue(
				header,
				header + strlen(header),
				';',
				name,
				false);
			if (value != NULL) {
				return value;
			}
		}
	}
	return NULL;
}

/**
 * Add evidence whose value was made for this request.
 * @param evidence the evidence to add to
 * @param prefix where the value came from
 * @param key the key, which must last as long as the evidence
 * @param value the value, or NULL to add nothing. This is freed with the
 * evidence.
 */
static void addFoundEvidence(
	vmodfod_evidence *evidence,
	EvidencePrefix prefix,
	const char *key,
	char *value)
{
	if (value != NULL) {
		evidence->strings[evidence->stringCount++] = value;
		EvidenceAddString(evidence->pairs, prefix, key, value);
	}
}

/**
 * Add the query argument with the name of a piece of evidence.
 * @param ctx the context
 * @param evidence the evidence to add to
 * @param key the key, which must last as long as the evidence
 */
static void addQueryEvidence(
	const struct vrt_ctx *ctx,
	vmodfod_evidence *evidence,
	const char *key)
{
	addFoundEvidence(
		evidence,
		FIFTYONE_DEGREES_EVIDENCE_QUERY,
		key,
		findQueryValue(ctx, key));
}

/**
 * Free evidence from createEvidence.
 * @param evidence the evidence to free
 */
static void freeEvidence(vmodfod_evidence *evidence)
{
	int i;
	for (i = 0; i < evidence->stringCount; i++) {
		free(evidence->strings[i]);
	}
	free(evidence->strings);
	EvidenceFree(evidence->pairs);
}

/**
 * Check if a header is the User-Agent or a User-Agent client hint.
 * @param headerName the name of the header
 * @return true if it is one of those headers
 */
static bool isUserAgentOrClientHint(const char *headerName)
{
	return StringCompare(headerName, VMODFOD_USER_AGENT) == 0
		|| StringCompareLength(
			headerName,
			VMODFOD_CLIENT_HINT_PREFIX,
			sizeof(VMODFOD_CLIENT_HINT_PREFIX) - 1) == 0;
}

/**
 * Gather the evidence from the request. Every header the data set uses comes
 * from the header and from a query argument of the same name, and every
 * property which can be overridden comes from a cookie and a query argument.
 * @param ctx the context
 * @param dataSet the data set
 * @param clientHintsOnly true to leave out headers other than the User-Agent
 * and the User-Agent client hints
 * @param userAgent the User-Agent to use in place of the one in the request, or
 * NULL to use the request's
 * @param evidence set to the evidence, to free with freeEvidence
 * @return false if there was not enough memory
 */
static bool createEvidence(
	const struct vrt_ctx *ctx,
	DataSetHash *dataSet,
	bool clientHintsOnly,
	const char *userAgent,
	vmodfod_evidence *evidence)
{
	uint32_t i, headers, overrides = 0, capacity;
	const char *headerName, *propertyName;
	char *headerValue, *key;
	fiftyoneDegreesOverridable *overridable = dataSet->b.b.overridable;

	headers = dataSet->b.b.uniqueHeaders->count;
	if (overridable != NULL) {
		overrides = overridable->count;
	}
	capacity = (headers + overrides) * 2;

	evidence->stringCount = 0;
	evidence->pairs = EvidenceCreate(capacity);
	// Each pair has a value at most, and each override property a key too.
	evidence->strings = (char **)malloc(sizeof(char *) * (capacity + overrides + 1));
	if (evidence->pairs == NULL || evidence->strings == NULL) {
		if (evidence->pairs != NULL) {
			EvidenceFree(evidence->pairs);
		}
		free(evidence->strings);
		return false;
	}

	// There is no client request in vcl_init or on the backend side.
	if (ctx->http_req == NULL) {
		return true;
	}

	for (i = 0; i < headers; i++) {
		headerName = dataSet->b.b.uniqueHeaders->items[i].name;
		if (clientHintsOnly && !isUserAgentOrClientHint(headerName)) {
			continue;
		}
		if (userAgent != NULL
			&& StringCompare(headerName, VMODFOD_USER_AGENT) == 0) {
			EvidenceAddString(
				evidence->pairs,
				FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING,
				headerName,
				userAgent);
			continue;
		}
		headerValue = searchHeaders(ctx->http_req, headerName);
		if (headerValue != NULL) {
			EvidenceAddString(
				evidence->pairs,
				FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING,
				headerName,
				headerValue);
		}
		addQueryEvidence(ctx, evidence, headerName);
	}

	for (i = 0; i < overrides; i++) {
		propertyName = STRING(overridable->items[i].available->name.data.ptr);
		if (overridable->prefix) {
			key = (char *)malloc(
				sizeof(VMODFOD_OVERRIDE_PREFIX) + strlen(propertyName));
			if (key == NULL) {
				continue;
			}
			strcpy(key, VMODFOD_OVERRIDE_PREFIX);
			strcat(key, propertyName);
			evidence->strings[evidence->stringCount++] = key;
		}
		else {
			key = (char *)propertyName;
		}
		addFoundEvidence(
			evidence,
			FIFTYONE_DEGREES_EVIDENCE_COOKIE,
			key,
			findCookieValue(ctx, key));
		addQueryEvidence(ctx, evidence, key);
	}
	return true;
}

/**
 * Obtain the results from evidence in the request.
 * The results should be freed by ResultsHashFree to prevent memory leak
 * @param ctx the context
 * @param manager the manager holding the data set of the VCL
 * @param clientHintsOnly true to leave out headers other than the User-Agent
 * and the User-Agent client hints
 * @param userAgent the User-Agent to use in place of the one in the request, or
 * NULL to use the request's
 * @param exception the exception object
 * @return the results, or NULL if there was not enough memory
 */
static ResultsHash *obtainResults(
	const struct vrt_ctx *ctx,
	ResourceManager *manager,
	bool clientHintsOnly,
	const char *userAgent,
	Exception *exception)
{
	vmodfod_evidence evidence;
	ResultsHash *results;

	// Create a results instance to work on. Any number other than zero enables
	// overrides, and the list is sized for the data set.
	results = ResultsHashCreate(manager, 1);
	if (results == NULL) {
		return NULL;
	}

	// The results hold a reference to the data set for as long as they exist.
	if (!createEvidence(
		ctx,
		(DataSetHash *)results->b.b.dataSet,
		clientHintsOnly,
		userAgent,
		&evidence)) {
		ResultsHashFree(results);
		return NULL;
	}

	// Get a match for the evidence.
	ResultsHashFromEvidence(results, evidence.pairs, exception);

	// Free resource held in evidence
	freeEvidence(&evidence);

	return results;
}

/**
 * Obtain the results from all the evidence in the request.
 * The results should be freed by ResultsHashFree to prevent memory leak
 * @param ctx the context
 * @param manager the manager holding the data set of the VCL
 * @param exception the exception object
 * @return the results, or NULL if there was not enough memory
 */
ResultsHash *obtainResultsFromAvailableHeaders(
	const struct vrt_ctx *ctx,
	ResourceManager *manager,
	Exception *exception)
{
	return obtainResults(ctx, manager, false, NULL, exception);
}

/**
 * Write the values of the requested properties to the workspace, and free the
 * results.
 * @param ctx the context
 * @param state the state whose data set and settings the VCL uses
 * @param delimiter the delimiter the values are joined with
 * @param propertyInputString the list of property names to return the values
 * @param results the results of the match, or NULL if they could not be created
 * @param exception the exception from the match
 * @return the values, or NULL if there is no match or they do not fit
 */
static VCL_STRING printMatch(
	const struct vrt_ctx *ctx,
	const vmodfod_state *state,
	const char *delimiter,
	VCL_STRING propertyInputString,
	ResultsHash *results,
	Exception *exception)
{
	vmodfod_signature signature;
	// The pointer in workspace memory to print to.
	char *p;
	// The length of memory reserved, and the length that has been
	// printed respectively.
	unsigned u, v = 0;

	char *returnString;
	int propertiesCount;
	char **propertiesArray;

	// Check for no memory, or an exception, and return
	if (results == NULL) {
		fprintf(stderr, "vmod_fiftyonedegrees: Insufficient memory allocated.\n");
		return (NULL);
	}
	if (EXCEPTION_FAILED) {
		logExceptionMessage(exception);
		ResultsHashFree(results);
		return (NULL);
	}

	// Reserve some workspace.
	u = vmodfodReserve(ctx->ws, &p);

	v = copyPropertyNames(
		propertyInputString,
		p,
		u,
		&propertiesArray,
		&propertiesCount);
	if (v == 0) {
		ResultsHashFree(results);
		WS_Release(ctx->ws, 0);
		return (NULL);
	}
	// Move over the names.
	returnString = p + v;

	// Print the values to the workspace memory that has been reserved.
	initSignature(&signature, ctx, state);
	v += printValuesToWorkspace(
		p + v,
		u - v,
		results,
		propertiesArray,
		propertiesCount,
		delimiter,
		&signature);
	freeSignature(&signature);

	// Skip over the null terminator.
	v++;

	// Release resource held in results instance
	ResultsHashFree(results);

	if (v > u) {
		// No space, reset and leave.
		WS_Release(ctx->ws, 0);
		return (NULL);
	}

	// Update work space with what has been used.
	WS_Release(ctx->ws, v);
	return (returnString);
}

/**
 * VMOD Function
 * Match the evidence in the HTTP request, being the headers, query arguments
 * and cookies, and return the values for the properties requested for the
 * matched device.
 * @param ctx the context
 * @param priv the private memory pointer for the VCL
 * @param propertyInputString the list of property names to return the values
 * @return the values of the requested properties for the device matched with
 * the request
 */
VCL_STRING vmod_match_all(
	const struct vrt_ctx *ctx,
	struct vmod_priv *priv,
	VCL_STRING propertyInputString)
{
	ResultsHash *results;
	vmodfod_state *state = getStarted(ctx, priv);
	if (state == NULL) {
		return (NULL);
	}
	EXCEPTION_CREATE;
	results = OBTAIN_RESULTS_FROM_AVAILABLE_HEADERS(
		ctx,
		&state->manager,
		exception);
	return printMatch(
		ctx,
		state,
		getDelimiter(priv, state),
		propertyInputString,
		results,
		exception);
}

/**
 * VMOD Function
 * Match the User-Agent and User-Agent client hints in the request, leaving out
 * other headers, and return the values for the properties requested for the
 * matched device.
 * @param ctx the context
 * @param a the arguments, with the private memory pointer for the VCL, the
 * list of property names and the optional User-Agent to use in place of the
 * one in the request
 * @return the values of the requested properties for the matched device
 */
VCL_STRING vmod_match_ua_client_hints(
	const struct vrt_ctx *ctx,
	struct VARGS(match_ua_client_hints) *a)
{
	ResultsHash *results;
	vmodfod_state *state = getStarted(ctx, a->arg1);
	if (state == NULL) {
		return (NULL);
	}
	EXCEPTION_CREATE;
	results = obtainResults(
		ctx,
		&state->manager,
		true,
		a->valid_userAgent ? a->userAgent : NULL,
		exception);
	return printMatch(
		ctx,
		state,
		getDelimiter(a->arg1, state),
		a->properties,
		results,
		exception);
}

/**
 * What is returned in place of JavaScript which is not available, so that a page
 * loading it does not get a syntax error.
 */
#define VMODFOD_JAVASCRIPT_NOT_AVAILABLE "/* 51Degrees Javascript not available. */"

/**
 * Write the value of a JavaScript property to the workspace, and free the
 * results. An AgentSignature property is written the same way.
 * @param ctx the context
 * @param state the state whose data set and settings the VCL uses
 * @param property the name of the property
 * @param results the results of the match, or NULL if they could not be created
 * @param exception the exception from the match
 * @return the JavaScript, or VMODFOD_JAVASCRIPT_NOT_AVAILABLE if there is none or
 * it does not fit
 */
static VCL_STRING printJavascript(
	const struct vrt_ctx *ctx,
	const vmodfod_state *state,
	VCL_STRING property,
	ResultsHash *results,
	Exception *exception)
{
	// The pointer in workspace memory to print to.
	char *p;
	// The length of memory reserved, and the length that has been
	// printed respectively.
	unsigned u, v = 0;
	int i;
	vmodfod_signature signature;
	WebBotAuthProperty signatureProperty;

	if (results == NULL) {
		fprintf(stderr, "vmod_fiftyonedegrees: Insufficient memory allocated.\n");
		return (VMODFOD_JAVASCRIPT_NOT_AVAILABLE);
	}
	if (EXCEPTION_FAILED) {
		logExceptionMessage(exception);
		ResultsHashFree(results);
		return (VMODFOD_JAVASCRIPT_NOT_AVAILABLE);
	}

	// Reserve some workspace.
	u = vmodfodReserve(ctx->ws, &p);

	signatureProperty = property == NULL ?
		FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY_UNKNOWN :
		WebBotAuthGetPropertyFromName(property);
	if (signatureProperty != FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY_UNKNOWN) {
		initSignature(&signature, ctx, state);
		writeSignatureValue(&signature, signatureProperty, p, u, &v);
		freeSignature(&signature);
	}
	else if (property != NULL) {
		for (i = 0; i < getRequiredPropertyCount(results); i++) {
			if (StringCompare(getRequiredPropertyName(results, i), property) == 0) {
				v = writeValue(
					results,
					getRequiredPropertyReadIndex(results, i),
					p,
					u,
					true,
					VMODFOD_VALUE_SEPARATOR);
				break;
			}
		}
	}

	ResultsHashFree(results);

	if (v == 0 || v >= u) {
		if (v >= u && u > 0) {
			fprintf(stderr,
				"vmod_fiftyonedegrees: The value of %s does not fit in the "
				"workspace. Raise the workspace_client parameter.\n",
				property);
		}
		WS_Release(ctx->ws, 0);
		return (VMODFOD_JAVASCRIPT_NOT_AVAILABLE);
	}

	// Update work space with what has been used, including the null terminator.
	WS_Release(ctx->ws, v + 1);
	return (p);
}

/**
 * VMOD Function
 * Match the evidence in the HTTP request, and return the JavaScript in a
 * property, for serving to a browser.
 * @param ctx the context
 * @param priv the private memory pointer for the VCL
 * @param property the name of the JavaScript property
 * @return the JavaScript, or a comment if it is not available
 */
VCL_STRING vmod_get_javascript_all(
	const struct vrt_ctx *ctx,
	struct vmod_priv *priv,
	VCL_STRING property)
{
	ResultsHash *results;
	vmodfod_state *state = getStarted(ctx, priv);
	if (state == NULL) {
		return (VMODFOD_JAVASCRIPT_NOT_AVAILABLE);
	}
	EXCEPTION_CREATE;
	results = OBTAIN_RESULTS_FROM_AVAILABLE_HEADERS(
		ctx,
		&state->manager,
		exception);
	return printJavascript(ctx, state, property, results, exception);
}

/**
 * VMOD Function
 * Match a User-Agent, and return the JavaScript in a property, for serving to a
 * browser.
 * @param ctx the context
 * @param priv the private memory pointer for the VCL
 * @param userAgent the User-Agent string to match
 * @param property the name of the JavaScript property
 * @return the JavaScript, or a comment if it is not available
 */
VCL_STRING vmod_get_javascript_single(
	const struct vrt_ctx *ctx,
	struct vmod_priv *priv,
	VCL_STRING userAgent,
	VCL_STRING property)
{
	ResultsHash *results;
	vmodfod_state *state = getStarted(ctx, priv);
	if (state == NULL) {
		return (VMODFOD_JAVASCRIPT_NOT_AVAILABLE);
	}
	results = ResultsHashCreate(&state->manager, 0);
	EXCEPTION_CREATE;
	if (results != NULL) {
		ResultsHashFromUserAgent(
			results,
			userAgent == NULL ? "" : userAgent,
			userAgent == NULL ? 0 : strlen(userAgent),
			exception);
	}
	return printJavascript(ctx, state, property, results, exception);
}

/** The value of a SetHeader property that asks for nothing. */
#define VMODFOD_SET_HEADER_UNKNOWN "Unknown"

/**
 * Whether a comma separated list holds a part.
 * @param list the start of the list
 * @param listEnd the end of the list
 * @param part the start of the part
 * @param length the length of the part
 * @return true if the list holds the part
 */
static bool listHasPart(
	const char *list,
	const char *listEnd,
	const char *part,
	size_t length)
{
	const char *start, *next;
	for (start = list; start < listEnd; start = next + 1) {
		next = (const char *)memchr(start, ',', listEnd - start);
		if (next == NULL) {
			next = listEnd;
		}
		if ((size_t)(next - start) == length &&
			strncmp(start, part, length) == 0) {
			return true;
		}
	}
	return false;
}

/**
 * Write a header and its value to the workspace memory, as the Set Headers
 * element of the Pipeline specification describes. The value is one line. It
 * starts with the values of every line the response already has for the
 * header, and goes on with the parts of the values of the SetHeader
 * properties for it. Each of those values is split at its commas, without the
 * spaces and tabs around each part, and a part is added once. A property with
 * no value, or with the value Unknown in any letter case, adds nothing.
 * @param p pointer to the point in workspace memory to print the string
 * @param u the length of the available memory to write to
 * @param result the matched results to get the values from
 * @param available the properties available in the data set of the results
 * @param first the index in available of the first property for the header
 * @param headerName the name of the header
 * @param resp the response the header is for
 * @param added set to whether a property added a part, as only then is the
 * header changed
 * @param existing set to whether the response already has the header
 * @return the number of characters written, excluding the null terminator,
 * or u if the header does not fit
 */
static unsigned printSetHeaderToWorkspace(
	char *p,
	unsigned u,
	ResultsHash *result,
	PropertiesAvailable *available,
	uint32_t first,
	const char *headerName,
	const struct http *resp,
	bool *added,
	bool *existing)
{
	uint32_t i;
	int line;
	unsigned v = 0, nameLength, propertiesStart, valueLength;
	size_t length = strlen(headerName);
	const char *name;
	char *value, *valueEnd, *part, *partEnd, *next, *existingValue;

	*added = false;
	*existing = false;
	v += snprintf(p + v, u - v, "%s:", headerName);
	if (v >= u) {
		// No space left for the header.
		return u;
	}
	nameLength = v;

	// The values the response already has come first, in their order.
	for (line = HTTP_HDR_FIRST; line < resp->nhd; line++) {
		existingValue = getHeaderValueAt(resp, line, headerName, length);
		if (existingValue == NULL) {
			continue;
		}
		*existing = true;
		if (*existingValue == '\0') {
			continue;
		}
		v += snprintf(p + v, u - v, "%s%s",
			v > nameLength ? VMODFOD_HEADER_SEPARATOR : "",
			existingValue);
		if (v >= u) {
			// No space left for the rest of the header.
			return u;
		}
	}
	propertiesStart = v;

	for (i = first; i < available->count; i++)
	{
		name = getSetHeaderName(available, i);
		if (name == NULL || strcmp(name, headerName) != 0) {
			continue;
		}
		// The value is written after the header so far, with a byte left for
		// the comma before its first part. Each part then moves down to the
		// end of the header, which never passes the part.
		if (v + 1 >= u) {
			// No space left for the rest of the header.
			return u;
		}
		value = p + v + 1;
		valueLength = writeValue(
			result,
			available->items[i].requiredPropertyIndex,
			value,
			u - v - 1,
			false,
			VMODFOD_HEADER_SEPARATOR);
		if (valueLength >= u - v - 1) {
			// No space left for the rest of the header.
			return u;
		}
		if (valueLength == 0 ||
			StringCompare(value, VMODFOD_SET_HEADER_UNKNOWN) == 0) {
			continue;
		}
		valueEnd = value + valueLength;
		for (part = value; part < valueEnd; part = next + 1) {
			next = (char *)memchr(part, ',', valueEnd - part);
			if (next == NULL) {
				next = valueEnd;
			}
			partEnd = next;
			while (part < partEnd && (*part == ' ' || *part == '\t')) {
				part++;
			}
			while (partEnd > part &&
				(partEnd[-1] == ' ' || partEnd[-1] == '\t')) {
				partEnd--;
			}
			if (partEnd == part ||
				listHasPart(
					p + propertiesStart,
					p + v,
					part,
					partEnd - part)) {
				continue;
			}
			if (v > nameLength) {
				p[v++] = VMODFOD_HEADER_SEPARATOR[0];
			}
			memmove(p + v, part, partEnd - part);
			v += partEnd - part;
			*added = true;
		}
	}
	p[v] = '\0';

	return v;
}

/**
 * Whether the property is the first of the SetHeader properties for its
 * header, so each header is written once.
 * @param available the properties available in the data set
 * @param index the index of the property in available
 * @param headerName the name of the header the property gives values for
 * @return true if no earlier property gives values for the header
 */
static bool isFirstForHeader(
	PropertiesAvailable *available,
	uint32_t index,
	const char *headerName)
{
	uint32_t i;
	const char *name;
	for (i = 0; i < index; i++) {
		name = getSetHeaderName(available, i);
		if (name != NULL && strcmp(name, headerName) == 0) {
			return false;
		}
	}
	return true;
}

/**
 * VMOD Function
 * Set the response headers which are supported by the requesting browser. For example,
 * client-hint headers on newer versions of Chrome. The headers and the
 * properties that give their values are read from the data set the results
 * hold, so they always belong to the data set that made the results, also
 * after a reload.
 * @param ctx the context
 * @param priv the private memory pointer for the VCL
 */
void vmod_set_resp_headers(const struct vrt_ctx *ctx, struct vmod_priv *priv)
{
	uint32_t i;
	PropertiesAvailable *available;
	const char *headerName;
	char *currentHeaderString,
		*existingHdr;
	// The length of the current header string.
	unsigned headerLength;
	// Whether properties added to the header, and whether the response had it.
	bool added, existing;

	// The pointer in workspace memory to print to.
	char *p;
	// The length of memory reserved, the length that has been printed, and
	// the length that holds the headers set so far, respectively.
	unsigned u, v = 0, kept = 0;
	vmodfod_state *state;

	// Only vcl_deliver and vcl_synth have a response to send to the client.
	// The other client methods have a response that is not ready to take
	// headers, and the backend methods, vcl_init and vcl_fini have none.
	if (ctx->http_resp == NULL ||
		(ctx->method & (VCL_MET_DELIVER | VCL_MET_SYNTH)) == 0) {
		logVclError(ctx, "set_resp_headers sets the headers of the response "
			"to the client, so it can only be called in vcl_deliver or "
			"vcl_synth");
		return;
	}

	state = getStarted(ctx, priv);
	if (state == NULL) {
		return;
	}

	// Reserve some workspace.
	u = vmodfodReserve(ctx->ws, &p);

	// Create exception
	EXCEPTION_CREATE;

	// Get a results instance to work on.
	ResultsHash *results = OBTAIN_RESULTS_FROM_AVAILABLE_HEADERS(
		ctx,
		&state->manager,
		exception);

	// Check for no memory, or an exception, and return
	if (results == NULL) {
		fprintf(stderr, "vmod_fiftyonedegrees: Insufficient memory allocated.\n");
		WS_Release(ctx->ws, 0);
		return;
	}
	if (EXCEPTION_FAILED) {
		logExceptionMessage(exception);
		ResultsHashFree(results);
		WS_Release(ctx->ws, 0);
		return;
	}

	available = ((DataSetHash *)results->b.b.dataSet)->b.b.available;
	for (i = 0; i < available->count; i++) {
		headerName = getSetHeaderName(available, i);
		if (headerName == NULL ||
			isFirstForHeader(available, i, headerName) == false) {
			continue;
		}
		// Write the header to the workspace memory.
		currentHeaderString = p + v;
		headerLength = printSetHeaderToWorkspace(
				p + v,
				u - v,
				results,
				available,
				i,
				headerName,
				ctx->http_resp,
				&added,
				&existing);
		v += headerLength;
		if (v >= u) {
			// No space, so keep only the headers already set.
			ResultsHashFree(results);
			WS_Release(ctx->ws, kept);
			return;
		}
		if (added) {
			// Keep the null terminator, as Varnish holds a pointer to the
			// header string rather than a copy.
			v++;
			if (existing) {
				// Construct the existing header name prefixed with
				// the length.
				existingHdr = p + v;
				v += snprintf(existingHdr, u - v, "0%s:", headerName);
				if (v >= u) {
					// No space, so keep only the headers already set.
					ResultsHashFree(results);
					WS_Release(ctx->ws, kept);
					return;
				}
				// Skip over the null terminator.
				v++;
				existingHdr[0] = strlen(existingHdr + 1);
				// Remove every line of the header, as the new one starts
				// with their values.
				vmodfodUnsetHeader(ctx->http_resp, existingHdr);
			}
			http_SetHeader(ctx->http_resp, currentHeaderString);
			// The response holds a pointer to the header, so the workspace
			// is kept up to here whatever follows.
			kept = v;
		}
		else {
			// Nothing was written for the header, so its name is not kept.
			v -= headerLength;
		}
	}
	ResultsHashFree(results);
	WS_Release(ctx->ws, v);
}

/**
 * Write the headers that give the AgentSignature properties and a Web Bot
 * Auth signature's IsCrawler to the list evidence_used returns. A request with
 * neither a Signature nor a Signature-Input header gives the same answer
 * whatever its other headers are, so nothing is written for it.
 * @param ctx the context
 * @param p pointer to the point in workspace memory to print to
 * @param u the length of the available memory to write to
 * @param first whether the list is empty so far
 * @return the number of characters written, excluding the null terminator.
 * A result of u or more means they do not fit.
 */
static unsigned printSignatureEvidence(
	const struct vrt_ctx *ctx,
	char *p,
	unsigned u,
	bool first)
{
	static const char * const names[] = {
		VMODFOD_SIGNATURE,
		VMODFOD_SIGNATURE_INPUT,
		VMODFOD_SIGNATURE_AGENT,
		VMODFOD_HOST
	};
	const struct http *hp = getSignatureHeaders(ctx);
	WebBotAuthField field, input;
	unsigned v = 0;
	size_t i;
	if (hp == NULL) {
		return 0;
	}
	measureHeader(hp, VMODFOD_SIGNATURE, &field);
	measureHeader(hp, VMODFOD_SIGNATURE_INPUT, &input);
	if (field.text == NULL && input.text == NULL) {
		return 0;
	}
	for (i = 0; i < sizeof(names) / sizeof(names[0]) && v < u; i++) {
		if (strcmp(names[i], VMODFOD_HOST) == 0) {
			// The host is read from the request as it arrived.
			hp = vmodfodReceivedRequest(ctx);
		}
		measureHeader(hp, names[i], &field);
		if (field.text == NULL) {
			continue;
		}
		v += snprintf(p + v, u - v, "%s'%s':'", first ? "" : ",", names[i]);
		first = false;
		if (v >= u || field.length >= u - v) {
			// No space left for the value.
			return u;
		}
		writeHeader(hp, names[i], p + v);
		v += (unsigned)field.length;
		v += snprintf(p + v, u - v, "'");
	}
	return v;
}

/**
 * VMOD Function
 * Gets a list of evidence from the request which will be used by the
 * match_all function, formatted as a JSON string
 * @param ctx the context to get the evidence from
 * @param priv the private memory pointer for the VCL
 * @return the values of the evidence used by the match_all method
 */
VCL_STRING vmod_evidence_used(
	const struct vrt_ctx *ctx,
	struct vmod_priv *priv)
{
	uint32_t i;
	// The pointer in workspace memory to print to.
	char *p;

	char *returnString;
	// The length of memory reserved, and the length that has been
	// printed respectively.
	unsigned u, v = 0;

	DataSetHash *dataSet;
	vmodfod_evidence evidence;
	EvidenceKeyValuePair *pair;
	const char *prefix;

	vmodfod_state *state = getStarted(ctx, priv);
	if (state == NULL) {
		return (NULL);
	}

	// Reserve some workspace.
	u = vmodfodReserve(ctx->ws, &p);

	returnString = p;

	v += snprintf(p + v, u - v, "{");
	if (v >= u) {
		// No space, reset and leave.
		WS_Release(ctx->ws, 0);
		return (NULL);
	}

	dataSet = DataSetHashGet(&state->manager);
	if (!createEvidence(ctx, dataSet, false, NULL, &evidence)) {
		DataSetHashRelease(dataSet);
		WS_Release(ctx->ws, 0);
		return (NULL);
	}

	// Headers are shown by name alone, and the rest with where they came from.
	for (i = 0; i < evidence.pairs->count && v < u; i++) {
		pair = &evidence.pairs->items[i];
		switch (pair->prefix) {
		case FIFTYONE_DEGREES_EVIDENCE_QUERY:
			prefix = "query.";
			break;
		case FIFTYONE_DEGREES_EVIDENCE_COOKIE:
			prefix = "cookie.";
			break;
		default:
			prefix = "";
			break;
		}
		v += snprintf(
			p + v,
			u - v,
			"%s'%s%s':'%s'",
			i > 0 ? "," : "",
			prefix,
			(const char *)pair->item.key,
			(const char *)pair->item.value);
	}
	if (v < u) {
		v += printSignatureEvidence(
			ctx,
			p + v,
			u - v,
			evidence.pairs->count == 0);
	}

	freeEvidence(&evidence);
	DataSetHashRelease(dataSet);

	if (v >= u) {
		// No space, reset and leave.
		WS_Release(ctx->ws, 0);
		return (NULL);
	}

	v += snprintf(p + v, u - v, "}");
	if (v >= u) {
		// No space, reset and leave.
		WS_Release(ctx->ws, 0);
		return (NULL);
	}

	// Skip over the null terminator
	v++;

	WS_Release(ctx->ws, v);
	return (returnString);
}

/**
 * @}
 */

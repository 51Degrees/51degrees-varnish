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

#include "cache/cache.h"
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
 * Frees the data set and the set headers, if start loaded them.
 * @param state the state of the module for the VCL
 */
static void freeDataSet(vmodfod_state *state)
{
	size_t i;
	if (state->status == SUCCESS) {
		ResourceManagerFree(&state->manager);
		for (i = 0; i < state->setHeadersCount; i++) {
			free(state->setHeaders[i].propertyIndexes);
		}
		free(state->setHeaders);
		state->setHeaders = NULL;
		state->setHeadersCount = 0;
		state->status = NOT_SET;
	}
}

/**
 * Called when the VCL is discarded. Frees the data set of that VCL alone.
 * @param ptr the state of the module for the VCL
 */
static void stateFree(void *ptr)
{
	freeDataSet((vmodfod_state *)ptr);
	free(ptr);
}

VMODFOD_PRIV_FREE(stateFree)

/**
 * Allocates the state of the module when a VCL is loaded.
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
	if (e == VCL_EVENT_LOAD) {
		state = (vmodfod_state *)calloc(1, sizeof(vmodfod_state));
		if (state == NULL) {
			fprintf(stderr,
				"vmod_fiftyonedegrees: Insufficient memory allocated.\n");
			return (-1);
		}
		state->performanceProfile = "DEFAULT";
		state->propertyDelimiter = ",";
		state->status = NOT_SET;
		priv->priv = state;
		VMODFOD_PRIV_SET_FREE(priv, stateFree);
	}
	return (0);
}

/**
 * Gets the state of the module for the VCL, if start has loaded its data set.
 * @param ctx the context
 * @param priv the private memory pointer for the VCL
 * @return the state, or NULL if there is no data set
 */
static vmodfod_state *getStarted(
	const struct vrt_ctx *ctx,
	struct vmod_priv *priv)
{
	vmodfod_state *state = (vmodfod_state *)priv->priv;
	if (state == NULL || state->status != SUCCESS) {
		if (ctx->vsl != NULL) {
			VSLb(ctx->vsl, SLT_VCL_Error,
				"vmod_fiftyonedegrees: start has not loaded a data set");
		}
		else {
			fprintf(stderr,
				"vmod_fiftyonedegrees: start has not loaded a data set\n");
		}
		return NULL;
	}
	return state;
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
	(void)ctx;
	state->requiredProperties = properties;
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
	(void)ctx;
	state->propertyDelimiter = delimiter;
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
	(void)ctx;
	state->performanceProfile = performanceProfile;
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
 * Method to print appropriate error message and then terminate
 * @param status the status returned when the data file was loaded
 * @param filePath path to the data file
 */
static void loadFileErrorAbort(StatusCode status, const char *filePath)
{
	loadFileError(status, filePath);
	abort();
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

static int getSetHeaderIndex(
	const char **headerNames,
	const char *headerName,
	int setHeaderCount)
{
	int i;
	for (i = 0; i < setHeaderCount; i++) {
		if (strcmp(headerNames[i], headerName) == 0) {
			return i;
		}
	}
	return -1;
}

/**
 * Finds the response headers the data set has SetHeader properties for.
 * @param state the state of the module for the VCL
 */
static void initSetHeaders(vmodfod_state *state)
{
	vmodfod_setHeader *setHeader;
	int i, setHeaderCount = 0;
	uint32_t propertyIndex;
	const char *propertyName, *headerName;
	DataSetHash *dataSet = DataSetHashGet(&state->manager);

	// Allocate more than we need here as it'll be freed by the end of the
	// function anyway.
	const char **headerNames = (const char **)malloc(sizeof(const char*) * dataSet->b.b.available->count);
	if (headerNames == NULL) {
		fprintf(stderr,
			"vmod_fiftyonedegrees: Insufficient memory allocated.\n");
		abort();
	}
	int *propertyCounts = (int*)malloc(sizeof(int) * dataSet->b.b.available->count);
	if (propertyCounts == NULL) {
		fprintf(stderr,
			"vmod_fiftyonedegrees: Insufficient memory allocated.\n");
		abort();
	}

	// Count the set header properties.
	for (propertyIndex = 0;
		propertyIndex < dataSet->b.b.available->count;
		propertyIndex++) {
		propertyName = STRING(
			dataSet->b.b.available->items[propertyIndex].name.data.ptr);
		if(strncmp(
			propertyName,
			"SetHeader", strlen("SetHeader")) == 0) {
				headerName = skipComponentName(propertyName + strlen("SetHeader"));
				if (getSetHeaderIndex(headerNames, headerName, setHeaderCount) < 0) {
					headerNames[setHeaderCount] = headerName;
					propertyCounts[setHeaderCount] = 0;
					setHeaderCount++;
				}
				propertyCounts[getSetHeaderIndex(headerNames, headerName, setHeaderCount)]++;
			}
	}

	// Allocate some space.
	state->setHeaders = (vmodfod_setHeader*)malloc(sizeof(vmodfod_setHeader) * setHeaderCount);
	if (state->setHeaders == NULL) {
		fprintf(stderr,
			"vmod_fiftyonedegrees: Insufficient memory allocated.\n");
		abort();
	}

	state->setHeadersCount = setHeaderCount;

	// Set the header names.
	for (i = 0; i < setHeaderCount; i++) {
		// This doesn't need to be allocated in separate memory
		// as it won't be freed from the available properties.
		state->setHeaders[i].name = headerNames[i];
		// Set this to zero so we know where we are while filling.
		state->setHeaders[i].propertyCount = 0;
		state->setHeaders[i].propertyIndexes = (int*)malloc(sizeof(int) *  propertyCounts[i]);
		if (state->setHeaders[i].propertyIndexes == NULL) {
			fprintf(stderr,
				"vmod_fiftyonedegrees: Insufficient memory allocated.\n");
			abort();
		}
	}

	// Fill the properties.
	for (propertyIndex = 0;
		propertyIndex < dataSet->b.b.available->count;
		propertyIndex++) {
		propertyName = STRING(
			dataSet->b.b.available->items[propertyIndex].name.data.ptr);
		if(strncmp(
			propertyName,
			"SetHeader", strlen("SetHeader")) == 0) {
				headerName = skipComponentName(propertyName + strlen("SetHeader"));
				setHeader = &state->setHeaders[getSetHeaderIndex(headerNames, headerName, setHeaderCount)];
				setHeader->propertyIndexes[setHeader->propertyCount] =
					dataSet->b.b.available->items[propertyIndex].requiredPropertyIndex;
				setHeader->propertyCount++;
			}
	}
	free(headerNames);
	free(propertyCounts);
	DataSetHashRelease(dataSet);
}

/**
 * VMOD Function
 * Start the 51Degrees module using the data file provided.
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
	(void)ctx;
	EXCEPTION_CREATE;
	PropertiesRequired properties = PropertiesDefault;
	properties.string = state->requiredProperties;

	// A later start in the same VCL replaces the data set.
	freeDataSet(state);

	// Initialise the config object
	initConfig(state);

	// Initialise the resource manager
	state->status = HashInitManagerFromFile(
		&state->manager,
		&state->config,
		&properties,
		filePath,
		exception);
	EXCEPTION_THROW;

	if (state->status != SUCCESS) {
		// The initialisation was unsuccessful,
		// throw the correct error message and abort
		loadFileErrorAbort(state->status, filePath);
	}

	initSetHeaders(state);
}

/**
 * VMOD Function
 * Reload resource manager using the input file path. If no file path is given,
 * the original data file will be used.
 * @param ctx the context
 * @param a the vmod argument which contains the private memory pointer for
 * the VCL and the file path.
 */
void vmod_reload(const struct vrt_ctx *ctx, struct VARGS(reload) *a) {
	const char *filePath;
	StatusCode status;
	vmodfod_state *state = getStarted(ctx, a->arg1);
	if (state == NULL) {
		return;
	}

	EXCEPTION_CREATE
	// Check if a file path is given
	if (a->valid_filePath) {
		filePath = a->filePath;
		// Reload the manager from the given file
		status = HashReloadManagerFromFile(
			&state->manager,
			filePath,
			exception);
	}
	else
	{
		// Get a safe reference to dataset
		DataSetBase *dataset = DataSetGet(&state->manager);
		filePath = dataset->masterFileName;
		// Reload the manager from the original file
		status = HashReloadManagerFromOriginalFile(
			&state->manager,
			exception);
		// Release the safe reference
		DataSetRelease(dataset);
	}
	if (EXCEPTION_FAILED) {
		// Log an exception message
		logExceptionMessage(exception);
	}

	if (status != SUCCESS) {
		// The data set already loaded stays in use, so the state is
		// unchanged.
		loadFileError(status, filePath);
	}
}

/**
 * Get the number of separators contained in a string. Separators include
 * ',', '|', ' ', and '\t'.
 * @param input to search for separators
 * @return the number of separators found
 */
static int32_t getSeparatorCount(const char* input) {
	int32_t index = 0, count = 0;
	if (input != NULL && *input != 0) {
		while (*(input + index) != 0) {
			if (*(input + index) == ',' ||
				*(input + index) == '|' ||
				*(input + index) == ' ' ||
				*(input + index) == '\t')
				count++;
			index++;
		}
		return count + 1;
	}
	return 0;
}

/**
 * Populate an array of strings from a comma separated string. The comma
 * characters are replaced with null terminators to allow the array elements
 * to point to the strings directly.
 * @param propertiesString the string containing property names
 * @param propertiesArray memory allocated for the array
 * @param propertiesCount the number of properties contained in the string
 * @return a newly allocated array pointing to the property names
 */
static void stringToArray(
	char *propertiesString,
	char **propertiesArray,
	int propertiesCount)
{
	int charPos, index;
	int propertiesStringLength = strlen(propertiesString);

	index = 0;
	propertiesArray[index++] = propertiesString;

	for (charPos = 0;
		charPos < propertiesStringLength && index < propertiesCount;
		charPos++)
	{
		if (propertiesString[charPos] == ',') {
			propertiesString[charPos] = '\0';
			propertiesArray[index++] = propertiesString + charPos + 1;
		}
	}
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

/**
 * Method used to obtain the required property value by using its' index.
 * The buffer is always left null terminated if it has any space.
 * @param results the match results
 * @param requiredPropertyIndex the index to read the property with, from
 * getRequiredPropertyReadIndex
 * @param p buffer which will hold the value
 * @param u the size of the buffer
 * @param logMissing true if missing values should be logged
 * @return the number of characters written, excluding the null terminator,
 * or u if the value does not fit in the buffer
 */
static unsigned writeValue(
	ResultsHash *results,
	int requiredPropertyIndex,
	char *p,
	unsigned u,
	bool logMissing) {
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
				"|",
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
 * Write the values for the required property to the workspace memory.
 * @param results the results to get the values from
 * @param requiredPropertyName name of the required property
 * @param p pointer to the point in workspace memory to print the values
 * @param u the length of the available memory to write to
 * @return the number of characters written, excluding the null terminator.
 * A result of u or more means the value does not fit.
 */
unsigned getValue(
	ResultsHash *results,
	char *requiredPropertyName,
	char *p,
	unsigned u)
{
	int i;
	unsigned v;
	char *currentPropertyName;
	bool found = false;

	if (isMatchMetric(requiredPropertyName) && evaluateAll(results) == false)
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
					true);
				// Found the property, so stop looking.
				found = true;
				break;
			}
		}
		if (!found)
			// Property was not found, so set value accordingly.
			v = snprintf(p, u, FIFTYONEDEGREES_PROPERTY_NOT_FOUND);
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
 * @return the number of characters written, excluding the null terminator,
 * or u if the values do not fit
 */
static unsigned printValuesToWorkspace(
	char *p,
	unsigned u,
	ResultsHash *results,
	char **propertiesArray,
	int propertiesCount,
	const char *delimiter)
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
		v += getValue(results, propertiesArray[i], p + v, u - v);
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
	char *propertiesString, *returnString;

	vmodfod_state *state = getStarted(ctx, priv);
	if (state == NULL) {
		return (NULL);
	}

	// Reserve some workspace.
	u = vmodfodReserve(ctx->ws, &p);

	// Copy the properties string to the workspace memorys.
	v += snprintf(p, u, "%s", propertyInputString);
	if (v > u) {
		WS_Release(ctx->ws, 0);
		return (NULL);
	}
	// Skip over the null terminator.
	v++;

	// This string is modifiable unlike propertyInputString, so getProperties
	// can replace separators with null terminators.
	propertiesString = p;

	// Get the number of properties in the properties string.
	propertiesCount = getSeparatorCount(propertiesString);
	// Create a properties array by using pionters to the correct point in the
	// properties string. The array follows the string, aligned for a pointer
	// as the workspace is.
	v = PRNDUP(v);
	propertiesArray = (char **)(p + v);
	v += sizeof(char *) * propertiesCount;
	if (v > u) {
		WS_Release(ctx->ws, 0);
		return (NULL);
	}
	stringToArray(propertiesString, propertiesArray, propertiesCount);
	// Move over the array memory.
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

	v += printValuesToWorkspace(
		p + v,
		u - v,
		results,
		propertiesArray,
		propertiesCount,
		state->propertyDelimiter);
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
	char *currentHeader;
	size_t length = strlen(headerName);
	int i;
	for (i = 0; i < reqOrResp->nhd; i++)
	{
		currentHeader = (char*)reqOrResp->hd[i].b;
		if (currentHeader != NULL
			&& StringCompareLength(currentHeader, headerName, length) == 0
			&& currentHeader[length] == ':')
		{
			currentHeader += length + 1;
			while (*currentHeader == ' ' || *currentHeader == '\t') {
				currentHeader++;
			}
			return currentHeader;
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
 * @param state the state of the module for the VCL
 * @param propertyInputString the list of property names to return the values
 * @param results the results of the match, or NULL if they could not be created
 * @param exception the exception from the match
 * @return the values, or NULL if there is no match or they do not fit
 */
static VCL_STRING printMatch(
	const struct vrt_ctx *ctx,
	vmodfod_state *state,
	VCL_STRING propertyInputString,
	ResultsHash *results,
	Exception *exception)
{
	// The pointer in workspace memory to print to.
	char *p;
	// The length of memory reserved, and the length that has been
	// printed respectively.
	unsigned u, v = 0;

	char *propertiesString, *returnString;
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

	// Copy the properties string to the workspace memory.
	v += snprintf(p, u, "%s", propertyInputString);
	if (v > u) {
		ResultsHashFree(results);
		WS_Release(ctx->ws, 0);
		return (NULL);
	}
	// Skip over the null terminator.
	v++;

	// This string is modifiable unlike propertyInputString, so getProperties
	// can replace separators with null terminators.
	propertiesString = p;

	// Get the number of properties in the properties string.
	propertiesCount = getSeparatorCount(propertiesString);
	// Create a properties array by using pointers to the correct point in the
	// properties string. The array follows the string, aligned for a pointer
	// as the workspace is.
	v = PRNDUP(v);
	propertiesArray = (char **)(p + v);
	v += sizeof(char *) * propertiesCount;
	if (v > u) {
		ResultsHashFree(results);
		WS_Release(ctx->ws, 0);
		return (NULL);
	}
	stringToArray(propertiesString, propertiesArray, propertiesCount);
	// Move over the array memory.
	returnString = p + v;

	// Print the values to the workspace memory that has been reserved.
	v += printValuesToWorkspace(
		p + v,
		u - v,
		results,
		propertiesArray,
		propertiesCount,
		state->propertyDelimiter);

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
	return printMatch(ctx, state, propertyInputString, results, exception);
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
	return printMatch(ctx, state, a->properties, results, exception);
}

/**
 * What is returned in place of JavaScript which is not available, so that a page
 * loading it does not get a syntax error.
 */
#define VMODFOD_JAVASCRIPT_NOT_AVAILABLE "/* 51Degrees Javascript not available. */"

/**
 * Write the value of a JavaScript property to the workspace, and free the
 * results.
 * @param ctx the context
 * @param property the name of the property
 * @param results the results of the match, or NULL if they could not be created
 * @param exception the exception from the match
 * @return the JavaScript, or VMODFOD_JAVASCRIPT_NOT_AVAILABLE if there is none or
 * it does not fit
 */
static VCL_STRING printJavascript(
	const struct vrt_ctx *ctx,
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

	if (property != NULL) {
		for (i = 0; i < getRequiredPropertyCount(results); i++) {
			if (StringCompare(getRequiredPropertyName(results, i), property) == 0) {
				v = writeValue(
					results,
					getRequiredPropertyReadIndex(results, i),
					p,
					u,
					true);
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
	return printJavascript(ctx, property, results, exception);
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
	return printJavascript(ctx, property, results, exception);
}

/**
 * Write the values for all the set header properties to the workspace memory.
 * @param p pointer to the point in workspace memory to print the string
 * @param u the length of the available memory to write to
 * @param results the matched results to get the values from
 * @param header the set header to get property values for
 * @return the number of characters written, excluding the null terminator,
 * or u if the header does not fit
 */
static unsigned printSetHeaderToWorkspace(
	char *p,
	unsigned u,
	ResultsHash *result,
	vmodfod_setHeader *header)
{
	size_t i;
	unsigned v = 0;
	unsigned lastValue;
	bool written = false;
	v += snprintf(p + v, u - v, "%s:", header->name);
	if (v >= u) {
		// No space left for the header.
		return u;
	}

	for (i = 0; i < header->propertyCount; i++)
	{
		if (written == true) {
			v += snprintf(p + v, u - v, ",");
			if (v >= u) {
				// No space left for the rest of the header.
				return u;
			}
		}
		lastValue = writeValue(
			result,
			header->propertyIndexes[i],
			p + v,
			u - v,
			false);
		if (lastValue >= u - v) {
			// No space left for the rest of the header.
			return u;
		}
		if (strcmp(p+v, "Unknown") == 0) {
			written = false;
			p[v] = 0;
		}
		else {
			written = lastValue > 0;
			v += lastValue;
		}
	}

	return v;
}

/**
 * VMOD Function
 * Set the response headers which are supported by the requesting browser. For example,
 * client-hint headers on newer versions of Chrome.
 * @param ctx the context
 * @param priv the private memory pointer for the VCL
 */
void vmod_set_resp_headers(const struct vrt_ctx *ctx, struct vmod_priv *priv)
{
	size_t i;
	vmodfod_setHeader *setHeader;
	char *currentHeaderString,
		*existingValue,
		*existingHdr;
	// The length of the current header string.
	unsigned headerLength;

	// The pointer in workspace memory to print to.
	char *p;
	// The length of memory reserved, and the length that has been
	// printed respectively.
	unsigned u, v = 0;

	vmodfod_state *state = getStarted(ctx, priv);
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
	
	for (i = 0; i < state->setHeadersCount; i++) {
		setHeader = &state->setHeaders[i];
		// Write the header to the workspace memory.
		currentHeaderString = p + v;
		headerLength = printSetHeaderToWorkspace(
				p + v,
				u - v,
				results,
				setHeader);
		v += headerLength;
		if (v >= u) {
			// No space, reset and leave.
			ResultsHashFree(results);
			WS_Release(ctx->ws, 0);
			return;
		}
		if (headerLength > strlen(setHeader->name) + 1) {
			// If there are values for the header (i.e. more than just
			// "[headername]:" was written), then write to the response header
			// collection.
			existingValue = searchHeaders(ctx->http_resp, setHeader->name);
			if (existingValue != NULL) {
				// Append the existing value to the end of the header.
				v += snprintf(p + v, u - v, ", %s", existingValue);
				if (v >= u) {
					// No space, reset and leave.
					ResultsHashFree(results);
					WS_Release(ctx->ws, 0);
					return;
				}
			}
			// Keep the null terminator, as Varnish holds a pointer to the
			// header string rather than a copy.
			v++;
			if (existingValue != NULL) {
				// Construct the existing header name prefixed with
				// the length.
				existingHdr = p + v;
				v += snprintf(existingHdr, u - v, "0%s:", setHeader->name);
				if (v >= u) {
					// No space, reset and leave.
					ResultsHashFree(results);
					WS_Release(ctx->ws, 0);
					return;
				}
				// Skip over the null terminator.
				v++;
				existingHdr[0] = strlen(existingHdr + 1);
				// Remove the existing header.
				vmodfodUnsetHeader(ctx->http_resp, existingHdr);
			}
			http_SetHeader(ctx->http_resp, currentHeaderString);
		}
	}
	ResultsHashFree(results);
	WS_Release(ctx->ws, v);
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

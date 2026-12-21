#include "rsp_text.h"
#include <stdio.h>
#include <string.h>

#define RSP_CHECKSUM_MASK 0xFFU

void rsp_text_frame(const char *payload, char *out, size_t out_size)
{
	unsigned int sum = 0;

	for (const char *p = payload; *p != '\0'; p++) {
		sum = (sum + (unsigned char)*p) & RSP_CHECKSUM_MASK;
	}
	snprintf(out, out_size, "$%s#%02x", payload, sum);
}

const char *rsp_text_last_payload(const char *stream, char lead, char *out, size_t out_size)
{
	const char *start = strrchr(stream, lead);
	const char *end = (start != NULL) ? strchr(start, '#') : NULL;
	size_t length = (end != NULL) ? (size_t)(end - start - 1) : 0U;

	if (length >= out_size) {
		length = out_size - 1U;
	}
	if (start != NULL) {
		memcpy(out, start + 1, length);
	}
	out[length] = '\0';
	return out;
}

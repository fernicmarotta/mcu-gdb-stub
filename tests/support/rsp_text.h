#ifndef RSP_TEXT_H
#define RSP_TEXT_H

#include <stddef.h>

/* Frames payload as "$payload#cc" into out */
void rsp_text_frame(const char *payload, char *out, size_t out_size);

/* Payload of the last "<lead>...#cc" packet in stream, "" if none */
const char *rsp_text_last_payload(const char *stream, char lead, char *out, size_t out_size);

#endif

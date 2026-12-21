#ifndef GDB_TDESC_CORTEXM_H
#define GDB_TDESC_CORTEXM_H

#include <stddef.h>

/**
 * @brief Get the target description XML for Cortex-M
 * @return Pointer to null-terminated XML string
 */
const char *gdb_tdesc_cortexm_get_xml(void);

/**
 * @brief Get the length of the target description XML
 * @return Length in bytes (excluding null terminator)
 */
size_t gdb_tdesc_cortexm_get_xml_len(void);

/**
 * @brief Handle qXfer:features:read packet
 * @param fd Transport file descriptor
 * @param off Offset into XML
 * @param len Requested length
 * @return 0 on success, negative on error
 */
int gdb_tdesc_cortexm_send_chunk(int fd, size_t off, size_t len);

#endif

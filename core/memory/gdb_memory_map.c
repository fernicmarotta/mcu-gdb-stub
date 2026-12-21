#include <gdb_memory_map.h>
#include <gdb_core.h>
#include <gdb_utils.h>
#include <gdb_debug.h>
#include <stdint.h>
#include <stdio.h>

#define MEMORY_MAP_XML_SIZE  1024     /* Buffer for memory map XML */

/* Built from the injected target, so a target only provides its region table */
int gdb_target_send_memory_map(int fd, size_t off, size_t len)
{
    static char xml[MEMORY_MAP_XML_SIZE];
    static size_t xml_len = 0;

    GDB_DEBUG("MEMORY_MAP", "Request: off=%lu, len=%lu", (unsigned long)off, (unsigned long)len);

    if (off == 0) {
        const gdb_target_config_t *cfg = gdb_core_target();
        if (!cfg) {
            GDB_ERROR("MEMORY_MAP", "No target config!");
            return gdb_send_error_rsp(fd, GDB_ERROR_E01);
        }
        GDB_DEBUG("MEMORY_MAP", "Target: %s, regions: %u", cfg->name, (unsigned)cfg->memory_region_count);

        int n = snprintf(xml, sizeof(xml), "<?xml version=\"1.0\"?><memory-map>");

        for (uint32_t i = 0; i < cfg->memory_region_count && n < MEMORY_MAP_XML_SIZE - 150; i++) {
            const gdb_memory_region_t *r = &cfg->memory_regions[i];
            if (r->type == MEM_TYPE_FLASH && r->blocksize > 0) {
                n += snprintf(xml + n, sizeof(xml) - n,
                    "<memory type=\"flash\" start=\"0x%08x\" length=\"0x%08x\">"
                    "<property name=\"blocksize\">0x%x</property></memory>",
                    (unsigned)r->base, (unsigned)r->size, (unsigned)r->blocksize);
            } else if (r->type == MEM_TYPE_RAM || r->type == MEM_TYPE_RAM_EXEC) {
                n += snprintf(xml + n, sizeof(xml) - n,
                    "<memory type=\"ram\" start=\"0x%08x\" length=\"0x%08x\"/>",
                    (unsigned)r->base, (unsigned)r->size);
            }
        }

        n += snprintf(xml + n, sizeof(xml) - n, "</memory-map>");
        xml_len = (size_t)n;
        GDB_DEBUG("MEMORY_MAP", "XML built (%d bytes)", n);
    }

    return gdb_send_qxfer_response(fd, xml, xml_len, off, len);
}

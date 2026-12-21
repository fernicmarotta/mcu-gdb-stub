#ifndef GDB_DEBUG_H
#define GDB_DEBUG_H

#include <gdb_core.h>
#include <stdint.h>

#if GDB_ENABLE_DEBUG_LOG
  #include <stdio.h>
  #define GDB_LOG(level, module, fmt, ...) \
      printf("[%8lu] %-11s [%-16s] " fmt "\n", \
             (unsigned long)gdb_core_now_ms(), level, module, ##__VA_ARGS__)
  #define GDB_LOG_HEX(module, prefix, data, len) \
      do { \
          printf("[%8lu] DEBUG       [%-16s] %s: ", (unsigned long)gdb_core_now_ms(), module, prefix); \
          size_t _len = (size_t)(len); \
          for (size_t i = 0; i < _len && i < 16; i++) { \
              printf("%02X ", ((uint8_t*)(data))[i]); \
          } \
          if (_len > 16) printf("..."); \
          printf("\n"); \
      } while(0)
#else
  #define GDB_LOG(level, module, fmt, ...) ((void)0)
  #define GDB_LOG_HEX(module, prefix, data, len) ((void)0)
#endif

#define GDB_ERROR(module, fmt, ...) GDB_LOG("ERROR", module, fmt, ##__VA_ARGS__)
#define GDB_WARN(module, fmt, ...) GDB_LOG("WARN", module, fmt, ##__VA_ARGS__)
#define GDB_INFO(module, fmt, ...) GDB_LOG("INFO", module, fmt, ##__VA_ARGS__)
#define GDB_DEBUG(module, fmt, ...) GDB_LOG("DEBUG", module, fmt, ##__VA_ARGS__)

#endif
#ifndef ONION_ABOUT_H
#define ONION_ABOUT_H

#include <stddef.h>

/* Read one KEY=value line from an os-release document. Quoted values
   keep the text between the quotes. Missing keys leave dst empty. */
int about_os_field(const char *os_release, const char *key, char *dst, size_t dst_len);

/* First 7 characters of BUILD_ID. Shorter values are copied as they are. */
void about_short_build_id(const char *build_id, char *dst, size_t dst_len);

/* vdd-dram microvolts: 1200000 is LPDDR3, 1100000 is LPDDR4. */
void about_ddr_type(long microvolts, char *dst, size_t dst_len);

/* MemTotal sits a little under the physical size because the kernel
   reserves some RAM. Round up to the next 512 MB so a 1 GB board shows
   1 GB and a 2 GB board shows 2 GB. */
void about_marketed_memory(unsigned long long bytes, char *dst, size_t dst_len);

#endif

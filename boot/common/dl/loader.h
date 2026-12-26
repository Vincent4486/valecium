// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <stddef.h>
#include <stdint.h>

void *DL_LoadLibrary(void *file_data, size_t file_size, size_t capacity);
void *DL_LoadSymbol(void *handle, const char *symbol);
int DL_ComputeLoadedSize(const void *file_header, size_t file_size,
                        void *section_headers, uint32_t shnum,
                        size_t *out_size);

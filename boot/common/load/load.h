// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <conf/conf.h>

int Load_Main(const CONF_BootProfile *profile);
int Load_InitializeDisk(const CONF_BootProfile *profile);
int Load_SetupBootData(const CONF_BootProfile *profile);

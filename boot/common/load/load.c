// SPDX-License-Identifier: GPL-3.0-only

#include <stddef.h>
#include <status.h>

#include <dl/bindgen.h>

#include "load.h"

DL_INC
int Load_Main(const CONF_BootProfile *profile)
{
   int rc;

   if (!profile) return -EINVAL;

   rc = Load_InitializeDisk(profile);
   if (rc != SUCCESS) return rc;

   return Load_SetupBootData(profile);
}

// SPDX-License-Identifier: GPL-3.0-only

#include <conf/conf.h>
#include <status.h>

#include "greet.h"

int Greet_ReturnIndex(const CONF_GlobalBoot *conf, int selected)
{
   if (!conf || conf->profile_count <= 0) return -EINVAL;
   if (selected < 0 || selected >= conf->profile_count) return -EINVAL;
   return selected;
}

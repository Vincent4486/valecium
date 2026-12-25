// SPDX-License-Identifier: GPL-3.0-only

#include <status.h>

#include "backend.h"

int usb_initialize(void)
{
   return -ENODEV;
}

bool usb_poll(KB_Key *key)
{
   (void)key;
   return false;
}

// SPDX-License-Identifier: GPL-3.0-only

#include <status.h>

#include "backend.h"

int uart_initialize(void)
{
   return -ENODEV;
}

bool uart_poll(KB_Key *key)
{
   (void)key;
   return false;
}

// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <stdbool.h>

#include <kb/kb.h>

int bluetooth_initialize(void) __attribute__((visibility("hidden")));
bool bluetooth_poll(KB_Key *key) __attribute__((visibility("hidden")));
int usb_initialize(void) __attribute__((visibility("hidden")));
bool usb_poll(KB_Key *key) __attribute__((visibility("hidden")));
int efi_initialize(void) __attribute__((visibility("hidden")));
bool efi_poll(KB_Key *key) __attribute__((visibility("hidden")));
int ps2_initialize(void) __attribute__((visibility("hidden")));
bool ps2_poll(KB_Key *key) __attribute__((visibility("hidden")));
int uart_initialize(void) __attribute__((visibility("hidden")));
bool uart_poll(KB_Key *key) __attribute__((visibility("hidden")));

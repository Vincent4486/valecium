// SPDX-License-Identifier: GPL-3.0-only

#include <stdbool.h>
#include <stdint.h>

#include <status.h>

#include <dl/callback.h>

#include "backend.h"

#if defined(BOOTLOADER_BIOS) && (defined(I686) || defined(x86_64))

#define PS2_STATUS_PORT 0x64
#define PS2_DATA_PORT 0x60
#define PS2_OUTPUT_FULL 0x01
#define PS2_POLL_LIMIT 16
#define KB_SCAN_PREFIX 0xE0
#define KB_SCAN_PAUSE 0xE1
#define KB_SCAN_RELEASE 0x80

static const KB_Key s_ScancodeMap[128] = {
    [0x01] = KB_KEY_ESCAPE,     [0x02] = KB_KEY_1,
    [0x03] = KB_KEY_2,          [0x04] = KB_KEY_3,
    [0x05] = KB_KEY_4,          [0x06] = KB_KEY_5,
    [0x07] = KB_KEY_6,          [0x08] = KB_KEY_7,
    [0x09] = KB_KEY_8,          [0x0A] = KB_KEY_9,
    [0x0B] = KB_KEY_0,          [0x0C] = KB_KEY_MINUS,
    [0x0D] = KB_KEY_EQUAL,      [0x0E] = KB_KEY_BACKSPACE,
    [0x0F] = KB_KEY_TAB,        [0x10] = KB_KEY_Q,
    [0x11] = KB_KEY_W,          [0x12] = KB_KEY_E,
    [0x13] = KB_KEY_R,          [0x14] = KB_KEY_T,
    [0x15] = KB_KEY_Y,          [0x16] = KB_KEY_U,
    [0x17] = KB_KEY_I,          [0x18] = KB_KEY_O,
    [0x19] = KB_KEY_P,          [0x1A] = KB_KEY_LBRACKET,
    [0x1B] = KB_KEY_RBRACKET,   [0x1C] = KB_KEY_ENTER,
    [0x1E] = KB_KEY_A,          [0x1F] = KB_KEY_S,
    [0x20] = KB_KEY_D,          [0x21] = KB_KEY_F,
    [0x22] = KB_KEY_G,          [0x23] = KB_KEY_H,
    [0x24] = KB_KEY_J,          [0x25] = KB_KEY_K,
    [0x26] = KB_KEY_L,          [0x27] = KB_KEY_SEMICOLON,
    [0x28] = KB_KEY_APOSTROPHE, [0x29] = KB_KEY_GRAVE,
    [0x2B] = KB_KEY_BACKSLASH,  [0x2C] = KB_KEY_Z,
    [0x2D] = KB_KEY_X,          [0x2E] = KB_KEY_C,
    [0x2F] = KB_KEY_V,          [0x30] = KB_KEY_B,
    [0x31] = KB_KEY_N,          [0x32] = KB_KEY_M,
    [0x33] = KB_KEY_COMMA,      [0x34] = KB_KEY_PERIOD,
    [0x35] = KB_KEY_SLASH,      [0x37] = KB_KEY_KP_MULTIPLY,
    [0x39] = KB_KEY_SPACE,      [0x3A] = KB_KEY_CAPSLOCK,
    [0x3B] = KB_KEY_F1,         [0x3C] = KB_KEY_F2,
    [0x3D] = KB_KEY_F3,         [0x3E] = KB_KEY_F4,
    [0x3F] = KB_KEY_F5,         [0x40] = KB_KEY_F6,
    [0x41] = KB_KEY_F7,         [0x42] = KB_KEY_F8,
    [0x43] = KB_KEY_F9,         [0x44] = KB_KEY_F10,
    [0x45] = KB_KEY_NUMLOCK,    [0x46] = KB_KEY_SCROLLLOCK,
    [0x47] = KB_KEY_KP_7,       [0x48] = KB_KEY_KP_8,
    [0x49] = KB_KEY_KP_9,       [0x4A] = KB_KEY_KP_MINUS,
    [0x4B] = KB_KEY_KP_4,       [0x4C] = KB_KEY_KP_5,
    [0x4D] = KB_KEY_KP_6,       [0x4E] = KB_KEY_KP_PLUS,
    [0x4F] = KB_KEY_KP_1,       [0x50] = KB_KEY_KP_2,
    [0x51] = KB_KEY_KP_3,       [0x52] = KB_KEY_KP_0,
    [0x53] = KB_KEY_KP_PERIOD,  [0x57] = KB_KEY_F11,
    [0x58] = KB_KEY_F12,
};

static const KB_Key s_ExtendedMap[128] = {
    [0x1C] = KB_KEY_KP_ENTER,    [0x35] = KB_KEY_KP_DIVIDE,
    [0x37] = KB_KEY_PRINTSCREEN, [0x47] = KB_KEY_HOME,
    [0x48] = KB_KEY_UP,          [0x49] = KB_KEY_PAGEUP,
    [0x4B] = KB_KEY_LEFT,        [0x4D] = KB_KEY_RIGHT,
    [0x4F] = KB_KEY_END,         [0x50] = KB_KEY_DOWN,
    [0x51] = KB_KEY_PAGEDOWN,    [0x52] = KB_KEY_INSERT,
    [0x53] = KB_KEY_DELETE,
};

static bool s_Extended;
static uint32_t s_PauseSkip;

#endif

bool ps2_poll(KB_Key *key)
{
#if !defined(BOOTLOADER_BIOS) || (!defined(I686) && !defined(x86_64))
   (void)key;
   return false;
#else
   if (!g_DlCallbackOps || !g_DlCallbackOps->IO_InB) return false;

   for (uint32_t i = 0; i < PS2_POLL_LIMIT; i++)
   {
      uint8_t status = g_DlCallbackOps->IO_InB(PS2_STATUS_PORT);
      if (!(status & PS2_OUTPUT_FULL)) return false;

      uint8_t scancode = g_DlCallbackOps->IO_InB(PS2_DATA_PORT);

      if (s_PauseSkip > 0)
      {
         s_PauseSkip--;
         continue;
      }

      if (scancode == KB_SCAN_PAUSE)
      {
         s_PauseSkip = 2;
         continue;
      }

      if (scancode == KB_SCAN_PREFIX)
      {
         s_Extended = true;
         continue;
      }

      bool released = (scancode & KB_SCAN_RELEASE) != 0;
      uint8_t code = scancode & ~KB_SCAN_RELEASE;
      KB_Key mapped = s_Extended ? s_ExtendedMap[code] : s_ScancodeMap[code];

      s_Extended = false;

      if (released || mapped == KB_KEY_NONE) continue;

      *key = mapped;
      return true;
   }

   return false;

#endif
}

int ps2_initialize(void)
{
#if !defined(BOOTLOADER_BIOS) || (!defined(I686) && !defined(x86_64))
   return -ENODEV;
#else
   s_Extended = false;
   s_PauseSkip = 0;

   if (!g_DlCallbackOps || !g_DlCallbackOps->IO_InB) return -ENODEV;

   for (uint32_t i = 0; i < PS2_POLL_LIMIT; i++)
   {
      uint8_t status = g_DlCallbackOps->IO_InB(PS2_STATUS_PORT);
      if (!(status & PS2_OUTPUT_FULL)) break;
      (void)g_DlCallbackOps->IO_InB(PS2_DATA_PORT);
   }

   return SUCCESS;

#endif
}

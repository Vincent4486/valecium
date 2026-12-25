// SPDX-License-Identifier: GPL-3.0-only

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <status.h>

#include <dl/bindgen.h>

#include "backends/backend.h"
#include "kb.h"

#define KB_BUFFER_SIZE 16

typedef struct
{
   const char *name;
   int (*Initialize)(void);
   bool (*Poll)(KB_Key *key);
} KeyboardBackend;

static const KeyboardBackend s_Backends[] = {
    {"bluetooth", bluetooth_initialize, bluetooth_poll},
    {"usb", usb_initialize, usb_poll},
    {"efi", efi_initialize, efi_poll},
    {"ps2", ps2_initialize, ps2_poll},
    {"uart", uart_initialize, uart_poll},
};

static const KeyboardBackend *s_ActiveBackends[
    sizeof(s_Backends) / sizeof(s_Backends[0])];
static uint32_t s_ActiveBackendCount;
static const char *s_DefaultKeyboard;
static KB_Key s_Buffer[KB_BUFFER_SIZE];
static uint32_t s_Head;
static uint32_t s_Tail;
static uint32_t s_Count;

static KB_Key pop_key(void)
{
   if (s_Count == 0) return KB_KEY_NONE;

   KB_Key key = s_Buffer[s_Head];
   s_Head = (s_Head + 1) % KB_BUFFER_SIZE;
   s_Count--;
   return key;
}

static void select_default_keyboard(void)
{
   uint32_t i;

   s_DefaultKeyboard = NULL;
   s_ActiveBackendCount = 0;

   for (i = 0; i < sizeof(s_Backends) / sizeof(s_Backends[0]); i++)
   {
      if (s_Backends[i].Initialize() != SUCCESS)
         continue;

      if (!s_DefaultKeyboard)
         s_DefaultKeyboard = s_Backends[i].name;

      s_ActiveBackends[s_ActiveBackendCount++] = &s_Backends[i];
   }
}

DL_INC
int KB_Initialize(void)
{
   s_Head = 0;
   s_Tail = 0;
   s_Count = 0;

   select_default_keyboard();

   if (s_ActiveBackendCount == 0) return -ENODEV;
   return SUCCESS;
}

DL_INC
KB_Key KB_ReadKey(void)
{
   KB_Key key;

   while ((key = KB_ReadKeyNB()) == KB_KEY_NONE)
      ;

   return key;
}

DL_INC
KB_Key KB_ReadKeyNB(void)
{
   KB_Key key;
   uint32_t i;

   for (i = 0; i < s_ActiveBackendCount && s_Count < KB_BUFFER_SIZE; i++)
   {
      while (s_Count < KB_BUFFER_SIZE && s_ActiveBackends[i]->Poll(&key))
      {
         if (key == KB_KEY_NONE) break;

         s_Buffer[s_Tail] = key;
         s_Tail = (s_Tail + 1) % KB_BUFFER_SIZE;
         s_Count++;
      }
   }

   return pop_key();
}

DL_INC
char KB_MatchKey(KB_Key key)
{
   if (key >= KB_KEY_A && key <= KB_KEY_Z)
      return (char)('a' + (key - KB_KEY_A));

   if (key >= KB_KEY_0 && key <= KB_KEY_9)
      return (char)('0' + (key - KB_KEY_0));

   if (key >= KB_KEY_KP_1 && key <= KB_KEY_KP_9)
      return (char)('1' + (key - KB_KEY_KP_1));

   switch (key)
   {
   case KB_KEY_ENTER:
   case KB_KEY_KP_ENTER:
      return '\n';
   case KB_KEY_ESCAPE:
      return 27;
   case KB_KEY_BACKSPACE:
      return '\b';
   case KB_KEY_TAB:
      return '\t';
   case KB_KEY_SPACE:
      return ' ';
   case KB_KEY_MINUS:
   case KB_KEY_KP_MINUS:
      return '-';
   case KB_KEY_EQUAL:
      return '=';
   case KB_KEY_LBRACKET:
      return '[';
   case KB_KEY_RBRACKET:
      return ']';
   case KB_KEY_BACKSLASH:
      return '\\';
   case KB_KEY_SEMICOLON:
      return ';';
   case KB_KEY_APOSTROPHE:
      return '\'';
   case KB_KEY_GRAVE:
      return '`';
   case KB_KEY_COMMA:
      return ',';
   case KB_KEY_PERIOD:
   case KB_KEY_KP_PERIOD:
      return '.';
   case KB_KEY_SLASH:
   case KB_KEY_KP_DIVIDE:
      return '/';
   case KB_KEY_KP_MULTIPLY:
      return '*';
   case KB_KEY_KP_PLUS:
      return '+';
   case KB_KEY_KP_0:
      return '0';
   default:
      return '\0';
   }
}

DL_INC
const char *KB_GetDefaultKB(void) { return s_DefaultKeyboard; }

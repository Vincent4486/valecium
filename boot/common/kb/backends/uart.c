// SPDX-License-Identifier: GPL-3.0-only

#include <stdbool.h>
#include <stdint.h>

#include <status.h>

#include <dl/callback.h>

#include "backend.h"

#if defined(BOOTLOADER_BIOS) && (defined(I686) || defined(x86_64))

#define UART_DATA 0x3F8
#define UART_IER  0x3F9
#define UART_FCR  0x3FA
#define UART_LCR  0x3FB
#define UART_MCR  0x3FC
#define UART_LSR  0x3FD
#define UART_SCR  0x3FF

#define UART_LSR_READY 0x01

typedef enum
{
   UART_STATE_NORMAL,
   UART_STATE_ESCAPE,
   UART_STATE_CSI,
   UART_STATE_SS3,
   UART_STATE_DIGIT,
} UART_STATE;

static UART_STATE s_State;
static uint8_t s_Digit;
static uint8_t s_Pending;
static bool s_HasPending;

static bool uart_probe(void)
{
   uint8_t original = g_DlCallbackOps->IO_InB(UART_SCR);

   g_DlCallbackOps->IO_OutB(UART_SCR, 0xA5);
   if (g_DlCallbackOps->IO_InB(UART_SCR) != 0xA5)
   {
      g_DlCallbackOps->IO_OutB(UART_SCR, original);
      return false;
   }

   g_DlCallbackOps->IO_OutB(UART_SCR, original);
   return true;
}

static bool uart_read_byte(uint8_t *out)
{
   uint8_t status;

   if (s_HasPending)
   {
      *out = s_Pending;
      s_HasPending = false;
      return true;
   }

   if (!g_DlCallbackOps || !g_DlCallbackOps->IO_InB) return false;

   status = g_DlCallbackOps->IO_InB(UART_LSR);
   if (status == 0xFF || !(status & UART_LSR_READY)) return false;

   *out = g_DlCallbackOps->IO_InB(UART_DATA);
   return true;
}

static KB_Key ascii_to_key(uint8_t c)
{
   if (c >= 'a' && c <= 'z') return (KB_Key)(KB_KEY_A + (c - 'a'));
   if (c >= 'A' && c <= 'Z') return (KB_Key)(KB_KEY_A + (c - 'A'));
   if (c >= '0' && c <= '9') return (KB_Key)(KB_KEY_0 + (c - '0'));

   switch (c)
   {
   case '\r':
   case '\n':
      return KB_KEY_ENTER;
   case '\b':
   case 0x7F:
      return KB_KEY_BACKSPACE;
   case '\t':
      return KB_KEY_TAB;
   case ' ':
      return KB_KEY_SPACE;
   case '-':
      return KB_KEY_MINUS;
   case '=':
      return KB_KEY_EQUAL;
   case '[':
      return KB_KEY_LBRACKET;
   case ']':
      return KB_KEY_RBRACKET;
   case '\\':
      return KB_KEY_BACKSLASH;
   case ';':
      return KB_KEY_SEMICOLON;
   case '\'':
      return KB_KEY_APOSTROPHE;
   case '`':
      return KB_KEY_GRAVE;
   case ',':
      return KB_KEY_COMMA;
   case '.':
      return KB_KEY_PERIOD;
   case '/':
      return KB_KEY_SLASH;
   default:
      return KB_KEY_NONE;
   }
}

#endif

int uart_initialize(void)
{
#if !defined(BOOTLOADER_BIOS) || (!defined(I686) && !defined(x86_64))
   return -ENODEV;
#else
   s_State = UART_STATE_NORMAL;
   s_Digit = 0;
   s_HasPending = false;

   if (!g_DlCallbackOps || !g_DlCallbackOps->IO_InB ||
       !g_DlCallbackOps->IO_OutB)
      return -ENODEV;

   if (!uart_probe()) return -ENODEV;

   g_DlCallbackOps->IO_OutB(UART_LCR, 0x80);
   g_DlCallbackOps->IO_OutB(UART_DATA, 0x01);
   g_DlCallbackOps->IO_OutB(UART_IER, 0x00);
   g_DlCallbackOps->IO_OutB(UART_LCR, 0x03);
   g_DlCallbackOps->IO_OutB(UART_FCR, 0xC7);
   g_DlCallbackOps->IO_OutB(UART_MCR, 0x0B);
   g_DlCallbackOps->IO_OutB(UART_IER, 0x00);

   for (uint32_t i = 0; i < 16; i++)
   {
      if (!(g_DlCallbackOps->IO_InB(UART_LSR) & UART_LSR_READY)) break;
      (void)g_DlCallbackOps->IO_InB(UART_DATA);
   }

   return SUCCESS;

#endif
}

bool uart_poll(KB_Key *key)
{
#if !defined(BOOTLOADER_BIOS) || (!defined(I686) && !defined(x86_64))
   (void)key;
   return false;
#else
   uint8_t byte;

   if (!key) return false;

   while (uart_read_byte(&byte))
   {
      if (s_State == UART_STATE_NORMAL)
      {
         if (byte == 0x1B)
         {
            s_State = UART_STATE_ESCAPE;
            continue;
         }

         KB_Key mapped = ascii_to_key(byte);
         if (mapped != KB_KEY_NONE)
         {
            *key = mapped;
            return true;
         }
         continue;
      }

      if (s_State == UART_STATE_ESCAPE)
      {
         if (byte == '[')
         {
            s_State = UART_STATE_CSI;
            continue;
         }
         if (byte == 'O')
         {
            s_State = UART_STATE_SS3;
            continue;
         }

         s_State = UART_STATE_NORMAL;
         s_Pending = byte;
         s_HasPending = true;
         *key = KB_KEY_ESCAPE;
         return true;
      }

      if (s_State == UART_STATE_CSI)
      {
         if (byte >= '1' && byte <= '8')
         {
            s_Digit = byte;
            s_State = UART_STATE_DIGIT;
            continue;
         }

         s_State = UART_STATE_NORMAL;
         switch (byte)
         {
         case 'A':
            *key = KB_KEY_UP;
            return true;
         case 'B':
            *key = KB_KEY_DOWN;
            return true;
         case 'C':
            *key = KB_KEY_RIGHT;
            return true;
         case 'D':
            *key = KB_KEY_LEFT;
            return true;
         case 'H':
            *key = KB_KEY_HOME;
            return true;
         case 'F':
            *key = KB_KEY_END;
            return true;
         default:
            continue;
         }
      }

      if (s_State == UART_STATE_SS3)
      {
         s_State = UART_STATE_NORMAL;
         switch (byte)
         {
         case 'A':
            *key = KB_KEY_UP;
            return true;
         case 'B':
            *key = KB_KEY_DOWN;
            return true;
         case 'C':
            *key = KB_KEY_RIGHT;
            return true;
         case 'D':
            *key = KB_KEY_LEFT;
            return true;
         case 'H':
            *key = KB_KEY_HOME;
            return true;
         case 'F':
            *key = KB_KEY_END;
            return true;
         case 'P':
            *key = KB_KEY_F1;
            return true;
         case 'Q':
            *key = KB_KEY_F2;
            return true;
         case 'R':
            *key = KB_KEY_F3;
            return true;
         case 'S':
            *key = KB_KEY_F4;
            return true;
         default:
            continue;
         }
      }

      s_State = UART_STATE_NORMAL;
      if (byte != '~') continue;

      switch (s_Digit)
      {
      case '1':
      case '7':
         *key = KB_KEY_HOME;
         return true;
      case '2':
         *key = KB_KEY_INSERT;
         return true;
      case '3':
         *key = KB_KEY_DELETE;
         return true;
      case '4':
      case '8':
         *key = KB_KEY_END;
         return true;
      case '5':
         *key = KB_KEY_PAGEUP;
         return true;
      case '6':
         *key = KB_KEY_PAGEDOWN;
         return true;
      default:
         continue;
      }
   }

   return false;

#endif
}

// SPDX-License-Identifier: GPL-3.0-only

#include <stddef.h>
#include <stdint.h>

#include <colors.h>

#include <dl/callback.h>

#include "greet.h"

#define GREET_TITLE_MAX 28

static const Video_Color s_Background = {0, 0, 0};
static const Video_Color s_Text = {255, 255, 255};
static const Video_Color s_Title = {85, 170, 255};
static const Video_Color s_Selected = {85, 255, 85};

static void greet_putc(char c, Video_Color color)
{
   if (!g_DlCallbackOps || !g_DlCallbackOps->Video_PutChar) return;

   g_DlCallbackOps->Video_PutChar(c, -1, -1, color);
}

static void greet_puts(const char *str, Video_Color color)
{
   if (!str) return;

   while (*str)
      greet_putc(*str++, color);
}

static void greet_put_uint(unsigned int value, Video_Color color)
{
   char buf[12];
   unsigned int i = 0;

   if (value == 0)
   {
      greet_putc('0', color);
      return;
   }

   while (value > 0 && i < sizeof(buf))
   {
      buf[i++] = (char)('0' + (value % 10));
      value /= 10;
   }

   while (i > 0)
      greet_putc(buf[--i], color);
}

void Greet_ShowProfiles(CONF_GlobalBoot *conf, int selected,
                        int timeout_seconds)
{
   int i;

   if (!conf || !g_DlCallbackOps) return;

   g_DlCallbackOps->Video_ClearScreen(s_Background);

   greet_puts("Valecium OS Boot Menu", s_Title);
   greet_putc('\n', s_Text);
   greet_putc('\n', s_Text);

   for (i = 0; i < conf->profile_count; i++)
   {
      const CONF_BootProfile *profile = &conf->profiles[i];
      const char *title = profile->title[0] ? profile->title : profile->name;
      Video_Color color = (i == selected) ? s_Selected : s_Text;
      int j;

      greet_puts(i == selected ? "> " : "  ", color);
      greet_putc('[', color);
      greet_put_uint((unsigned int)(i + 1), color);
      greet_puts("] ", color);

      for (j = 0; j < GREET_TITLE_MAX && title[j] != '\0'; j++)
         greet_putc(title[j], color);

      if (i == conf->default_profile)
         greet_puts(" *", color);

      greet_putc('\n', color);
   }

   greet_puts("Up/Down+Enter: boot", s_Text);

   if (timeout_seconds > 0)
   {
      greet_puts("  Auto: ", s_Text);
      greet_put_uint((unsigned int)timeout_seconds, s_Text);
      greet_putc('s', s_Text);
   }

   greet_putc('\n', s_Text);
}

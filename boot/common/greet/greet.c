// SPDX-License-Identifier: GPL-3.0-only

#include <stddef.h>
#include <stdint.h>

#include <colors.h>
#include <status.h>

#include <dl/bindgen.h>
#include <dl/callback.h>

#include "greet.h"

#define GREET_SPLASH_MS 1000u
#define GREET_POLL_MS 10u

extern void LOGO_DrawOnScreen(void);

static const Video_Color s_Background = {0, 0, 0};

static void greet_wait_for_splash(void)
{
   uint32_t elapsed = 0;

   while (elapsed < GREET_SPLASH_MS)
   {
      if (KB_ReadKeyNB() != KB_KEY_NONE)
         break;

      if (g_DlCallbackOps->Wait)
         g_DlCallbackOps->Wait(GREET_POLL_MS);

      elapsed += GREET_POLL_MS;
   }
}

void Greet_BigWelcome(void)
{
   if (!g_DlCallbackOps) return;

   g_DlCallbackOps->Video_ClearScreen(s_Background);
   LOGO_DrawOnScreen();
}

DL_INC
int Greet_Show(CONF_GlobalBoot *conf)
{
   int selected;
   int timeout_seconds;
   uint32_t timeout_ms;
   uint32_t elapsed = 0;

   if (!conf || conf->profile_count <= 0 || conf->timeout < 0 ||
       !g_DlCallbackOps)
      return -EINVAL;

   selected = Greet_ReturnIndex(conf, conf->default_profile);
   if (selected < 0) return selected;

   if (conf->timeout == 0)
      return selected;

   Greet_BigWelcome();
   greet_wait_for_splash();

   timeout_seconds = conf->timeout;
   timeout_ms = (uint32_t)timeout_seconds * 1000u;
   Greet_ShowProfiles(conf, selected, timeout_seconds);

   for (;;)
   {
      KB_Key key = KB_ReadKeyNB();

      if (key != KB_KEY_NONE)
      {
         int result = selected;

         if (Greet_HandleKey(key, conf->profile_count, &selected, &result))
            return Greet_ReturnIndex(conf, result);

         Greet_ShowProfiles(conf, selected, timeout_seconds);
         continue;
      }

      if (g_DlCallbackOps->Wait)
         g_DlCallbackOps->Wait(GREET_POLL_MS);

      if (timeout_ms > 0)
      {
         elapsed += GREET_POLL_MS;
         if (elapsed >= timeout_ms)
            return Greet_ReturnIndex(conf, selected);
      }
   }
}

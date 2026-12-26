// SPDX-License-Identifier: GPL-3.0-only

#include <stddef.h>

#include "greet.h"

bool Greet_HandleKey(KB_Key key, int profile_count, int *selected, int *result)
{
   if (!selected || !result || profile_count <= 0) return false;

   switch (key)
   {
   case KB_KEY_UP:
      if (*selected > 0)
         (*selected)--;
      else
         *selected = profile_count - 1;
      return false;

   case KB_KEY_DOWN:
      if (*selected + 1 < profile_count)
         (*selected)++;
      else
         *selected = 0;
      return false;

   case KB_KEY_HOME:
      *selected = 0;
      return false;

   case KB_KEY_END:
      *selected = profile_count - 1;
      return false;

   case KB_KEY_ENTER:
   case KB_KEY_KP_ENTER:
      *result = *selected;
      return true;

   default:
      if (key >= KB_KEY_1 && key <= KB_KEY_9)
      {
         int index = (int)(key - KB_KEY_1);

         if (index < profile_count)
         {
            *selected = index;
            *result = index;
            return true;
         }
      }
      return false;
   }
}

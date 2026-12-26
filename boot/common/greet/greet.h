// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <stdbool.h>

#include <conf/conf.h>
#include <kb/kb.h>

int Greet_Show(CONF_GlobalBoot *conf);
void Greet_BigWelcome(void);
void Greet_ShowProfiles(CONF_GlobalBoot *conf, int selected,
                        int timeout_seconds);
bool Greet_HandleKey(KB_Key key, int profile_count, int *selected,
                     int *result);
int Greet_ReturnIndex(const CONF_GlobalBoot *conf, int selected);

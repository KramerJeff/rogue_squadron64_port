#ifndef RS64_PROFILES_H
#define RS64_PROFILES_H

#include <stdio.h>

#include "settings.h"

#define RS64_PROFILES_OWN_MAX 6
#define RS64_PROFILE_NAME_MAX 13

enum { RS64_PROFILE_N64, RS64_PROFILE_REMASTER, RS64_PROFILE_OWN };
enum { RS64_PROFILE_FULL = -1, RS64_PROFILE_KEPT, RS64_PROFILE_COPIED };

int rs64_profile_holds(Rs64Setting s);
int rs64_profile_count(void);
int rs64_profile_current(void);
int rs64_profile_locked(void);
void rs64_profile_name(int profile, char out[RS64_PROFILE_NAME_MAX + 1]);
void rs64_profile_select(int profile);
void rs64_profile_step(int dir);
int rs64_profile_copy(void);
int rs64_profile_rename(const char *name);
int rs64_profile_delete(void);
int rs64_profile_before_change(void);
void rs64_profile_after_change(void);
void rs64_profiles_reset(void);
int rs64_profiles_parse(const char *key, const char *value);
void rs64_profiles_loaded(void);
int rs64_profiles_write(FILE *f);

#endif

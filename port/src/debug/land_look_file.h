#ifndef RS64_LAND_LOOK_FILE_H
#define RS64_LAND_LOOK_FILE_H

#include <stdio.h>

#include "../land_look.h"

int rs64_land_look_read(const char *text, Rs64LandLook *look);
int rs64_land_look_load(const char *path, Rs64LandLook *look);
void rs64_land_look_write(FILE *out, const Rs64LandLook *look);

#endif

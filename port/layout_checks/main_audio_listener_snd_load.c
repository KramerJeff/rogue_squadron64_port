#include "main/audio_listener_snd_load.c"
#include "layout_check.h"

RS64_PLACE_INSIDE(struct CameraObject, mtx.m, 0x4, struct ListenerCameraView, downX);
RS64_PLACE_INSIDE(struct CameraObject, mtx.m, 0x8, struct ListenerCameraView, headingX);
RS64_PLACE_INSIDE(struct CameraObject, mtx.m, 0x10, struct ListenerCameraView, downY);
RS64_PLACE_INSIDE(struct CameraObject, mtx.m, 0x14, struct ListenerCameraView, headingY);
RS64_PLACE_INSIDE(struct CameraObject, mtx.m, 0x1C, struct ListenerCameraView, downZ);
RS64_PLACE_INSIDE(struct CameraObject, mtx.m, 0x20, struct ListenerCameraView, headingZ);
RS64_PLACE_INSIDE(struct CameraObject, mtx.m, 0x24, struct ListenerCameraView, posX);
RS64_PLACE_INSIDE(struct CameraObject, mtx.m, 0x28, struct ListenerCameraView, posY);
RS64_PLACE_INSIDE(struct CameraObject, mtx.m, 0x2C, struct ListenerCameraView, posZ);

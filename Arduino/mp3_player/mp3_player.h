#ifndef _MP3_PLAYER_H_
#define _MP3_PLAYER_H_

#include <lvgl.h>

#ifdef __cplusplus
extern "C" {
#endif

void StopFun(lv_event_t *e);
void PlayFun(lv_event_t *e);
void NextFun(lv_event_t *e);
void PreviousFun(lv_event_t *e);
void VolumeChanged(lv_event_t *e);

#ifdef __cplusplus
} /*extern "C"*/
#endif

#endif
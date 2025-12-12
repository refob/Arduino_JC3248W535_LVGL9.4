#include <lvgl.h>
#include "ui_Main.h"
#include "mp3_player.h"

void gui_setup(void) {
  ui_Main_screen_init();
  lv_disp_load_scr(ui_Main);

  lv_obj_add_event_cb(ui_ButtonPrevious, PreviousFun, LV_EVENT_PRESSED, NULL);
  lv_obj_add_event_cb(ui_ButtonStop, StopFun, LV_EVENT_PRESSED, NULL);
  lv_obj_add_event_cb(ui_ButtonPlay, PlayFun, LV_EVENT_PRESSED, NULL);
  lv_obj_add_event_cb(ui_ButtonNext, NextFun, LV_EVENT_PRESSED, NULL);
  lv_obj_add_event_cb(ui_SliderVolume, VolumeChanged, LV_EVENT_VALUE_CHANGED, NULL);
}

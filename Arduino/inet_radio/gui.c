#include <lvgl.h>
#include "ui_Main.h"
#include "inet_radio.h"

void gui_setup(void) {
  ui_Main_screen_init();
  lv_disp_load_scr(ui_Main);

  lv_obj_add_event_cb(ui_ButtonStop, StopFun, LV_EVENT_CLICKED, NULL);
  lv_obj_add_event_cb(ui_volume, VolumeChanged, LV_EVENT_VALUE_CHANGED, NULL);
  lv_obj_add_event_cb(ui_selectRadio, selectRadio, LV_EVENT_VALUE_CHANGED, NULL);
}

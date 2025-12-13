#include <WiFi.h>
#include <lvgl.h>
#include <Arduino_GFX_Library.h>
#include <Wire.h>
#include <Audio.h>
#include "esp_lcd_touch_axs15231b.h"
#include "pincfg_JC3248W535.h"
#include "inet_radio.h"
#include "gui.h"
#include "ui_Main.h"

#define LV_DISPLAY_ROTATION LV_DISPLAY_ROTATION_90
#define LV_USE_LOG 0

Arduino_DataBus *bus = new Arduino_ESP32QSPI(TFT_CS, TFT_SCK, TFT_SDA0, TFT_SDA1, TFT_SDA2, TFT_SDA3);
// The AXS15231b display controller does not support hardware rotation
Arduino_GFX *gfx = new Arduino_AXS15231B(bus, TFT_RST, 0 /* HW rotation */, false, TFT_HEIGHT, TFT_WIDTH);

const char *ssid = "<your_ssid>";
const char *password = "<your_password>";

uint32_t screenWidth, screenHeight, bufSize;
lv_display_t *disp;
lv_color_t *disp_draw_buf;
uint8_t *rotated_buf;

Audio audio;
TaskHandle_t audioTaskHandle;

String stationNames[] = {
  "FFH Radio",
  "Radio Paradise (AAC 320)",
  "BBC Radio 1 Dance",
  "Rusongs"
};

String stationURLs[] = {
  "http://mp3.ffh.de/radioffh/hqlivestream.mp3",
  "http://stream.radioparadise.com/aac-320",
  "http://bbcmedia.ic.llnwd.net/stream/bbcmedia_radio1_dance_mf_p",
  "http://listen.rusongs.ru/ru-mp3-128"
};

int totalStations = sizeof(stationURLs) / sizeof(stationURLs[0]);
int currentStation = 0;
bool isPlaying = false;
bool uiNeedsUpdate = false;
String currentStreamTitle = "";

void my_disp_flush(lv_display_t *disp, const lv_area_t *area, uint8_t *px_map) {
  uint32_t w = lv_area_get_width(area);
  uint32_t h = lv_area_get_height(area);
  lv_display_rotation_t rotation = lv_display_get_rotation(disp);
  if (rotation == LV_DISPLAY_ROTATION_0) {
    gfx->draw16bitRGBBitmap(area->x1, area->y1, (uint16_t *)px_map, w, h);
  } else {
    lv_area_t rotated_area = *area;
    lv_color_format_t cf = lv_display_get_color_format(disp);
    uint32_t w_stride = lv_draw_buf_width_to_stride(w, cf);
    uint32_t h_stride = lv_draw_buf_width_to_stride(h, cf);
    lv_display_rotate_area(disp, &rotated_area);
    if (rotation == LV_DISPLAY_ROTATION_180)
      lv_draw_sw_rotate(px_map, rotated_buf, w, h, w_stride, w_stride, rotation, cf);
    else
      lv_draw_sw_rotate(px_map, rotated_buf, w, h, w_stride, h_stride, rotation, cf);
    w = lv_area_get_width(&rotated_area);
    h = lv_area_get_height(&rotated_area);
    gfx->draw16bitRGBBitmap(rotated_area.x1, rotated_area.y1, (uint16_t *)rotated_buf, w, h);
  }
  lv_disp_flush_ready(disp);
}

void my_touchpad_read(lv_indev_t *indev, lv_indev_data_t *data) {
  touch_data_t touch_data;
  bsp_touch_read();

  if (bsp_touch_get_coordinates(&touch_data)) {
    data->state = LV_INDEV_STATE_PR;
    /*Set the coordinates*/
    data->point.x = touch_data.coords[0].x;
    data->point.y = touch_data.coords[0].y;
  } else {
    data->state = LV_INDEV_STATE_REL;
  }
}

void startStream(int index) {
  audio.stopSong();
  delay(150);
  audio.connecttohost(stationURLs[index].c_str());
  isPlaying = true;
  currentStreamTitle = stationNames[index];
  uiNeedsUpdate = true;
}

void StopFun(lv_event_t *e) {
  audio.stopSong();
  isPlaying = false;
  currentStreamTitle = "Stopped";
  uiNeedsUpdate = true;
}

void VolumeChanged(lv_event_t *e) {
  lv_obj_t *slider = (lv_obj_t *)lv_event_get_target(e);
  char buf[8];
  int vol = lv_slider_get_value(slider);
  lv_snprintf(buf, sizeof(buf), "%d%%", vol);
  lv_label_set_text(ui_volumeLabel, buf);
  lv_obj_align_to(ui_volumeLabel, slider, LV_ALIGN_OUT_BOTTOM_MID, 0, 10);
  int volHW = (int)vol / 4.7;
  audio.setVolume(volHW);  // 0 to 21
  Serial.printf("Volume: %d\n", volHW);
}

void selectRadio(lv_event_t *e) {
  uint16_t index = lv_dropdown_get_selected(ui_selectRadio);
  if (index < totalStations) {
    currentStation = index;
    startStream(currentStation);
  }
}

void populateStations() {
  String options = "";
  for (int i = 0; i < totalStations; i++) {
    options += stationNames[i];
    if (i < totalStations - 1) options += "\n";
  }
  lv_dropdown_set_options(ui_selectRadio, options.c_str());
}

#if LV_USE_LOG != 0
void my_print(lv_log_level_t level, const char *buf) {
  LV_UNUSED(level);
  Serial.println(buf);
  Serial.flush();
}
#endif

uint32_t millis_cb(void) {
  return millis();
}

void my_audio_info(Audio::msg_t m) {
  Serial.printf("audio %s: %s\n", m.s, m.msg);
}

// === Audio Task (Runs on Core 1) ===
void TaskAudio(void *param) {
  while (true) {
    audio.loop();
    vTaskDelay(1);
  }
}

void setup() {
  Serial.begin(115200);
  // Serial.setDebugOutput(true);
  // while(!Serial);
  Wire.begin(TOUCH_PIN_NUM_I2C_SDA, TOUCH_PIN_NUM_I2C_SCL);
  Wire.setClock(TOUCH_PIN_NUM_I2C_CLOCK);
  bsp_touch_init(&Wire, -1, 0, TFT_HEIGHT, TFT_WIDTH);
  Serial.println("Arduino_GFX LVGL_Arduino_v9 example ");
  String LVGL_Arduino = String('V') + lv_version_major() + "." + lv_version_minor() + "." + lv_version_patch();
  Serial.println(LVGL_Arduino);
  if (!gfx->begin()) {
    Serial.println("gfx->begin() failed!");
  }
  gfx->fillScreen(RGB565_BLACK);
  pinMode(TFT_BLK, OUTPUT);
  digitalWrite(TFT_BLK, HIGH);
  lv_init();
  lv_tick_set_cb(millis_cb); /*Set a tick source so that LVGL will know how much time elapsed. */
#if LV_USE_LOG != 0
  lv_log_register_print_cb(my_print); /* register print function for debugging */
#endif
  screenWidth = gfx->width();
  screenHeight = gfx->height();
  bufSize = screenWidth * screenHeight;
  disp_draw_buf = (lv_color_t *)heap_caps_malloc(bufSize * 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  rotated_buf = (uint8_t *)heap_caps_malloc(bufSize * 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!disp_draw_buf || !rotated_buf) {
    Serial.println("LVGL disp_draw_buf allocate failed!");
  } else {
    disp = lv_display_create(screenWidth, screenHeight);
    lv_display_set_rotation(disp, LV_DISPLAY_ROTATION);
    lv_display_set_flush_cb(disp, my_disp_flush);
    lv_display_set_buffers(disp, disp_draw_buf, NULL, bufSize * 2, LV_DISPLAY_RENDER_MODE_FULL);

    lv_indev_t *indev = lv_indev_create();           /*Initialize the (dummy) input device driver*/
    lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER); /*Touchpad should have POINTER type*/
    lv_indev_set_read_cb(indev, my_touchpad_read);

    gui_setup();
    populateStations();
  }

  Serial.println("GUI setup done");

  WiFi.begin(ssid, password);
  Serial.print("Connecting to WiFi");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("Connected!");

  // Audio Init
  Audio::audio_info_callback = my_audio_info;
  audio.setPinout(AUDIO_I2S_BCK_IO, AUDIO_I2S_LRCK_IO, AUDIO_I2S_DO_IO);
  audio.setVolume((int)(0.3*21));

  // Start audio task on core 1
  xTaskCreatePinnedToCore(TaskAudio, "TaskAudio", 4096, NULL, 3, &audioTaskHandle, 1);
  startStream(currentStation);
}

void loop() {
  static uint32_t last_ui = 0;
  if (millis() - last_ui > 50) {
    lv_timer_handler(); /* let the GUI do its work */
    if (uiNeedsUpdate) {
      lv_label_set_text(ui_statioName, currentStreamTitle.c_str());
      uiNeedsUpdate = false;
    }
    last_ui = millis();
  }
  delay(1);
}

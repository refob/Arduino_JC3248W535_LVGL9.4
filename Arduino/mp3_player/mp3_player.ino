#include <lvgl.h>
#include <Arduino_GFX_Library.h>
#include <Wire.h>
#include <Audio.h>
#include <FS.h>
#include <SD_MMC.h>
#include "esp_lcd_touch_axs15231b.h"
#include "pincfg_JC3248W535.h"
#include "mp3_player.h"
#include "gui.h"
#include "ui_Main.h"

#define LV_DISPLAY_ROTATION LV_DISPLAY_ROTATION_90
#define LV_USE_LOG 0

Arduino_DataBus *bus = new Arduino_ESP32QSPI(TFT_CS, TFT_SCK, TFT_SDA0, TFT_SDA1, TFT_SDA2, TFT_SDA3);
// The AXS15231b display controller does not support hardware rotation
Arduino_GFX *gfx = new Arduino_AXS15231B(bus, TFT_RST, 0 /* HW rotation */, false, TFT_HEIGHT, TFT_WIDTH);

#define MP3_FOLDER "/music"

uint32_t screenWidth, screenHeight, bufSize;
lv_display_t *disp;
lv_color_t *disp_draw_buf;
uint8_t *rotated_buf;

Audio audio;
TaskHandle_t audioTaskHandle;

char *mp3Files[50];
char path[80];

int totalFiles = 0;
int currentFile = 0;
bool isPlaying = false;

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

// === Play MP3 File ===
void playMP3(char *filename) {
  Serial.printf("Playing \"%s\"\n", filename);
  audio.stopSong();
  delay(150);  // Short settle time
  sprintf(path, "%s/%s", MP3_FOLDER, filename);
  audio.connecttoFS(SD_MMC, path);
  isPlaying = true;
  // Update label text on UI
  lv_label_set_text(ui_LabelSong, filename);
}

// === Scan MP3 Files ===
void scanSD() {
  File root = SD_MMC.open(MP3_FOLDER);
  while (File file = root.openNextFile()) {
    String name = file.name();
    if (name.endsWith(".mp3") && totalFiles < 50) {
      mp3Files[totalFiles++] = strdup(name.c_str());
      Serial.println("MP3 Found: " + name);
    }
  }
}

// === Button Events ===
void StopFun(lv_event_t *e) {
  Serial.println(">> Stop");
  lv_label_set_text(ui_LabelSong, "Stopped");
  audio.stopSong();
  isPlaying = false;
}

void PlayFun(lv_event_t *e) {
  Serial.println(">> Play");
  if (!isPlaying && totalFiles > 0) {
    playMP3(mp3Files[currentFile]);
  }
}

void NextFun(lv_event_t *e) {
  Serial.println(">> Next");
  if (totalFiles == 0) return;
  currentFile = (currentFile + 1) % totalFiles;
  playMP3(mp3Files[currentFile]);
}

void PreviousFun(lv_event_t *e) {
  Serial.println(">> Previous");
  if (totalFiles == 0) return;
  currentFile = (currentFile - 1 + totalFiles) % totalFiles;
  playMP3(mp3Files[currentFile]);
}

void VolumeChanged(lv_event_t *e) {
  lv_obj_t *slider = (lv_obj_t *)lv_event_get_target(e);
  char buf[8];
  int vol = lv_slider_get_value(slider);
  lv_snprintf(buf, sizeof(buf), "%d%%", vol);
  lv_label_set_text(ui_LabelVolume, buf);
  lv_obj_align_to(ui_LabelVolume, slider, LV_ALIGN_OUT_BOTTOM_MID, 0, 10);
  int volHW = (int)vol / 4.7;
  audio.setVolume(volHW);  // 0 to 21
  Serial.printf("Volume: %d\n", volHW);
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
  pinMode(SD_MMC_CMD, INPUT_PULLUP);
  pinMode(SD_MMC_CLK, OUTPUT);
  digitalWrite(SD_MMC_CLK, LOW);
  delay(200);
  digitalWrite(SD_MMC_CLK, HIGH);
  delay(200);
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
  }

  Serial.println("GUI setup done");

  // SD Card Init
  if (!SD_MMC.setPins(SD_MMC_CLK, SD_MMC_CMD, SD_MMC_D0)) {
    Serial.println("Pin change failed!");
    return;
  }
  // mountpoint, mode1bit, format_if_mount_failed, sdmmc_frequency
  // SDMMC_FREQ_DEFAULT, BOARD_MAX_SDMMC_FREQ, SDMMC_FREQ_52M
  if (!SD_MMC.begin("/sdmmc", true, false, SDMMC_FREQ_DEFAULT)) {
    Serial.println("Card Mount Failed");
    return;
  } else {
    scanSD();
    Serial.printf("Found %d MP3 Files\n", totalFiles);
  }

  // Audio Init
  Audio::audio_info_callback = my_audio_info;
  audio.setPinout(AUDIO_I2S_BCK_IO, AUDIO_I2S_LRCK_IO, AUDIO_I2S_DO_IO);
  audio.setVolume(4);

  // Start audio task on core 1
  xTaskCreatePinnedToCore(TaskAudio, "TaskAudio", 4096, NULL, 1, &audioTaskHandle, 1);
}

void loop() {
  lv_task_handler(); /* let the GUI do its work */
  delay(5);
}

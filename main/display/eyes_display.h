#pragma once
// چشم‌های متحرک برای OLED مدل SSD1306 (128x64)
// مسیر فایل: main/display/eyes_display.h
//
// این کلاس از LVGL استفاده نمی‌کند و مستقیم روی پنل می‌کشد، پس به
// نسخه LVGL یا ساختار داخلی OledDisplay وابسته نیست.
// فقط SetEmotion() را بازنویسی می‌کند؛ بقیه متدهای Display (متن، وضعیت، ...) بی‌اثرند.

#include "display/display.h"

#include <esp_lcd_panel_ops.h>
#include <esp_log.h>
#include <esp_random.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <string>
#include <vector>

class EyesDisplay : public NoDisplay {
public:
    enum Look { kNeutral = 0, kHappy, kSad, kAngry, kSurprised, kSleepy, kWink, kThinking };

    EyesDisplay(esp_lcd_panel_handle_t panel, int width, int height, bool mirror_x, bool mirror_y)
        : panel_(panel), width_(width), height_(height), fb_((width * height) / 8, 0) {
        esp_lcd_panel_mirror(panel_, mirror_x, mirror_y);
        xTaskCreate(&EyesDisplay::TaskEntry, "eyes", 4096, this, 2, nullptr);
    }

    bool SetEmotion(const char* emotion) override {
        look_ = MapEmotion(emotion);
        return true;
    }
void SetMicrophoneEnabled(bool enabled) {
    microphone_enabled_.store(enabled);
}
private:
    esp_lcd_panel_handle_t panel_;
    int width_;
    int height_;
    std::vector<uint8_t> fb_;  // فریم‌بافر ۱ بیتی، چیدمان صفحه‌ای SSD1306
    std::atomic<int> look_{kNeutral};
    std::atomic<bool> microphone_enabled_{true};
    static int MapEmotion(const char* e) {
        if (e == nullptr) return kNeutral;
        std::string s(e);
        if (s == "happy" || s == "laughing" || s == "funny" || s == "loving" ||
            s == "delicious" || s == "kissy" || s == "relaxed" || s == "cool" ||
            s == "confident" || s == "silly") return kHappy;
        if (s == "sad" || s == "crying" || s == "embarrassed" || s == "confused") return kSad;
        if (s == "angry") return kAngry;
        if (s == "surprised" || s == "shocked") return kSurprised;
        if (s == "excited") return kSurprised;
        if (s == "sleepy") return kSleepy;
        if (s == "winking") return kWink;
        if (s == "thinking") return kThinking;
        return kNeutral;
    }

    static void TaskEntry(void* arg) {
        static_cast<EyesDisplay*>(arg)->Run();
    }

    void Run() {
        int blink = 0;
        int next_blink = 40 + (int)(esp_random() % 80);
        float gx = 0, gy = 0, tx = 0, ty = 0;
        int next_gaze = 30;
        TickType_t last = xTaskGetTickCount();
        while (true) {
            int look = look_.load();

            if (blink > 0) {
                blink++;
                if (blink > 8) {
                    blink = 0;
                    next_blink = 40 + (int)(esp_random() % 100);
                }
            } else if (--next_blink <= 0) {
                blink = 1;
            }

            if (--next_gaze <= 0) {
                tx = (float)((int)(esp_random() % 17) - 8);
                ty = (float)((int)(esp_random() % 9) - 4);
                next_gaze = 25 + (int)(esp_random() % 50);
            }
            if (look == kThinking) { tx = 8; ty = -6; }
            gx += (tx - gx) * 0.35f;
            gy += (ty - gy) * 0.35f;

            float open = (blink == 0) ? 1.0f : fabsf((float)blink - 4.0f) / 4.0f;
            Render(look, open, (int)lroundf(gx), (int)lroundf(gy));
            esp_lcd_panel_draw_bitmap(panel_, 0, 0, width_, height_, fb_.data());
            vTaskDelayUntil(&last, pdMS_TO_TICKS(40));
        }
    }

   // ---------- ابزارهای نقاشی ----------
    void Px(int x, int y, bool on) {
        if (x < 0 || y < 0 || x >= width_ || y >= height_) return;
        uint8_t& b = fb_[(y >> 3) * width_ + x];
        if (on) b |= (1 << (y & 7));
        else b &= ~(1 << (y & 7));
    }

    void FillRoundRect(int x, int y, int w, int h, int r, bool on = true) {
        r = std::min(r, std::min(w, h) / 2);
        for (int row = 0; row < h; row++) {
            int inset = 0;
            if (row < r) {
                float dy = r - row - 0.5f;
                inset = (int)ceilf(r - sqrtf(fmaxf(0.f, (float)(r*r) - dy*dy)));
            } else if (row >= h-r) {
                float dy = row - (h-r) + 0.5f;
                inset = (int)ceilf(r - sqrtf(fmaxf(0.f, (float)(r*r) - dy*dy)));
            }
            for (int col = inset; col < w-inset; col++)
                Px(x+col, y+row, on);
        }
    }

    void Ring(int cx, int cy, int ro, int ri) {
        for (int y = -ro; y <= ro; y++) {
            for (int x = -ro; x <= ro; x++) {
                int d2 = x*x + y*y;
                if (d2 <= ro*ro && d2 >= ri*ri)
                    Px(cx+x, cy+y, true);
            }
        }
    }

    // ---------- شکل چشم‌های قبلی ----------
    static constexpr int kEyeW = 32;
    static constexpr int kEyeH = 32;

    void NormalEye(int cx, int cy, int h) {
        h = std::max(4, h);
        FillRoundRect(cx-kEyeW/2, cy-h/2, kEyeW, h,
                      std::min(12, h/2));
    }

    void ArchEye(int cx, int cy) {
        for (int dx = 0; dx < kEyeW; dx++) {
            float t = (dx-(kEyeW-1)/2.0f)/(kEyeW/2.0f);
            int yb = cy+6-(int)(12.0f*(1.0f-t*t));
            for (int k = 0; k < 7; k++)
                Px(cx-kEyeW/2+dx, yb+k, true);
        }
    }

    void SlantedEye(int cx, int cy, bool is_left,
                    bool angry, float open) {
        int h = std::max(4, (int)(34*open));
        int top = cy-h/2;
        FillRoundRect(cx-kEyeW/2, top, kEyeW, h,
                      std::min(10, h/2));

        for (int dx = 0; dx < kEyeW; dx++) {
            float f = dx/(float)(kEyeW-1);
            float inner = is_left ? f : 1.0f-f;
            float cut = angry ? inner : 1.0f-inner;
            int n = (int)(cut*16.0f*open);
            for (int y = 0; y < n; y++)
                Px(cx-kEyeW/2+dx, top+y, false);
        }
    }

    // ---------- مردمک سیاه متحرک ----------
    void DrawPupil(int cx, int cy, int r) {
        for (int y = -r; y <= r; y++) {
            for (int x = -r; x <= r; x++) {
                if (x*x+y*y <= r*r)
                    Px(cx+x, cy+y, false);
            }
        }
    }
void DrawMicrophoneIcon() {
    // بدنه میکروفون
    FillRoundRect(117, 2, 5, 7, 2, true);

    // پایه میکروفون
    for (int y = 7; y <= 10; y++) {
        Px(116, y, true);
        Px(122, y, true);
    }

    // پایه عمودی
    for (int y = 10; y <= 12; y++) {
        Px(119, y, true);
    }

    // خط زیر میکروفون
    for (int x = 116; x <= 122; x++) {
        Px(x, 12, true);
    }

    // علامت ضربدر در حالت خاموش
    if (!microphone_enabled_.load()) {
        for (int i = 0; i < 13; i++) {
            Px(113 + i, 1 + i, true);
        }
    }
}
    void Render(int look, float open, int gx, int gy) {
        std::fill(fb_.begin(), fb_.end(), 0);

        const int cy = height_/2 + gy;
        const int lx = width_/2 - 24;
        const int rx = width_/2 + 24;

        // حرکت مردمک فقط در محدوده چشم
        int pupilOffset = std::max(-6, std::min(6, gx));

        switch (look) {
        case kHappy:
            ArchEye(lx, cy);
            ArchEye(rx, cy);
            break;

        case kSad:
            SlantedEye(lx, cy+4, true, false, open);
            SlantedEye(rx, cy+4, false, false, open);
            if (open > 0.35f) {
                DrawPupil(lx+pupilOffset, cy+4, 4);
                DrawPupil(rx+pupilOffset, cy+4, 4);
            }
            break;

        case kAngry:
            SlantedEye(lx, cy, true, true, open);
            SlantedEye(rx, cy, false, true, open);
            if (open > 0.35f) {
                DrawPupil(lx+pupilOffset, cy, 4);
                DrawPupil(rx+pupilOffset, cy, 4);
            }
            break;

        case kSurprised:
            Ring(lx, cy, 18, 7);
            Ring(rx, cy, 18, 7);
            break;

        case kSleepy:
            NormalEye(lx, cy+6, 10);
            NormalEye(rx, cy+6, 10);
            break;

        case kWink:
            NormalEye(lx, cy, (int)(kEyeH*open));
            FillRoundRect(rx-kEyeW/2, cy-2, kEyeW, 4, 2);
            if (open > 0.35f)
                DrawPupil(lx+pupilOffset, cy, 4);
            break;

        default:
            NormalEye(lx, cy, (int)(kEyeH*open));
            NormalEye(rx, cy, (int)(kEyeH*open));

            if (open > 0.35f) {
                DrawPupil(lx+pupilOffset, cy, 4);
                DrawPupil(rx+pupilOffset, cy, 4);
            }
            break;
        }
  DrawMicrophoneIcon();
    }
};

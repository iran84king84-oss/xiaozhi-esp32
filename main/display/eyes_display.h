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

private:
    esp_lcd_panel_handle_t panel_;
    int width_;
    int height_;
    std::vector<uint8_t> fb_;  // فریم‌بافر ۱ بیتی، چیدمان صفحه‌ای SSD1306
    std::atomic<int> look_{kNeutral};

    static int MapEmotion(const char* e) {
        if (e == nullptr) return kNeutral;
        std::string s(e);
        if (s == "happy" || s == "laughing" || s == "funny" || s == "loving" ||
            s == "delicious" || s == "kissy" || s == "relaxed" || s == "cool" ||
            s == "confident" || s == "silly") return kHappy;
        if (s == "sad" || s == "crying" || s == "embarrassed" || s == "confused") return kSad;
        if (s == "angry") return kAngry;
        if (s == "surprised" || s == "shocked") return kSurprised;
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
                inset = (int)ceilf(r - sqrtf(fmaxf(0.f, (float)(r * r) - dy * dy)));
            } else if (row >= h - r) {
                float dy = row - (h - r) + 0.5f;
                inset = (int)ceilf(r - sqrtf(fmaxf(0.f, (float)(r * r) - dy * dy)));
            }
            for (int col = inset; col < w - inset; col++) Px(x + col, y + row, on);
        }
    }

    void Ring(int cx, int cy, int ro, int ri) {
        for (int y = -ro; y <= ro; y++) {
            for (int x = -ro; x <= ro; x++) {
                int d2 = x * x + y * y;
                if (d2 <= ro * ro && d2 >= ri * ri) Px(cx + x, cy + y, true);
            }
        }
    }

 // ---------- چشم‌های خطی سفید با داخل سیاه ----------

static constexpr int kEyeW = 42;
static constexpr int kEyeH = 28;

// رسم دایره سفید
void DrawCircle(int cx, int cy, int r) {
    for (int y = -r; y <= r; y++) {
        for (int x = -r; x <= r; x++) {
            if (x * x + y * y <= r * r)
                Px(cx + x, cy + y, true);
        }
    }
}

// رسم خط سفید
void DrawLine(int x1, int y1, int x2, int y2) {
    int steps = std::max(abs(x2 - x1), abs(y2 - y1));
    for (int i = 0; i <= steps; i++) {
        float t = steps ? (float)i / steps : 0;
        int x = x1 + (int)((x2 - x1) * t);
        int y = y1 + (int)((y2 - y1) * t);
        Px(x, y, true);
        Px(x, y + 1, true);
    }
}

// چشم با حاشیه سفید و فضای داخلی سیاه
void DrawEye(int cx, int cy, int h, int pupilX = 0) {
    h = std::max(10, h);

    int x = cx - kEyeW / 2;
    int y = cy - h / 2;

    FillRoundRect(x, y, kEyeW, h, 11, true);

    // داخل چشم سیاه
    FillRoundRect(x + 2, y + 2, kEyeW - 4,
                  h - 4, 9, false);

    // مردمک سفید
    DrawCircle(cx + pupilX, cy, 4);
}

// ابروها
void DrawEyebrows(int lx, int rx, int y) {
    DrawLine(lx - 14, y, lx + 12, y - 2);
    DrawLine(rx - 12, y - 2, rx + 14, y);
}

// لبخند سفید
void DrawSmile(int cx, int y) {
    for (int x = -11; x <= 11; x++) {
        int yy = y + (x * x) / 35;
        Px(cx + x, yy, true);
        Px(cx + x, yy + 1, true);
    }
}

void Render(int look, float open, int gx, int gy) {
    std::fill(fb_.begin(), fb_.end(), 0);

    const int cy = 32 + gy;
    const int lx = 40 + gx;
    const int rx = 88 + gx;

    int eyeHeight = (int)(kEyeH * open);

    if (look == kSurprised)
        eyeHeight = 32;

    if (look == kSleepy)
        eyeHeight = 13;

    if (look == kHappy)
        eyeHeight = 19;

    // چشم‌ها
    DrawEye(lx, cy, eyeHeight);
    DrawEye(rx, cy, eyeHeight);

    // ابروها
    DrawEyebrows(lx, rx, 13 + gy);

    // دهان
    DrawSmile(64, 51 + gy);
}
    void Render(int look, float open, int gx, int gy) {
        std::fill(fb_.begin(), fb_.end(), 0);
        const int cy = height_ / 2 + gy;
        const int lx = width_ / 2 - 24 + gx;
        const int rx = width_ / 2 + 24 + gx;

        switch (look) {
        case kHappy:
            ArchEye(lx, cy);
            ArchEye(rx, cy);
            break;
        case kSad:
            SlantedEye(lx, cy + 4, true, false, open);
            SlantedEye(rx, cy + 4, false, false, open);
            break;
        case kAngry:
            SlantedEye(lx, cy, true, true, open);
            SlantedEye(rx, cy, false, true, open);
            break;
        case kSurprised:
            Ring(lx, cy, 18, 7);
            Ring(rx, cy, 18, 7);
            break;
        case kSleepy:
            NormalEye(lx, cy + 6, 10);
            NormalEye(rx, cy + 6, 10);
            break;
        case kWink:
            NormalEye(lx, cy, (int)(kEyeH * open));
            FillRoundRect(rx - kEyeW / 2, cy - 2, kEyeW, 4, 2);
            break;
        case kThinking:
        case kNeutral:
        default:
            NormalEye(lx, cy, (int)(kEyeH * open));
            NormalEye(rx, cy, (int)(kEyeH * open));
            break;
        }
    }
};

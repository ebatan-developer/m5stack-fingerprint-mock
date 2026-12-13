#include <M5Unified.h>
#include <math.h>

M5Canvas canvas(&M5.Display);

static uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) { return M5.Display.color565(r, g, b); }

// 小さな星(4つのとんがり)
static void star(int x, int y, int s, uint16_t c) {
  canvas.fillTriangle(x, y - s, x - s / 3, y, x + s / 3, y, c);
  canvas.fillTriangle(x, y + s, x - s / 3, y, x + s / 3, y, c);
  canvas.fillTriangle(x - s, y, x, y - s / 3, x, y + s / 3, c);
  canvas.fillTriangle(x + s, y, x, y - s / 3, x, y + s / 3, c);
}

void setup() {
  auto cfg = M5.config();
  M5.begin(cfg);
  M5.Display.setBrightness(180);
  canvas.setPsram(true);
  canvas.setColorDepth(16);
  canvas.createSprite(M5.Display.width(), M5.Display.height());
}

void loop() {
  M5.update();
  uint32_t t = millis();

  const uint16_t bg     = rgb(255, 228, 240);  // うすピンク
  const uint16_t card   = rgb(255, 255, 255);
  const uint16_t shadow = rgb(245, 200, 220);
  const uint16_t face   = rgb(255, 236, 170);  // クリーム色
  const uint16_t edge   = rgb(255, 190, 120);
  const uint16_t cheek  = rgb(255, 150, 170);
  const uint16_t ink    = rgb(90, 60, 70);
  const uint16_t text   = rgb(255, 105, 150);

  canvas.fillScreen(bg);

  // ちかちか光る星
  uint16_t sc[3] = {rgb(255, 255, 255), rgb(255, 215, 120), rgb(190, 170, 255)};
  const int sx[6] = {18, 300, 40, 285, 160, 12};
  const int sy[6] = {20, 30, 215, 200, 8, 120};
  for (int i = 0; i < 6; i++) {
    float k = (sinf(t / 400.0f + i * 1.3f) + 1) / 2;  // 0..1
    star(sx[i], sy[i], 4 + (int)(k * 6), sc[i % 3]);
  }

  // カード
  canvas.fillRoundRect(34, 28, 256, 196, 28, shadow);
  canvas.fillRoundRect(30, 22, 260, 196, 28, card);

  // ぴょんぴょん跳ねる顔
  float b = fabsf(sinf(t / 350.0f)) * -12;
  int cx = 160, cy = 88 + (int)b;
  canvas.fillEllipse(cx, 134, 30 - (int)(b / 3), 5, shadow);  // 影
  canvas.fillCircle(cx, cy, 44, edge);
  canvas.fillCircle(cx, cy, 41, face);

  bool blink = (t % 3200) < 140;
  if (blink) {
    canvas.fillRect(cx - 24, cy - 6, 14, 3, ink);
    canvas.fillRect(cx + 10, cy - 6, 14, 3, ink);
  } else {
    canvas.fillCircle(cx - 17, cy - 5, 6, ink);
    canvas.fillCircle(cx + 17, cy - 5, 6, ink);
    canvas.fillCircle(cx - 15, cy - 7, 2, card);  // ハイライト
    canvas.fillCircle(cx + 19, cy - 7, 2, card);
  }
  canvas.fillEllipse(cx - 28, cy + 10, 8, 5, cheek);  // ほっぺ
  canvas.fillEllipse(cx + 28, cy + 10, 8, 5, cheek);
  canvas.fillArc(cx, cy + 8, 9, 12, 25, 155, ink);     // 口

  // テキスト
  canvas.setFont(&fonts::FreeSansBold18pt7b);
  canvas.setTextDatum(middle_center);
  canvas.setTextColor(shadow);
  canvas.drawString("Hello World!", cx + 2, 178 + 2);
  canvas.setTextColor(text);
  canvas.drawString("Hello World!", cx, 178);

  canvas.pushSprite(0, 0);
  delay(30);
}

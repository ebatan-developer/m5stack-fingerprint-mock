// FINGER2 診断2: Port A 固定。生コマンドを順に送って応答を表示
#include <M5Unified.h>
#include <driver/gpio.h>

static const int PIN_RX = 1, PIN_TX = 2;
M5Canvas canvas(&M5.Display);
int line;

void say(const String& s, uint16_t c = WHITE) {
  canvas.setTextColor(c, BLACK);
  canvas.drawString(s, 2, 2 + line * 16);
  line++;
  Serial.println(s);
  canvas.pushSprite(0, 0);
}

// コマンド送信: cmd + 任意のパラメータ。チェックサムは自動計算
String sendCmd(const char* name, uint8_t cmd, const uint8_t* par = nullptr, int np = 0) {
  uint8_t buf[16]; int n = 0;
  buf[n++] = 0xEF; buf[n++] = 0x01;
  for (int i = 0; i < 4; i++) buf[n++] = 0xFF;
  buf[n++] = 0x01;
  uint16_t len = 1 + np + 2;
  buf[n++] = len >> 8; buf[n++] = len & 0xFF;
  buf[n++] = cmd;
  for (int i = 0; i < np; i++) buf[n++] = par[i];
  uint16_t sum = 0x01 + (len >> 8) + (len & 0xFF) + cmd;
  for (int i = 0; i < np; i++) sum += par[i];
  buf[n++] = sum >> 8; buf[n++] = sum & 0xFF;

  while (Serial1.available()) Serial1.read();
  Serial1.write(buf, n);
  Serial1.flush();

  String got = ""; int cnt = 0; uint32_t t0 = millis(), last = t0;
  while (millis() - t0 < 1500 && !(cnt > 0 && millis() - last > 150)) {
    while (Serial1.available()) {
      char b[4]; snprintf(b, sizeof b, "%02X ", Serial1.read());
      if (cnt < 12) got += b;
      cnt++; last = millis();
    }
  }
  String m = String(name) + ": " + cnt + "B " + got;
  say(m, cnt > 0 ? GREEN : DARKGREY);
  return got;
}

void setup() {
  auto cfg = M5.config();
  M5.begin(cfg);
  Serial.begin(115200);
  delay(1500);
  canvas.setPsram(true);
  canvas.createSprite(M5.Display.width(), M5.Display.height());
  canvas.setFont(&fonts::Font0);
  canvas.setTextSize(1);
  Serial1.begin(115200, SERIAL_8N1, PIN_RX, PIN_TX);
  gpio_pullup_en((gpio_num_t)PIN_RX);  // 受信線が浮かないように
  Serial.println("\n=== FINGER2 probe2 (Port A rx=1 tx=2) ===");
}

void loop() {
  static int round = 0;
  canvas.fillScreen(BLACK); line = 0;
  say(String("probe2 round ") + round++, YELLOW);

  // 0) まず1秒、何か届いていないか聞く
  uint32_t t0 = millis(); int c = 0;
  while (millis() - t0 < 1000) while (Serial1.available()) { Serial1.read(); c++; }
  say(String("listen 1s: ") + c + "B", c ? GREEN : DARKGREY);

  sendCmd("D5 module status", 0xD5);
  sendCmd("D4 activate", 0xD4);
  delay(800);
  sendCmd("D5 module status", 0xD5);
  sendCmd("1D template num", 0x1D);
  uint8_t on = 1;
  sendCmd("D2 workmode=1", 0xD2, &on, 1);
  sendCmd("1D template num", 0x1D);
  say("--- done (touch sensor & watch) ---", YELLOW);
  delay(3000);
}

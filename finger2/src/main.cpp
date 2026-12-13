// FINGER2 指紋 登録 / 照合 / 全削除 デモ (CoreS3, Port A)
#define M5_MODULE_DEBUG_SERIAL Serial  // ライブラリ内部ログ(通信パケット等)をUSBシリアルへ
#include <M5Unified.h>
#include <M5UnitFingerprint2.hpp>
#include <mbedtls/base64.h>

// 登録時の撮影回数(多いほど精度↑、手間↑)
static const int ENROLL_COUNT = 4;

// ---- 配線 (Port A) ----
static const int PIN_RX = 1;  // CoreS3 の RX
static const int PIN_TX = 2;  // CoreS3 の TX
M5UnitFingerprint2 fp(&Serial1, PIN_TX, PIN_RX);

M5Canvas canvas(&M5.Display);

enum Mood { IDLE, WAIT, HAPPY, SAD };

// ---- ボタン (画面下) ----
struct Btn { int x, y, w, h; const char* label; };
Btn btns[5] = {
  {4,   180, 58, 50, "Add"},
  {66,  180, 58, 50, "Scan"},
  {128, 180, 58, 50, "Dump"},
  {190, 180, 58, 50, "Rest"},
  {252, 180, 58, 50, "Clear"},
};

String msgMain = "Hello";
String msgSub = "";
Mood mood = IDLE;
int enrolledCount = 0;

void render() {
  canvas.fillScreen(BLACK);
  uint16_t c = mood == HAPPY ? GREEN : (mood == SAD ? RED : WHITE);
  canvas.setTextDatum(top_left);
  canvas.setFont(&fonts::FreeSansBold18pt7b);
  canvas.setTextColor(c);
  canvas.drawString(msgMain, 10, 20);
  canvas.setFont(&fonts::FreeSans12pt7b);
  canvas.setTextColor(LIGHTGREY);
  canvas.drawString(msgSub, 10, 70);
  canvas.drawString(String("Saved: ") + enrolledCount, 10, 120);

  canvas.setFont(&fonts::FreeSans9pt7b);
  canvas.setTextDatum(middle_center);
  for (auto& bt : btns) {
    canvas.drawRoundRect(bt.x, bt.y, bt.w, bt.h, 8, WHITE);
    canvas.setTextColor(WHITE);
    canvas.drawString(bt.label, bt.x + bt.w / 2, bt.y + bt.h / 2);
  }
  canvas.pushSprite(0, 0);
}

void show(Mood m, const String& main, const String& sub = "") {
  mood = m; msgMain = main; msgSub = sub;
  Serial.printf("[%lu] UI: %s | %s\n", millis(), main.c_str(), sub.c_str());
  render();
}

void led(fingerprint_led_control_mode_t mode, fingerprint_led_color_t c, uint8_t loop = 0) {
  fp.PS_ControlBLN(mode, c, c, loop);
}

void refreshCount() {
  uint16_t n = 0;
  if (fp.PS_ValidTemplateNum(n) == FINGERPRINT_OK) enrolledCount = n;
}

// 生のバイトでコマンドを「送るだけ」にする(応答はライブラリが内部で読むので、ここでは読まない)
void rawFire(uint8_t cmd, const uint8_t* par = nullptr, int np = 0) {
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
  Serial1.write(buf, n);
  Serial1.flush();
  Serial.printf("[raw] fired cmd=0x%02X\n", cmd);
}

// 内部の指紋モジュールがオフだと通常コマンドは0xFBで拒否される → D4で起こす
void wake() {
  rawFire(0xD4);  // PS_ActivateFingerprintModule(送るだけ)
  delay(500);
  for (int i = 0; i < 3; i++) {
    uint16_t n = 0;
    fingerprint_status_t st = fp.PS_ValidTemplateNum(n);
    Serial.printf("[wake] try %d -> 0x%02X\n", i, st);
    if (st == FINGERPRINT_OK) { enrolledCount = n; return; }
    delay(150);
  }
}

// ---- コールバック (処理中の表示更新) ----
bool onEnroll(uint16_t id, fingerprint_status_t code, uint8_t p1, uint8_t p2, int pkt) {
  Serial.printf("[enroll] id=%u code=0x%02X stage=%u cap=%u pkt=%d\n", id, code, p1, p2, pkt);
  String cap = String(p2) + "/" + ENROLL_COUNT;
  String next = String(p2 + 1) + "/" + ENROLL_COUNT;
  switch (p1) {
    case 0:  show(WAIT, "Place finger", "Touch the sensor"); break;
    case 1:  show(WAIT, "Hold still...", String("Capture ") + cap); break;
    // 読み取り完了の時点で離してもらう(次のパケットは「離れたか」の判定結果)
    case 2:  show(WAIT, "Lift finger!", String("Done ") + cap); break;
    case 3:  show(WAIT, "Place again", String("Capture ") + next); break;
    case 4:  show(WAIT, "Saving...", "Merging"); break;
    case 5:  show(WAIT, "Checking...", ""); break;
    case 6:  show(WAIT, "Saving...", "Storing"); break;
    default: show(WAIT, "Enrolling...", cap); break;
  }
  return true;
}
bool onIdentify(uint8_t lv, fingerprint_status_t code, uint8_t p, uint16_t id, uint16_t score, int pkt) {
  Serial.printf("[identify] lv=%u code=0x%02X p=%u id=%u score=%u pkt=%d\n", lv, code, p, id, score, pkt);
  show(WAIT, "Scanning...", "Touch the sensor");
  return true;
}

// ---- 動作 ----
void doEnroll() {
  refreshCount();
  uint16_t id = enrolledCount;  // 次の空きIDを探す
  fingerprint_status_t st = FINGERPRINT_ALREADY_EXISTS;
  led(FINGERPRINT_LED_ON, FINGERPRINT_LED_COLOR_YELLOW);
  show(WAIT, "Add finger", String("ID ") + id);
  delay(600);
  wake();
  bool retried = false;
  for (int tries = 0; tries < 20 && (st == FINGERPRINT_ALREADY_EXISTS || st == FINGERPRINT_PACKET_TIMEOUT); tries++) {
    st = fp.PS_AutoEnroll(id, ENROLL_COUNT, FINGERPRINT_AUTO_ENROLL_DEFAULT, nullptr, nullptr, onEnroll);
    if (st == FINGERPRINT_ALREADY_EXISTS) id++;
    else if (st == FINGERPRINT_PACKET_TIMEOUT) { if (retried) break; retried = true; wake(); }
  }
  id++;  // 表示用に「次のID」へ(下の id - 1 が保存したID)
  refreshCount();
  Serial.printf("[enroll] result=0x%02X lastId=%u saved=%d\n", st, id - 1, enrolledCount);
  if (st == FINGERPRINT_OK) {
    led(FINGERPRINT_LED_FLASHING, FINGERPRINT_LED_COLOR_GREEN, 3);
    show(HAPPY, "Saved!", String("ID ") + (id - 1));
  } else {
    led(FINGERPRINT_LED_FLASHING, FINGERPRINT_LED_COLOR_RED, 3);
    show(SAD, "Failed", String("code 0x") + String((int)st, HEX));
  }
}

void doVerify() {
  uint16_t matched = 0;
  led(FINGERPRINT_LED_ON, FINGERPRINT_LED_COLOR_BLUE);
  show(WAIT, "Scanning...", "Touch the sensor");
  wake();
  fingerprint_status_t st = fp.PS_AutoIdentify(1, 0xFFFF, FINGERPRINT_AUTO_VERIFY_DEFAULT, matched, onIdentify);
  if (st == FINGERPRINT_PACKET_TIMEOUT) {
    wake();
    st = fp.PS_AutoIdentify(1, 0xFFFF, FINGERPRINT_AUTO_VERIFY_DEFAULT, matched, onIdentify);
  }
  Serial.printf("[identify] result=0x%02X matched=%u\n", st, matched);
  if (st == FINGERPRINT_OK) {
    led(FINGERPRINT_LED_FLASHING, FINGERPRINT_LED_COLOR_GREEN, 3);
    show(HAPPY, "Welcome!", String("Matched ID ") + matched);
  } else {
    led(FINGERPRINT_LED_FLASHING, FINGERPRINT_LED_COLOR_RED, 3);
    show(SAD, st == FINGERPRINT_NOT_FOUND ? "No match" : "Failed", String("code 0x") + String((int)st, HEX));
  }
}

// ---- テンプレート取り出し(データ形式の確認用) ----
static uint8_t tplBuf[4096];

uint32_t fnv1a(const uint8_t* d, uint32_t n) {
  uint32_t h = 2166136261u;
  for (uint32_t i = 0; i < n; i++) { h ^= d[i]; h *= 16777619u; }
  return h;
}

void doDump() {
  show(WAIT, "Dumping...", "See serial log");
  wake();
  int found = 0;
  Serial.println("[dump] ===== BEGIN =====");
  for (uint16_t id = 0; id < 20; id++) {
    fingerprint_status_t st = fp.PS_LoadChar(1, id);  // フラッシュ → バッファ
    if (st != FINGERPRINT_OK) continue;               // 空きIDはスキップ
    uint32_t size = 0;
    memset(tplBuf, 0, sizeof tplBuf);
    st = fp.PS_UploadTemplateAuto(tplBuf, sizeof tplBuf, size);
    if (st != FINGERPRINT_OK) {
      Serial.printf("[dump] id=%u upload failed 0x%02X\n", id, st);
      continue;
    }
    found++;
    int zeros = 0;
    for (uint32_t i = 0; i < size; i++) if (tplBuf[i] == 0) zeros++;
    Serial.printf("[dump] id=%u size=%u bytes, zero-bytes=%d, fnv1a=%08X\n", id, (unsigned)size, zeros, (unsigned)fnv1a(tplBuf, size));
    Serial.print("[dump] head: ");
    for (uint32_t i = 0; i < size && i < 32; i++) Serial.printf("%02X ", tplBuf[i]);
    Serial.println();
    // 全データ(base64)。生体情報なので貼り付け・共有には注意
    static uint8_t b64[6000]; size_t olen = 0;
    mbedtls_base64_encode(b64, sizeof b64, &olen, tplBuf, size);
    Serial.printf("[dump-b64] id=%u ", id);
    Serial.write(b64, olen);
    Serial.println();
  }
  Serial.printf("[dump] ===== END (%d templates) =====\n", found);
  show(found ? HAPPY : SAD, found ? "Dumped" : "Nothing", String(found) + " template(s), see log");
}

// ---- 書き戻しテスト: 取り出し → 削除 → 書き戻し → 一致確認 ----
// 成功したら、画面の Scan で同じ指が通るかを確認する
static uint8_t bakBuf[4096];
uint32_t restoreAskedAt = 0;

void doRestoreTest() {
  if (millis() - restoreAskedAt > 3000) {  // 1回目は確認だけ(途中で失敗すると指紋が消えるため)
    restoreAskedAt = millis();
    show(SAD, "Delete+restore?", "Tap Rest again");
    return;
  }
  restoreAskedAt = 0;
  show(WAIT, "Restore test", "Backing up...");
  wake();

  // 1) 最初に見つかったIDを控える
  int id = -1;
  uint32_t size = 0;
  for (uint16_t i = 0; i < 20 && id < 0; i++) {
    if (fp.PS_LoadChar(1, i) != FINGERPRINT_OK) continue;
    memset(bakBuf, 0, sizeof bakBuf);
    if (fp.PS_UploadTemplateAuto(bakBuf, sizeof bakBuf, size) == FINGERPRINT_OK) id = i;
  }
  if (id < 0) { show(SAD, "No template", "Add a finger first"); return; }
  uint32_t h0 = fnv1a(bakBuf, size);
  Serial.printf("[restore] 1/5 backup id=%d size=%u fnv1a=%08X\n", id, (unsigned)size, (unsigned)h0);

  // 2) 削除して、本当に消えたかを確かめる
  show(WAIT, "Restore test", "Deleting...");
  fingerprint_status_t st = fp.PS_DeletChar(id, 1);
  fingerprint_status_t chk = fp.PS_LoadChar(1, id);  // 消えていれば OK 以外が返る
  Serial.printf("[restore] 2/5 delete=0x%02X, load-after-delete=0x%02X (OK以外なら削除できている)\n", st, chk);
  if (st != FINGERPRINT_OK) { show(SAD, "Delete failed", String("0x") + String((int)st, HEX)); return; }

  // 3) 控えを書き戻す(センサーのバッファへ送って → ID に保存)
  show(WAIT, "Restore test", "Restoring...");
  st = fp.PS_DownloadTemplateAuto(bakBuf, size);
  Serial.printf("[restore] 3/5 download=0x%02X\n", st);
  if (st != FINGERPRINT_OK) { show(SAD, "Download failed", String("0x") + String((int)st, HEX) + " (id " + id + " is gone)"); return; }
  st = fp.PS_StoreChar(1, id);
  Serial.printf("[restore] 4/5 store(id=%d)=0x%02X\n", id, st);
  if (st != FINGERPRINT_OK) { show(SAD, "Store failed", String("0x") + String((int)st, HEX) + " (id " + id + " is gone)"); return; }

  // 4) もう一度取り出して、最初のデータとバイト単位で比べる
  uint32_t size2 = 0;
  memset(tplBuf, 0, sizeof tplBuf);
  fingerprint_status_t l = fp.PS_LoadChar(1, id);
  fingerprint_status_t u = fp.PS_UploadTemplateAuto(tplBuf, sizeof tplBuf, size2);
  bool same = (l == FINGERPRINT_OK && u == FINGERPRINT_OK && size2 == size && memcmp(tplBuf, bakBuf, size) == 0);
  Serial.printf("[restore] 5/5 reload=0x%02X upload=0x%02X size=%u fnv1a=%08X -> %s\n", l, u, (unsigned)size2,
                (unsigned)fnv1a(tplBuf, size2), same ? "IDENTICAL" : "DIFFERENT");

  refreshCount();
  if (same) show(HAPPY, "Restored!", String("ID ") + id + " identical. Tap Scan");
  else show(SAD, "Mismatch", "See serial log");
}

uint32_t clearAskedAt = 0;
void doClear() {
  if (millis() - clearAskedAt > 3000) {  // 1回目は確認だけ
    clearAskedAt = millis();
    show(SAD, "Delete all?", "Tap Clear again");
    return;
  }
  clearAskedAt = 0;
  fingerprint_status_t st = fp.PS_Empty();
  refreshCount();
  Serial.printf("[clear] result=0x%02X saved=%d\n", st, enrolledCount);
  if (st == FINGERPRINT_OK) show(IDLE, "Cleared", "All fingers removed");
  else show(SAD, "Failed", String("code 0x") + String((int)st, HEX));
}

void setup() {
  auto cfg = M5.config();
  M5.begin(cfg);
  Serial.begin(115200);
  delay(1500);  // USBシリアルがつながるのを待つ
  Serial.println("\n=== FINGER2 demo boot (Port A rx=1 tx=2) ===");
  canvas.setPsram(true);
  canvas.createSprite(M5.Display.width(), M5.Display.height());

  show(IDLE, "Connecting...");
  bool ok = fp.begin();
  Serial.printf("[init] fp.begin() = %d\n", ok);
  if (ok) {
    led(FINGERPRINT_LED_BREATHING, FINGERPRINT_LED_COLOR_BLUE);
    rawFire(0xD4);                       // 内部モジュールを起こす
    delay(500);
    Serial.printf("[init] SetWorkMode(on) = 0x%02X\n", fp.PS_SetWorkMode(1));  // 常時動作(自動でオフにならない)
    Serial.printf("[init] SaveConfig(workmode) = 0x%02X\n", fp.PS_SaveConfigurationToFlash(1));
    wake();  // 起こしてから登録数を読む
    Serial.printf("[init] saved templates = %d\n", enrolledCount);
    show(IDLE, "Ready", "Tap a button");
  } else {
    show(SAD, "No FINGER2", "Check Port A");
  }
}

void loop() {
  M5.update();

  auto t = M5.Touch.getDetail();
  if (t.wasPressed()) {
    for (int i = 0; i < 5; i++) {
      auto& b = btns[i];
      if (t.x >= b.x && t.x < b.x + b.w && t.y >= b.y && t.y < b.y + b.h) {
        Serial.printf("[touch] button=%s x=%d y=%d\n", b.label, t.x, t.y);
        if (i == 0) doEnroll();
        if (i == 1) doVerify();
        if (i == 2) doDump();
        if (i == 3) doRestoreTest();
        if (i == 4) doClear();
        led(FINGERPRINT_LED_BREATHING, FINGERPRINT_LED_COLOR_BLUE);
        break;
      }
    }
  }
}

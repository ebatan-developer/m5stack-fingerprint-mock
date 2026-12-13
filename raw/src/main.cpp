// 仕様書(Unit-Fingerprint-Protocol-EN-V1.0)どおりに、ライブラリを使わず生パケットで書いた検証。
// 目的: テンプレートの取り出し(7A)と書き戻し(7B → StoreChar)が成立するかを、送り方を変えて確かめる。
// パケット: EF01 + FFFFFFFF + 識別子(01コマンド/02,08データ/07応答) + 長さ(検査含む) + 中身 + 検査(識別子以降の合計)
#include <M5Unified.h>

static const int PIN_RX = 1, PIN_TX = 2;  // CoreS3 Port A
static const uint32_t TPL_MAX = 8192;   // 実際は4100バイト以上。4096で切ると末尾が欠けて書き戻せなくなる
static uint8_t tplA[TPL_MAX];     // 書き戻しに使う元データ(テンプレートA)
static uint8_t tplB[TPL_MAX];
static uint8_t tmp[TPL_MAX];
static uint32_t sizeB = 0;
static uint32_t sizeA = 0;
static const uint8_t ID_A = 18, ID_B = 17, ID_DST = 19;

void ui(const String& a, const String& b = "") {
  M5.Display.fillScreen(BLACK);
  M5.Display.setTextColor(WHITE);
  M5.Display.setTextSize(2);
  M5.Display.setCursor(8, 60);  M5.Display.println(a);
  M5.Display.setCursor(8, 100); M5.Display.println(b);
  Serial.printf("UI: %s | %s\n", a.c_str(), b.c_str());
}

// ---------- 生パケット ----------
void txPkt(uint8_t id, const uint8_t* p, size_t n) {
  uint8_t b[16 + 512];
  size_t k = 0;
  b[k++] = 0xEF; b[k++] = 0x01;
  for (int i = 0; i < 4; i++) b[k++] = 0xFF;
  b[k++] = id;
  uint16_t len = n + 2;
  b[k++] = len >> 8; b[k++] = len & 0xFF;
  memcpy(b + k, p, n); k += n;
  uint16_t sum = 0;
  for (size_t i = 6; i < k; i++) sum += b[i];
  b[k++] = sum >> 8; b[k++] = sum & 0xFF;
  Serial1.write(b, k);
  Serial1.flush();
}

static bool rb(uint8_t& v, uint32_t deadline) {
  while (millis() < deadline) { if (Serial1.available()) { v = Serial1.read(); return true; } delay(1); }
  return false;
}

// 1パケット受信。中身(検査を除く)を buf に入れる
bool rxPkt(uint8_t& id, uint8_t* buf, size_t cap, size_t& n, uint32_t to = 1500) {
  uint32_t dl = millis() + to;
  uint8_t v, prev = 0;
  for (;;) {  // ヘッダ EF 01 を探す
    if (!rb(v, dl)) return false;
    if (prev == 0xEF && v == 0x01) break;
    prev = v;
  }
  uint8_t a[7];
  for (int i = 0; i < 7; i++) if (!rb(a[i], dl)) return false;  // 住所4 + 識別子1 + 長さ2
  id = a[4];
  uint16_t len = (a[5] << 8) | a[6];
  if (len < 2) return false;
  uint32_t sum = a[4] + a[5] + a[6];
  n = len - 2;
  for (size_t i = 0; i < n; i++) {
    if (!rb(v, dl)) return false;
    if (i < cap) buf[i] = v;
    sum += v;
  }
  uint8_t h, l;
  if (!rb(h, dl) || !rb(l, dl)) return false;
  if (n > cap) return false;
  return (uint16_t)sum == (uint16_t)((h << 8) | l);
}

void flushRx() { while (Serial1.available()) Serial1.read(); }

// コマンドを送って確認コードを返す(0xF9 = 応答なし)。応答の中身は resp に入る
uint8_t cmd(const uint8_t* p, size_t n, uint8_t* resp = nullptr, size_t* rn = nullptr, size_t cap = 0, uint32_t to = 1500) {
  flushRx();
  txPkt(0x01, p, n);
  uint8_t id; uint8_t buf[16]; size_t m = 0;
  uint8_t* dst = resp ? resp : buf;
  size_t dcap = resp ? cap : sizeof buf;
  if (!rxPkt(id, dst, dcap, m, to) || id != 0x07 || m < 1) return 0xF9;
  if (rn) *rn = m;
  return dst[0];
}
uint8_t cmd1(uint8_t c) { return cmd(&c, 1); }

void wake() {
  flushRx();
  uint8_t c = 0xD4; txPkt(0x01, &c, 1);
  uint8_t id; uint8_t b[16]; size_t n;
  rxPkt(id, b, sizeof b, n, 600);
  delay(600);
  for (int i = 0; i < 4; i++) {
    uint8_t q = 0x1D;
    uint8_t r = cmd(&q, 1);
    if (r == 0x00) return;
    delay(300);
  }
}

uint32_t fnv(const uint8_t* d, size_t n) { uint32_t h = 2166136261u; for (size_t i = 0; i < n; i++) { h ^= d[i]; h *= 16777619u; } return h; }
void hex(const char* tag, const uint8_t* d, size_t n) { Serial.printf("%s", tag); for (size_t i = 0; i < n; i++) Serial.printf("%02X ", d[i]); Serial.println(); }

// ---------- 7A: テンプレートの取り出し(仕様 4.7: LoadChar buffer2 → 7A) ----------
uint8_t loadChar(uint8_t buf, uint8_t id) { uint8_t p[4] = {0x07, buf, 0, id}; return cmd(p, 4); }
uint8_t storeChar(uint8_t buf, uint8_t id) { uint8_t p[4] = {0x06, buf, 0, id}; return cmd(p, 4); }
uint8_t delChar(uint8_t id) { uint8_t p[5] = {0x0C, 0, id, 0, 1}; return cmd(p, 5); }

// 今のバッファ(LoadChar済みとは限らない)を 7A で読み出す
uint8_t up7A(uint8_t* out, uint32_t& size) {
  size = 0;
  for (uint32_t off = 0; off < TPL_MAX; ) {
    uint8_t p[5] = {0x7A, (uint8_t)(off >> 8), (uint8_t)off, 0, 100};
    uint8_t r[160]; size_t rn = 0;
    uint8_t c = cmd(p, 5, r, &rn, sizeof r, 3000);
    if (c != 0x00) return c;
    uint16_t sz = (r[1] << 8) | r[2];
    if (sz == 0) break;
    if (rn < 3u + sz) return 0xFA;
    memcpy(out + off, r + 3, sz);
    off += sz; size = off;
  }
  return 0x00;
}

uint8_t readTpl(uint8_t id, uint8_t* out, uint32_t& size) {
  uint8_t c = loadChar(2, id);
  if (c != 0) return c;
  return up7A(out, size);
}

// ---------- 7B: 送り方の変種 ----------
//  V1 ライブラリ流: データをコマンドパケットの中に詰める(長さ=7+N)
//  V2 仕様の字面: コマンドパケット(長さ0007) → データパケット(識別子08) → 応答
//  V3 コマンド(長さ0007) → 応答 → データパケット(識別子08) → 応答
//  V4 コマンド(長さ0007) → データパケット(識別子02)×(N-1バイトずつでなく同一) ... 最後だけ08 (小分け)
uint8_t down7B(int variant, const uint8_t* d, uint32_t size, bool trace) {
  const uint16_t CH = 100;
  for (uint32_t off = 0; off < size; off += CH) {
    uint16_t n = (size - off < CH) ? (size - off) : CH;
    uint8_t head[5] = {0x7B, (uint8_t)(off >> 8), (uint8_t)off, (uint8_t)(n >> 8), (uint8_t)n};
    uint8_t id; uint8_t r[16]; size_t rn = 0;
    flushRx();
    if (variant == 1) {
      uint8_t p[5 + CH];
      memcpy(p, head, 5); memcpy(p + 5, d + off, n);
      txPkt(0x01, p, 5 + n);
      if (!rxPkt(id, r, sizeof r, rn, 2000)) return 0xF9;
      if (trace && off == 0) hex("[7B V1 ack] ", r, rn);
      if (r[0] != 0) return r[0];
    } else if (variant == 2) {
      txPkt(0x01, head, 5);
      txPkt(0x08, d + off, n);
      if (!rxPkt(id, r, sizeof r, rn, 2000)) return 0xF9;
      if (trace && off == 0) hex("[7B V2 ack] ", r, rn);
      if (r[0] != 0) return r[0];
    } else if (variant == 3) {
      txPkt(0x01, head, 5);
      if (!rxPkt(id, r, sizeof r, rn, 2000)) return 0xF9;
      if (trace && off == 0) hex("[7B V3 ack1] ", r, rn);
      if (r[0] != 0) return r[0];
      txPkt(0x08, d + off, n);
      uint8_t id2; uint8_t r2[16]; size_t rn2 = 0;
      bool got = rxPkt(id2, r2, sizeof r2, rn2, 400);
      if (trace && off == 0) { Serial.printf("[7B V3 ack2] got=%d ", got); if (got) hex("", r2, rn2); else Serial.println(); }
      if (got && r2[0] != 0) return r2[0];
    }
    delay(5);
  }
  return 0x00;
}

// ---------- 手動登録(撮影2回 → 合成 → 保存) ----------
bool enrollManual(uint8_t id, const char* label) {
  for (uint8_t b = 1; b <= 2; b++) {
    ui(String(label) + ": place finger", String("capture ") + b + "/2");
    uint32_t t0 = millis(); uint8_t c = 0xF9;
    while (millis() - t0 < 20000) { uint8_t q = 0x29; c = cmd(&q, 1); if (c == 0) break; delay(100); }
    if (c != 0) { Serial.printf("[enroll %s] image b=%u -> 0x%02X\n", label, b, c); return false; }
    uint8_t g[2] = {0x02, b};
    c = cmd(g, 2);
    Serial.printf("[enroll %s] capture %u gen -> 0x%02X\n", label, b, c);
    if (c != 0) return false;
    ui(String(label) + ": lift finger", "");
    t0 = millis();
    while (millis() - t0 < 8000) { if (cmd1(0x01) == 0x02) break; delay(150); }
    delay(500);
  }
  uint8_t c = cmd1(0x05);
  Serial.printf("[enroll %s] regmodel -> 0x%02X\n", label, c);
  if (c != 0) return false;
  delChar(id);
  c = storeChar(1, id);
  Serial.printf("[enroll %s] store id=%u -> 0x%02X\n", label, id, c);
  return c == 0;
}

// 1回の実験: 事前の状態を作る → 7Bで data を送る → (読み戻し) → 保存 → 保存先を読み直して元と同じか
//  pre: 0=何もしない 1=LoadChar(1,B) 2=LoadChar(2,B)   store: 保存に使うバッファ(1/2)
static bool gReadback = false;  // true: 保存の前に7Aで読み戻す(読み戻しが保存に影響するかの確認用)
bool experiment(const char* name, int pre, const uint8_t* data, uint32_t size, uint32_t cut, int storeBuf, const uint8_t* expect, uint32_t expectSize) {
  delChar(ID_DST);
  if (pre == 1) loadChar(1, ID_B);
  if (pre == 2) loadChar(2, ID_B);
  uint8_t d = 0x00;
  if (data) d = down7B(1, data, cut ? cut : size, false);
  uint32_t rsz = 0; memset(tmp, 0, 16);
  uint8_t u = 0xEE;
  uint8_t head[8] = {0};
  if (gReadback) { u = up7A(tmp, rsz); memcpy(head, tmp, 8); }
  uint8_t st = storeChar(storeBuf, ID_DST);
  const char* verdict = "-";
  if (st == 0) {
    uint32_t sz = 0; memset(tmp, 0, 16);
    uint8_t u2 = readTpl(ID_DST, tmp, sz);
    bool same = expect && sz == expectSize && memcmp(tmp, expect, expectSize) == 0;
    verdict = same ? "STORED, IDENTICAL TO EXPECTED" : "STORED, but differs from expected";
    Serial.printf("[%s] reload upload=0x%02X size=%u fnv=%08X\n", name, u2, (unsigned)sz, (unsigned)fnv(tmp, sz));
    delChar(ID_DST);
  }
  Serial.printf("[%s] pre=%d download=0x%02X readback(0x%02X,%u) head=%02X%02X%02X%02X%02X%02X%02X%02X store(buf%d)=0x%02X  %s\n",
                name, pre, d, u, (unsigned)rsz, head[0], head[1], head[2], head[3], head[4], head[5], head[6], head[7], storeBuf, st, verdict);
  return st == 0;
}

// サーバー往復の再現:
//  A を登録 → 7Aで取り出してRAMに保持(=サーバーに預けた想定) → センサーからAを削除 →
//  RAMのバイト列を7Bで書き戻して別IDに保存 → 同じ指で照合して、復元した指紋が一致するか見る
void runAll() {
  ui("Wake...");
  wake();
  delChar(ID_B); delChar(ID_DST);

  if (loadChar(2, ID_A) != 0) { if (!enrollManual(ID_A, "A")) { ui("Enroll A failed", "see serial"); return; } }

  ui("Uploading A...");
  uint8_t c = readTpl(ID_A, tplA, sizeA);
  Serial.printf("[1] upload A(7A) -> 0x%02X size=%u fnv=%08X\n", c, (unsigned)sizeA, (unsigned)fnv(tplA, sizeA));
  if (c != 0 || sizeA == 0) { ui("Upload failed"); return; }

  c = delChar(ID_A);
  uint8_t chk = loadChar(2, ID_A);
  Serial.printf("[2] delete A -> 0x%02X ; load A afterwards -> 0x%02X (0以外なら消えている)\n", c, chk);

  ui("Restoring...");
  uint8_t d = down7B(1, tplA, sizeA, false);
  uint8_t st = storeChar(1, ID_DST);
  Serial.printf("[3] restore: download(7B)=0x%02X store(id=%u)=0x%02X\n", d, ID_DST, st);
  if (st != 0) { ui("Restore failed", "see serial"); return; }

  uint32_t sz = 0; memset(tmp, 0, 16);
  uint8_t u = readTpl(ID_DST, tmp, sz);
  bool same = (sz == sizeA) && memcmp(tmp, tplA, sizeA) == 0;
  Serial.printf("[4] reload id=%u upload=0x%02X size=%u -> %s\n", ID_DST, u, (unsigned)sz, same ? "IDENTICAL" : "DIFFERENT");

  // 照合: センサーには復元した ID 19 だけが残っている。登録に使った指を置く
  ui("Place the SAME finger", "to match restored ID 19");
  uint32_t t0 = millis(); uint8_t g = 0xF9;
  while (millis() - t0 < 20000) { g = cmd1(0x01); if (g == 0) break; delay(100); }
  uint8_t gc[2] = {0x02, 1};
  uint8_t gen = (g == 0) ? cmd(gc, 2) : 0xF9;
  Serial.printf("[5] capture image=0x%02X gen=0x%02X\n", g, gen);
  if (g == 0 && gen == 0) {
    uint8_t sp[6] = {0x04, 1, 0, 0, 0, 100};
    uint8_t r[16]; size_t rn = 0;
    uint8_t sc = cmd(sp, 6, r, &rn, sizeof r, 3000);
    uint16_t page = (rn >= 5) ? ((r[1] << 8) | r[2]) : 0xFFFF;
    uint16_t score = (rn >= 5) ? ((r[3] << 8) | r[4]) : 0;
    Serial.printf("[6] search -> 0x%02X page=%u score=%u  %s\n", sc, page, score,
                  (sc == 0 && page == ID_DST) ? "MATCHED THE RESTORED TEMPLATE!" : "no match");
    ui(sc == 0 ? "Matched!" : "No match", String("page ") + page + " score " + score);
  }
  delChar(ID_DST);
  Serial.println("[done] (ID 18 の元データは削除済み。復元したID 19も削除した)");
}

void setup() {
  auto cfg = M5.config();
  M5.begin(cfg);
  Serial.begin(115200);
  delay(500);
  Serial.println("=== raw packet test (no library) ===");
  Serial1.setRxBufferSize(2048);
  Serial1.begin(115200, SERIAL_8N1, PIN_RX, PIN_TX);
  ui("Tap screen to start", "raw packets");
}

void loop() {
  M5.update();
  if (M5.Touch.getCount() && M5.Touch.getDetail().wasPressed()) { runAll(); }
  delay(20);
}

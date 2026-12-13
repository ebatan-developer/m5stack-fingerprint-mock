# m5stack-fingerprint-mock

M5Stack CoreS3 + Unit Fingerprint2 (FINGER2) の検証用プロジェクト集。
ゴール: 指紋情報をサーバーで管理できるか確認する。

| フォルダ | 内容 |
|---|---|
| `hello/` | CoreS3 に Hello World を出すだけ(開発環境の確認) |
| `probe/` | FINGER2 に生のバイト列を送って、返ってきたバイトを表示する診断 |
| `finger2/` | 指紋の登録(Add) / 照合(Scan) / テンプレート取り出し(Dump) / 書き戻しテスト(Rest) / 全削除(Clear) |

## 使い方

```bash
cd finger2
pio run -t upload -t monitor   # 書き込み + シリアルログ表示
```

- 書き込み中はシリアルポートを掴むので、動いている `pio device monitor` は先に Ctrl+C で止める。
- 初回は PlatformIO(`pipx install platformio`)と、`dialout` グループへの追加が必要。

## 配線

CoreS3 の **Port A**(Grove)に接続する。UART 115200bps、CoreS3 側は RX=G1 / TX=G2。

## 分かったこと(ハマりどころ)

1. **FINGER2 の内部指紋モジュールは、一定時間でオフになる。**
   オフの間は `0xD0〜0xD7` 以外のコマンドを `0xFB` で拒否する。
   操作の前に `0xD4`(PS_ActivateFingerprintModule)で起こす。常時動作は `0xD2`(1)で設定し、`PS_SaveConfigurationToFlash(1)` で保存。
2. **ライブラリ(M5Unit-Fingerprint2)の `begin()` は通信を確認しない。** シリアルを開くだけ。
3. **公式 README の例は実装とずれている。**
   - コンストラクタ: 実装は `(serial, txPin, rxPin, address)`。
   - `PS_AutoIdentify` のセキュリティレベルは `0` か `1` のみ(README の `3` は `0xFD` で即エラー)。
4. 生のバイト送信と、ライブラリの内部読み取りは競合する。生コマンドは「送るだけ」にして、応答はライブラリに読ませる(`rawFire`)。
5. 登録(`PS_AutoEnroll`)は、撮影のたびに「指を離す」判定がある。読み取り完了(stage 2)の時点で「離して」と案内しないとタイムアウト(`0x26`)する。
6. ポートの再接続で `/dev/ttyACM0` が `/dev/ttyACM1` に変わることがある。`pio` は自動検出する。

## テンプレート(Dump)の解析結果

- サイズ: **4000 バイト**(base64 で約 5.3 KB)。
- 先頭 16 バイトはヘッダと見られる。最初の 8 バイトは固定(`46 71 05 0B CC 2B 06 07`)。
- 残りはほぼランダム(エントロピー 7.95 ビット/バイト)で、中身は解釈できない。
  位置 540〜1000 付近に、`00 01 02 ...` と増える約 450 バイトの埋め草のような領域がある。
- → サーバーには**不透明なブロブ**として保存する。サーバー側での照合はできない。

## 注意: 指紋テンプレートは生体情報

- `dumpwork/`、`*.b64` などは `.gitignore` 済み。**絶対にコミットしない・公開しない。**
- サーバーに送るときは TLS、保存するときは暗号化とアクセス制限が前提。

## 未検証

- 書き戻し(`PS_DownloadTemplateAuto` → `PS_StoreChar`)で、取り出したテンプレートを復元できるか。
  → `finger2` の **Rest** ボタンで確認できる(取り出し → 削除 → 書き戻し → バイト単位で一致確認)。成功後に **Scan** で同じ指が通るかも確かめる。実機での結果は未確認。
- 別のセンサーに書き戻して照合できるか。
- ID ごとにサイズが常に 4000 バイトか。

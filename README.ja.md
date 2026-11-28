# Footfall

統合版の単調な足音を、足元の素材に合わせて何層にも重ねた音に置き換えるLeviLaminaクライアントMODです。木の床は中が空洞のように響き、砂利は走るとザクザク鳴り、金属はチェーンのように響き、防具は一歩ごとにガチャつきます。忍び足は静かに、ジャンプの着地は重く鳴ります。四足のMOBには後ろ足の足音が加わり、クモは細かく足音を刻みます。

**対応環境** · Windows x64 · Minecraft 統合版 **1.26.60.5** · LeviLamina **26.60.9**

MODを入れたクライアントだけで動き、どのサーバーでも使えます。実際に録音した足音（すべてCC0）を入れたリソースパック `FootfallSounds` を同梱していて、Footfallが自動で有効にします。パックが無いときや `recordedSounds` を `false` にしたときは、ゲームの足音を加工して重ねる方式で鳴らします。

## 鳴る音

| 状況 | 重なる音 |
| --- | --- |
| 判別できる素材の上を歩くプレイヤー | バニラの足音の代わりに、素材ごとの足音を鳴らす。左右の足を交互に、ピッチと音量を少しずつ揺らして鳴らす |
| 忍び足・歩き・ダッシュ・着地 | 歩き方に合わせて音量とピッチが変わる。ダッシュではかかとからつま先へ擦る音、着地では重い衝撃音が加わる |
| 素材ごとの味付け | 木の空洞音、走ったときの砂利や雪のザクザク音、金属のチェーン音、ガラスの澄んだ音、葉のこすれる音 |
| 防具 | 胴・脚・足に着けているうち一番重い防具の音（革・チェーン・金・鉄・ダイヤ・ネザライト） |
| 濡れているとき | プレイヤーが水の中や雨の中を歩くと小さな水音 |
| MOB | MOB本来の足音に、控えめな素材の音を重ねる。四足のMOBは少し遅れて後ろ足の音、クモは小さな足音を2回追加 |

判別できないブロック、スライムブロック、ハチミツブロック、アドオンのブロックはバニラの足音のままです。近くのアクターと足音を結びつけられない場合も、バニラの音を鳴らします。

## 手動インストール

1. ゲームを閉じ、上記のバージョンで動いているLeviLauncherのインスタンスを選びます。
2. `Footfall-client-windows-x64.zip` をインスタンスの `mods` フォルダーに展開します。DLLが `mods/Footfall/Footfall.dll` に、音声パックが `mods/Footfall/resource_packs/FootfallSounds/` に置かれていれば成功です。
3. インスタンスを起動し、いろいろなブロックの上を歩いてみてください。

## 設定

初回起動時に `mods/Footfall/config/config.json` が作られます。ファイルを保存すると2秒ほどで読み込み直すので、遊びながら調整できます。

| キー | 既定値 | 内容 |
| --- | --- | --- |
| `enabled` | `true` | `false` にするとすべてバニラの足音に戻る |
| `recordedSounds` | `true` | 同梱の録音を使う。`false` にするとバニラの音を加工する方式になる |
| `masterVolume` | `1.0` | すべての音にかける倍率（0〜4） |
| `players` / `mobs` | `true` | プレイヤーとMOBに適用する |
| `armorLayer` / `wetLayer` | `true` | 防具の音と水音 |
| `mobSurfaceLayer` | `true` | MOBの足音に重ねる素材の音 |
| `quadrupeds` | `true` | 四足の後ろ足の音とクモの足音 |
| `sneakVolume` / `sprintVolume` / `landVolume` | `0.45` / `1.3` / `1.6` | 歩きを基準にした、忍び足・ダッシュ・着地の音量 |
| `surfaceVolume` | すべて `1.0` | 素材ごとの音量。`0` で無音 |
| `blockOverrides` | — | ブロックIDごとに素材を指定する。例: `"minecraft:target": "wood"`。`"vanilla"` を指定するとそのブロックはバニラの音のまま |

素材: `grass`、`dirt`、`gravel`、`sand`、`snow`、`stone`、`wood`、`metal`、`glass`、`wool`、`leaves`、`mud`

## ビルド

Xmake 3.1.2、LLVM Clang、Visual Studio（「C++によるデスクトップ開発」ワークロード）を使います。

```powershell
xmake f -p windows -a x64 -m release -y
xmake -y
xmake build acoustics_tests
xmake run acoustics_tests
./scripts/package.ps1
```

インストール用ZIPとSHA-256チェックサムは `dist/` に出力されます。

Javaエディション向けのSollace氏のMOD「Presence Footsteps」に影響を受けています。FootfallはPresence Footstepsとは別に一から作ったもので、コードや音声素材は一切使っていません。[Presence Footsteps](https://github.com/Sollace/Presence-Footsteps)

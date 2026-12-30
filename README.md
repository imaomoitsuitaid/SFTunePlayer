# SF Tune Player

微分音に対応した SoundFont プレイヤー（VST3 / AU / Standalone）。JUCE 8 で作っています。

## 機能

| 機能 | 内容 |
|---|---|
| **SF2** | プリセット・インストゥルメント・サンプルの階層、グローバルゾーン、キー/ベロシティレンジ、ループ（連続・リリースまでのループ）、ルートキー、coarse/fine tune、scaleTuning、減衰量、パン、ボリュームエンベロープ、exclusive class、24bit（sm24）。MIDI のバンク/プログラムチェンジに対応 |
| **SFZ** | `<control> <global> <master> <group> <region>`、`#define` / `#include`、`default_path`、音名表記（`c#4` など）。主なオペコード：`sample lokey hikey key pitch_keycenter lovel hivel tune transpose pitch_keytrack volume amplitude pan offset end loop_mode loop_start loop_end ampeg_* trigger=release group off_by`。WAV / AIFF / FLAC / Ogg を読み込み、WAV に埋め込まれたループ点も使います |
| **ADSR** | Attack / Decay / Sustain / Release のつまみ。「Use envelope from file」をオンにすると SF2/SFZ ファイルに書かれたエンベロープを使います。「Lock」をオンにしている間は、SINGLE / LAYER PRESETS を切り替えても ADSR は変わりません（つまみは動かせます） |
| **微分音** | **.scl**（Scala：セント値・比率の両方）、**.kbm**（キーボードマッピング）、**.tun**（AnaMark：`[Tuning]` と `[Exact Tuning]`）。全 128 キーそれぞれに任意の周波数を割り当てられます |
| **チューニングの一覧とロック** | 一度読み込んだチューニングファイルは、右上の一覧に残ります（全プロジェクト共通。コピーを保存するので、元のファイルを移動・削除しても使えます）。「Load...」では複数のファイルをまとめて選べます。一覧から外すときは、一覧のいちばん下の「Remove from this list」。「Lock tuning (all players)」をオンにすると、同じプロジェクトの SF Tune Player 全部が同じチューニングになり、どれか 1 つで変えると全部が変わります。オンの間は、プリセットを切り替えてもチューニングは変わりません。オフにすると、そのプレイヤーだけ外れます |
| **ライブラリブラウザ** | 「Choose Folder...」でフォルダを選ぶと（一度選べばずっと記憶し、新しく挿した時も、どのプロジェクトでも最初から開きます）、サブフォルダまで含めた SF2 / SFZ を一覧表示します。クリックするか、↑↓キーで選ぶだけで読み込みます（読み込みは裏で行うので、キーを押しっぱなしにしても固まりません）。検索欄で、ファイル名と、フォルダ内のすべての SF2 に入っている音色名をまとめて検索（スペース区切りで複数語。「msgs flute」のようにファイル名と音色名の組み合わせも可）、「< Prev / Next >」で前後のファイルへ移動、下の PRESETS で SF2 内のプリセットを選択。フォルダやファイルはウィンドウにドラッグ＆ドロップでも開けます |
| **元に戻す** | Ctrl+Z（または「Undo」）で直前の操作を取り消し、Ctrl+Y / Ctrl+Shift+Z（「Redo」）でやり直します。音色の選択、つまみ、レイヤー、プリセットの保存・上書き・削除、★、RND、音律の変更が対象で、100 回前まで戻れます |
| **音を止める** | DAW の再生を止めると、鳴っている音はすべて止まります（サスティンペダルで伸びている音も）。万一音が残ったら、左上の「Stop sound」ですぐに全部消せます |
| **試し聴き** | 一覧・PRESETS・SINGLE PRESETS・LAYER PRESETS を押すたびに、読み込み後に C4 を短く鳴らします（「Preview sound on click」でオン／オフ） |
| **ランダム** | 一覧の下の「Random」は、フォルダ内のすべてのファイルのすべての音色から 1 つをランダムに選びます。ファイル名の右の「RND」を押すと、そのファイルを Random から除外できます（もう一度押すと戻ります。設定はすべてのプロジェクトで共通）。検索や「Favorites only」で絞っていれば、その中から選びます。PRESETS の「Random」は、今のファイルの中だけで選びます |
| **お気に入り** | 一覧の右端の ☆ をクリックで ★。「Favorites only」で ★ の音色だけ表示。SF2 の中の音色（PRESETS）にも同じ ☆ と「Favorites only」があり、ファイルごとに ★ を付けられます。お気に入りはすべてのプロジェクトで共通です |
| **レイヤー** | 「+ Add layer」で最大 4 つの音を重ねて同時に鳴らします。レイヤーをクリックで選ぶと、ライブラリ・PRESETS・Random・音量（Gain）・オクターブ・Bend Range がそのレイヤーに効きます。M でミュート、× で削除。チューニング、ADSR、Max Voices、ポルタメントは全レイヤー共通です |
| **プリセット** | **SINGLE PRESETS** は選んでいる音 1 つだけ、**LAYER PRESETS** は重ねた全体を保存します（緑の 1 枚のカードが SINGLE、紫の重なったカードが LAYER）。「+ save sound」「+ save layers」で保存（数の制限はありません。8 個を超えるとページが分かれ、「< >」かマウスホイールでめくれます）、タップで呼び出し。右クリックで、フォルダへの移動・名前変更・上書き・削除。「+ Folder」でフォルダを作り、タブで切り替えます（新しいプリセットは表示中のフォルダに入ります。タブの右クリックで名前変更・削除。フォルダを消しても中のプリセットは「All」に残ります）。「Organize...」を押すと整理画面が開き、フォルダが一覧で並びます。ワンタップで保存したプリセットを、フォルダへドラッグ＆ドロップするだけで仕分けられます（「+ New folder」に落とすと新しいフォルダを作って入れます。タブへ直接ドロップもできます）。右上の ☆ でお気に入りにして「Favorites only」で絞り込み、「Search presets」で全フォルダから名前で検索できます。LAYER PRESETS にはチューニング（音律、Base Key、Base Hz）を保存しないので、呼び出しても今のチューニングのままです。レイヤーが 2 つ以上ある時に SINGLE を呼び出すと、選んでいるレイヤーだけがその音に変わります。すべてのプロジェクトで共通です |
| **ポルタメント** | Glide（0〜5 秒）、Glide when（Legato：前の鍵盤を押したままのときだけ / Always：毎回）、Curve（Smooth / Linear / Exponential）、Time per octave。微分音のチューニングでも、到達する音程は音律どおりです |
| **アルペジエーター** | 「On」にすると、押さえた和音を 1 音ずつ順番に鳴らします。Pattern（Up / Down / Up + Down / Down + Up / As played：押した順 / Random）、Rate（1/1〜1/64、付点・3 連符あり）、Octaves（1〜4）、Note length（5〜200 %：100 % で次の音までぴったり、小さくすると短く切れ、大きくすると次の音に重なる）。DAW の再生中は拍に合い、停止中は最初に押した時から DAW のテンポで進みます。Max Voices を 1、Glide を上げて Note length を 100 % より大きくすると、音と音の間が滑ります。アルペジエーターの設定もプリセットに保存されます。「Lock」をオンにしている間は、プリセットを切り替えても変わりません（v1.9.0 より前に作ったプリセットには設定が入っていないので、ロックしなくても変わりません） |
| **オクターブ** | 右上の「Octave」ボタン（-2〜+2）で、弾いた音をオクターブ単位で上下します。微分音のチューニングでもちょうど 2 倍・半分の周波数になります。音程のない音（ドラムなど、キーに追従しない音）は変わりません。「Lock octave」をオンにしている間は、プリセットを切り替えてもオクターブは変わりません（レイヤーごとに今の値のまま。プリセットで増えたレイヤーには、選んでいるレイヤーの値が入ります） |
| **基準ピッチ・トランスポーズ・デチューン** | 「A4 (Hz)」で基準の A = 440 Hz を動かします。真ん中が 440 Hz、左いっぱいで -50 セント（427.5 Hz）、右いっぱいで +50 セント（452.9 Hz）です（ダブルクリックで 440 に戻る）。「Lock A4 (all players)」をオンにすると、同じプロジェクトに挿してある SF Tune Player 全部の A4 が揃い、どれか 1 つを動かすと全部が動きます。オフにすると、そのプレイヤーだけ外れます。「Transpose」は半音単位（-12〜+12）、「Detune」はセント単位（-100〜+100、1 セント刻み）で、プレイヤーごとに別々です。Transpose は次に弾く音から効き、ドラムなど音程のない音は変わりません。どれもプロジェクトに保存され、プリセットには入りません（プリセットを切り替えても変わりません） |
| **同時発音数** | Max Voices（1〜32）。「Lock voices」をオンにしている間は、プリセットを切り替えても変わりません。1 にするとモノになり、鍵盤を重ねて弾くと音を切らずに次の音へ滑ります。後から押した鍵盤を離すと、まだ押している鍵盤の音へ戻ります |
| その他 | ピッチベンド（幅 0〜48 半音）、サスティンペダル、CC7/CC11、最大 96 ボイス、4 点 Hermite 補間。読み込んだファイルのパスは DAW のプロジェクトに保存されます |

### チューニングの扱い
- **.scl**：スケールの 0 度を「Scale Base Key」のキーに置き、そのキーを「Base Freq」の周波数で鳴らします（初期値は C4 = 261.626 Hz）。
- **.scl と同じ名前の .kbm** が同じフォルダにあれば自動で読み込みます。あとから .kbm を単独で読み込むこともできます。.kbm を使っている間は、基準キーと基準周波数は .kbm の設定が優先されます。
- **.tun** は各キーの絶対的な音高をそのまま使います。
- どのサンプルを鳴らすかは MIDI のキー番号で決まり、音高はチューニング表から計算します。そのため、どんな音律でも各キーにいちばん近いサンプルが使われます。ドラムのように `scaleTuning=0` / `pitch_keytrack=0` が指定された音は、チューニングを変えても音高が変わりません。
- 「12-TET」ボタンで平均律に戻ります。

## ビルド方法

必要なもの：CMake 3.22 以上と C++17 コンパイラ（Windows は Visual Studio 2022、macOS は Xcode）。JUCE は初回の configure で自動的にダウンロードされます。

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

できあがるファイル：
- `build/SFTunePlayer_artefacts/Release/VST3/SF Tune Player.vst3`
- `build/SFTunePlayer_artefacts/Release/Standalone/`（単体アプリ。動作確認用）
- macOS の場合は `AU/SF Tune Player.component` も作られます

VST3 のインストール先：
- Windows：`C:\Program Files\Common Files\VST3\`
- macOS：`~/Library/Audio/Plug-Ins/VST3/`（AU は `~/Library/Audio/Plug-Ins/Components/`）
- Linux：`~/.vst3/`

Linux では先に依存パッケージを入れてください：
`sudo apt install libasound2-dev libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libfreetype-dev libfontconfig1-dev libcurl4-openssl-dev`

JUCE がすでに手元にある場合は `-DJUCE_DIR=/path/to/JUCE` を指定すると、ダウンロードせずにそれを使います。

## Windows インストーラーの配布とアップデート

GitHub にリポジトリを作ると、Windows 用のインストーラー（`SFTunePlayer-Setup.exe`）が自動でビルドされ、配布と更新までできるようになります。

### 最初の 1 回だけ
1. GitHub で **公開（Public）リポジトリ** を作ります（例：`SFTunePlayer`）。非公開にするとアップデートの確認が動きません。
2. このフォルダをそのリポジトリに push します。
   ```bat
   git init
   git add -A
   git commit -m "first"
   git branch -M main
   git remote add origin https://github.com/<ユーザー名>/SFTunePlayer.git
   git push -u origin main
   ```
3. push すると、`VERSION` ファイルに書かれたバージョン（1.0.0）が自動で公開されます。

10〜15 分ほどで、次のリンクからインストーラーをダウンロードできるようになります（このリンクはずっと変わりません）。

`https://github.com/<ユーザー名>/SFTunePlayer/releases/latest/download/SFTunePlayer-Setup.exe`

インストーラーは VST3 を `C:\Program Files\Common Files\VST3\` に、単体アプリを `Program Files` に入れます。

### 修正版を出すとき
コードを直したら、`VERSION` ファイルの番号を上げて main に push するだけです（`release.bat 1.0.1` を実行しても同じことができます）。
GitHub がインストーラーをビルドし直して、最新の Release として公開します。番号を上げずに push した場合は、ビルドだけして公開はしません。

### ユーザー側での更新
- プラグインを開くと、右上で新しいバージョンがあるかを自動で確認します（DAW を起動してから 1 回だけ）。
- 新しいバージョンがあれば **「Update now」** ボタンが表示されます。押すと、プラグインの中身だけをダウンロードして、その場で入れ替えます。**DAW を閉じる必要はありません。** 再生中でも、画面を開いたままでも大丈夫です（v1.14.0 以降）。
- v1.13.0 以前からの更新、単体アプリの更新、下の「外側」が変わる更新では、インストーラーが起動します。この場合は、インストールが終わったら DAW を起動し直してください。

### DAW を閉じずに更新できるしくみ
DAW が読み込む `.vst3` は薄い「外側」（`HotReload/Shell.cpp`）だけで、音と画面は隣の `core-<バージョン>.dll` に入っています。更新では新しい core を `%LOCALAPPDATA%\SF Tune Player\cores` に置き、設定を引き継いで入れ替えます。
- パラメーターは **最後に追加** し、ID と順番は変えないでください。オートメーションが合わなくなります。
- `HotReload/Shell.cpp` を変えた更新を届けるときだけ、`HotReload/HotReload.h` の `HOTRELOAD_ABI` を 1 つ上げます。その更新はインストーラーになります。
- ほかの JUCE プラグインでも使えます。`HotReload` フォルダーを入れ、CMake で `hot_reload_bundle (<ターゲット> "<製品名>" <バージョン>)` を呼び、`HotReloadCore.cpp` をプラグインに加えます。

### 注意
- インストーラーにはコード署名をしていないため、最初に「Windows によって PC が保護されました」という警告が出ます。「詳細情報」→「実行」で進めてください。警告を出さないようにするには、有料のコード署名証明書が必要です。
- 公開しなかったビルドも、Actions のページからダウンロードできます。

## テスト

```bash
python3 Tests/make_assets.py Tests/assets
cmake -B build-test -DSFTP_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build-test --target EngineTest
./build-test/EngineTest_artefacts/Release/EngineTest Tests/assets
```

テストでは実際に音を書き出し、その周波数を測ります。確認している内容は次のとおりです。
- SF2 と SFZ で鳴らした音の高さ
- 19 平均律の .scl と、基準キー・基準周波数を変えたとき
- 純正律の .scl に白鍵だけを割り当てる .kbm を組み合わせたとき（割り当てのないキーが鳴らないことも確認）
- .tun（`[Exact Tuning]` が優先されること）
- ADSR のサスティンレベルとリリース、ループ、ファイル側のエンベロープ

`HotReloadTest` は、鳴らしながら中身を入れ替えても音が途切れず設定が同じことを確かめます。GitHub では Windows でも実行し、main 以外のブランチでは本物の REAPER でも確かめます（`Tests/reaper`）。

`HostTest` は、ビルドした .vst3 を DAW と同じ方法で読み込み、状態を復元して音を鳴らすテストです。

## 未対応のもの
SF2 のモジュレーター・フィルター・LFO・モジュレーションエンベロープ・リバーブ／コーラスのセンド、SFZ のフィルター・LFO・`<curve>`・`*sine` などの内蔵ジェネレーター、.tun の `[Functional Tuning]`、MTS-ESP。

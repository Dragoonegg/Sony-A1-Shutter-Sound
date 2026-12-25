# HUD 菜单与多候选实现

本文记录 ILCE-1 4.00 卡端插件的卡上音效槽位、底部 HUD 菜单、候选切换事务、日志协议与最终构建。使用步骤见 [User-Guide.md](./User-Guide.md)，声音接口见 [A1-Sound-API.md](./A1-Sound-API.md)。

## 1. 文件布局与默认候选

- 卡根目录：`A1PLUGIN.SO`、`A1PLUGIN.SHA`、`SHUTTER_SFX/`。
- 槽位 1～4：`SHUTTER_SFX/SHUTTER_1.WAV` … `SHUTTER_4.WAV`；槽 1 缺失时回退读取旧 `SHUTTER.WAV`。
- 每个 WAV 规格：24 kHz、单声道、16-bit PCM、1～49,600 帧、文件 ≤ 128 KiB。
- 候选 0 为原厂（无需文件）；有效 WAV 槽位按槽号升序组成候选环。
- READY 前一次性读取并编码最多 4 个槽位到静态 RAM（`m35_slots`）；拍摄路径与菜单切换过程不访问存储卡。
- 启动默认候选：第一个有效自定义槽位；若全部无效则为原厂。
- 缺失/格式错误的槽位跳过并记录 `SLOT_ERR`；没有 WAV 时仍可运行（仅原厂候选）。

## 2. 菜单状态机与按键

实现：[m35_menu.c](../src/m35_menu.c)、[m35_hud.c](../src/m35_hud.c)。

- **菜单键**：在 C1～C4 中按顺序取第一个分配属性为 `0x506`（未设置）的键；通过 `InfraInput::GetPhyKeyStatusCache` 只读采样键码（`C1=0x0066`、`C2=0x70e7`、`C3=0x70ec`、`C4=0x01f8`）。没有可用键时记录 `KEY_ERR`，声音默认候选仍工作。
- **短按判定**：10 ms 轮询；释放沿触发一次；150 ms 去抖；按住超过 1.5 秒视为长按并忽略（没有长按开关功能）。
- **状态机**：
  - 关闭状态短按 → 打开 HUD，显示当前候选，重置 3 秒计时，**不切换声音**。
  - 打开状态短按 → 切到下一个有效候选（`原厂 → 有效槽 1..4 → 原厂`），立即应用并重置 3 秒计时。
  - 3 秒无操作 → 隐藏 HUD，候选保持不变。
  - 非空闲/离开取景（快门 S1/S2、回放、录像、USB、屏幕放大、对焦放大、显示路由变化等）→ 立即隐藏并取消当前按键状态。

## 3. HUD 实现

实现：[m35_hud_draw.c](../src/m35_hud_draw.c)（纯布局）+ [m35_hud.c](../src/m35_hud.c)（设备适配）。

- 复用 Sony-A1-Plugin（V1.69）在 ILCE-1 4.00 上验证过的 AAA 私有 Sprite HUD 方案：在 `appFw.so + 0x50a02d0` 的 `.got.plt` 挂 `drawFramebuffer` 钩子；使用 libObj 的 WidgetSystem/Sprite API 在底部安全区绘制。
- 绑定/安装前校验 17 个 libObj 指纹与 4 个 appFw 属性 getter 指纹；不匹配时记录 `HUD_ERR` 并禁用菜单，声音功能不受影响。
- 使用无锁原子请求（`hud_req`：seq、want_show、显示序号、有效总数、teardown）；`drawFramebuffer` 钩子不获取观察线程锁。
- 安全区与矩形限制：横屏 `[190,450)×[374,428)`、竖屏 `[110,370)×[510,564)`，单 Sprite 最多 64 个矩形；实际横幅最多 35 个矩形。
- 显示内容：标题 `SND`；候选 0 显示 `STOCK`，自定义候选显示 `k/N`（第 k 个有效自定义 / 有效总数 N）。只使用 ASCII 笔画字，不依赖中文点阵字体。
- 3 秒自动隐藏有两层保障：观察线程状态机超时发送隐藏请求；UI 线程钩子在新显示序号渲染时记录 3 秒截止时间并自行隐藏（即使观察线程延迟也不会残留 UI）。新的显示请求（新序号）会重新开始 3 秒计时。
- 暂停或卸载时隐藏并拆卸 Sprite、恢复 GOT；恢复后重新安装并重新选择未设置的自定义键。

### 3.1 焦距 HUD

- 最终版在轮询主循环中每 50 ms 在内存中只读采样 appFw `model_data` 的 11 个 int32 槽位（[m35_diag.c](../src/m35_diag.c)、[m35_diag.h](../src/m35_diag.h)）；HUD 仅使用第 0 项 `zoom_focal_length_current`（RVA `0x728df30`）。
- 不写额外诊断日志行（不产生 `A1SND/5 Z ...`），2 KiB RAM 日志全部留给常规记录。
- 未打开菜单时在屏幕右下角边缘显示白色小号数字，内容为 `zoom_focal_length_current / 10`：`350 → 35`、`1500 → 150`；非整十保留一位小数（`355 → 35.5`）。无背景、无边框、只显示数字。
- 字号为 10×16 笔画字，右/下边距 6 px；数值超过 99999 显示 `9999.9`，负数按 0 处理；不显示 35mm 等效字段。
- 菜单打开时由菜单 HUD 接管，菜单隐藏后恢复焦距数字；暂停/卸载时随 HUD 释放，恢复后重新显示。
- 只读采样，不修改相机状态；采样字段与 RVA 全部位于 appFw `.bss`，只在内存中读取。

## 4. 候选应用与音频事务

实现：[m35_audio.c](../src/m35_audio.c)、[m35_audio.h](../src/m35_audio.h)。

- **自定义候选**：在 staging CP 缓冲中上传该槽位预编码的 format-0 载荷（另上传 64 B 全零静音缓冲），并注册 8 个快门 kind：
  - kind 1（机械 KA，开帘）、kind 3（电子 KASHA）、kind 7/8/9/11/12（连拍）：整段载荷（`continuous=0`、`loop=0`、`first_length=0`）；连拍 kind 每帧重新从头触发，松开快门后最后一次触发继续播完整段 WAV（30 fps 走 kind 9）。
  - kind 2（机械 SHA，关帘）：64 B 全零静音（仅 kind 1 发声，避免慢门/机械快门出现第二次自定义音）。
- **原厂候选**：从相机 `/usr/share/avsystemsound/` 读取 8 个原厂文件，拼接进**单个 27,520 B CP 缓冲**（文件本身均为 32 B 倍数），按原厂 beeplist 几何以缓冲内偏移地址注册：
  - `Dslr_Emnt_High_Shutter_Ka.bin` (256 B, kind 1, 偏移 0)；
  - `Dslr_Emnt_High_Shutter_Sha.bin` (2944 B, kind 2, 偏移 256)；
  - `Dslr_Emnt_High_10FPS_Kasha.bin` (2944 B, kind 3, 偏移 3200)；
  - `Dslr_Emnt_High_Shutter_Burst.bin` (2880 B, kind 7, 偏移 6144)；
  - `20fps_KaSha.bin` (5568 B, kind 8, loop 0x4e0, first 0x720, 偏移 9024)；
  - `Dslr_Emnt_High_Shutter_CONTINUOUS.bin` (5568 B, kind 9, 同几何, 偏移 14592)；
  - `Dslr_Emnt_High_Shutter_CONTINUOUS_60fps.bin` (3968 B, kind 11, loop 0x380, first 0x500, 偏移 20160)；
  - `Dslr_Emnt_High_Shutter_CONTINUOUS_120fps.bin` (3392 B, kind 12, loop 0x300, first 0x440, 偏移 24128)。
- **事务与回滚**：先把新候选完整准备到 staging CP 缓冲并注册 8 个 kind；全部成功后释放旧候选缓冲。若中途失败或原厂文件读取失败，旧候选仍保留并重新注册，随后释放新缓冲；回滚本身失败时返回 `ROLLBACK` 并记录 `SND_ERR`。同一候选重注册（如 CFG 属性变化触发相机重置蜂鸣表）复用已有缓冲，不重新分配。
- **暂停/恢复**：暂停时对所有 kind 发 `enable=0` 并释放全部自有 CP 缓冲及 HUD；恢复时按当前候选重建（自定义从 RAM 载荷，原厂重新读取相机文件），并重新安装 HUD。
- **恢复原厂**：菜单切到 `SND STOCK` 时按原厂 8 个文件重新准备并注册 kind 1/2/3/7/8/9/11/12，事务成功后释放自定义缓冲；冷启/换卡后由原厂启动流程恢复全部原厂声音。

## 5. 最终版构建

最终版为常驻构建，无 120 秒观察窗口与暂停/恢复次数上限；2 KiB RAM 日志写满后仅停止追加日志，不退出、不影响拍摄。

| 项目 | 内容 |
|---|---|
| 构建命令 | `python build.py build` |
| 构建标识 | `Sony-A1-Shutter-Sound/M3.5-diag;ILCE-1/4.00;sd-wav-menu-diag` |
| 功能 | 5 候选 HUD 菜单 + 只读焦距 HUD + 常驻运行 |
| 输出 | `dist/` 下的 `card-files/`、`manifest.json`、`samples/` 与 `Sony-A1-Shutter-Sound-M3.5-diag-sd-wav-menu.zip` |

包内包含 `A1PLUGIN.SO`、`A1PLUGIN.SHA` 与 `SHUTTER_SFX/SHUTTER_1..3.WAV`；构建后可用 `python build.py verify` 校验包和 ZIP，`A1PLUGIN.SO` 与 `A1PLUGIN.SHA` 不能与其他构建混用。

## 6. 日志协议 `A1SND/5`

除沿用 `START/READY/CFG/SND_UP/SND_BURST/SND_ERR/SUSPEND_*` 等生命周期记录外，新增：

| 记录 | 字段 | 含义 |
|---|---|---|
| `SLOT_OK` | `<t> <slot> <wav_bytes> <frames> <payload_bytes> <hash8>` | 槽位加载/编码成功；hash8 为 WAV FNV-1a 32 位前缀 |
| `SLOT_ERR` | `<t> <slot> <stage> <rc>` | 槽位缺失/错误；stage 为 `MEDIA/API/OPEN/READ/SIZE/PARSE/FORMAT/EMPTY/ENC` |
| `SEL` | `<t> <from> <to> <rc>` | 候选切换尝试；0=原厂，1..4=槽位；`rc=0` 成功，`1` 失败 |
| `SND_STOCK` | `<t> <count> <rc>` | 原厂 8-kind 注册成功（count=8, rc=0）；`SND_BURST` 为 count=7 |
| `HUD_ERR` | `<t> <stage> <rc>` | HUD 绑定/安装失败（`BIND` 或 `HOOK`）；菜单禁用 |
| `KEY_ERR` | `<t> 0` | 没有「未设置」的 C1～C4 可用；菜单禁用 |

`python build.py report <日志>` 使用 [report.py](../report.py) 校验加载器回执与本地构建 SHA 一致、日志进入 `READY`、无 `SND_ERR`、无额外 `Z` 采样行；常驻运行日志可能没有 `EXIT`，且 2 KiB 写满后停止追加，报告仍按进行中日志处理。

## 7. 已知限制

- 原厂候选使用单 CP 缓冲 + 地址偏移注册（已知原厂装载代码使用地址偏移）；若失败会事务回滚并记录 `SND_ERR`，不会停留在半注册状态（回滚自身失败除外）。
- HUD 依赖上游在 ILCE-1 4.00 上验证过的固定地址/指令指纹；固件差异时会 fail-safe 禁用菜单并记录 `HUD_ERR`，默认声音仍工作。
- 菜单键需要用户在相机里把一个 C 键设为「未设置」；未设置时不会占用或覆盖相机已有自定义键功能。
- 仅支持 ASCII `SND STOCK` / `SND k/N` 显示；不提供中文文件名/全名列表。
- 不写存储卡；候选选择只保存在本次启动的 RAM 中（冷启回到默认第一个有效槽位）。
- 焦距显示只支持全画幅当前焦距字段，且依赖特定固件的内存布局；不提供 35mm 等效焦距或手动切换显示。

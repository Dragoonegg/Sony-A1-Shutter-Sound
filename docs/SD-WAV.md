# SD 卡 WAV 读取与格式

本文说明卡端插件从存储卡读取、解析、编码自定义快门声的边界与错误处理。菜单与多候选事务见 [HUD-Menu.md](./HUD-Menu.md)，使用步骤见 [User-Guide.md](./User-Guide.md)。

## 1. 卡包与输入规格

```text
存储卡根目录/
├── A1PLUGIN.SO              最终版构建
├── A1PLUGIN.SHA             仅对应本次 SO 的 SHA-256
└── SHUTTER_SFX/
    ├── SHUTTER_1.WAV        槽位 1（缺失时兼容 SHUTTER.WAV）
    ├── SHUTTER_2.WAV        槽位 2
    ├── SHUTTER_3.WAV        槽位 3
    └── SHUTTER_4.WAV        槽位 4（可选）
```

| 项目 | 规格 |
|---|---|
| 文件路径 | `X:/SHUTTER_SFX/SHUTTER_n.WAV`（`n=1..4`），`X` 来自加载器写入的来源盘符；槽 1 兼容 `X:/SHUTTER_SFX/SHUTTER.WAV` |
| 格式 | RIFF/WAVE，`fmt ` 为 PCM（tag 1）、1 声道、24000 Hz、16 bit |
| 数据 | `data` 非空、偶数长度、1～49,600 帧（≤ 2.066 秒） |
| 文件大小 | ≤ 131,072 字节（128 KiB） |
| 峰值 | 建议 ≤ -6 dBFS；format-0 移位上限为 7，过高会削波 |
| 读取时机 | 插件初始化线程完成 appFw 校验与挂载检查后一次性读取最多 4 个槽位，随后立即关闭句柄；进入 READY 后不再访问卡 |
| 切换 | 候选切换只使用 RAM 中预编码的载荷，不读卡、不写卡 |

其他格式在电脑端用 [tools/wav_convert.py](../tools/wav_convert.py) 转换为 24 kHz 单声道 PCM16（仅标准库）：

```powershell
python .\tools\wav_convert.py --wav <输入.wav> --out .\SHUTTER_SFX\SHUTTER_1.WAV
```

随发布包提供的示例槽位来自 `wav_samples/` 下三个归一化 WAV：

- `SHUTTER_1.WAV`：Ciallo（32,684 B，16,320 帧，WAV SHA-256 `cb5ff2dc…6c4fb`，FNV 前缀 `e3d69b8c`）。
- `SHUTTER_2.WAV`：manbo（25,964 B，12,960 帧，SHA-256 `1c7022dc…10afd7`，FNV 前缀 `2372b8da`）。
- `SHUTTER_3.WAV`：man（22,604 B，11,280 帧，SHA-256 `b83bda4b…638d0e`，FNV 前缀 `a1e7bf80`）。

## 2. 读取与回退实现

实现：[m3_wav.h](../src/m3_wav.h) / [m3_wav.c](../src/m3_wav.c)、[m35_wav.h](../src/m35_wav.h) / [m35_wav.c](../src/m35_wav.c)。

- 通过 `dlsym(RTLD_DEFAULT, "Fsys_Open"/"Fsys_Read"/"Fsys_Close")` 调用相机文件接口，使用 `FSYS_READ_FLAG = 1`（与 Sony-A1-Plugin 卡加载器一致）。
- 每次最多读 32 KiB 分块，读满 128 KiB 后再探测 1 字节以识别超限文件；所有路径都调用 `Fsys_Close`。
- 复用 [wav.c](../src/wav.c) 的严格 RIFF/WAVE 解析器；格式不支持映射 `FORMAT`，截断/损坏映射 `PARSE`，空数据映射 `EMPTY`，帧数超限映射 `SIZE`。
- PCM16 解码到 `pcm_buffer`，再由 [snd_codec.c](../src/snd_codec.c) 的 `a1_f0_encode` 生成 format-0 载荷；失败映射 `ENC`。
- 对读到的 WAV 文件字节计算 32 位 FNV-1a 校验和，写入日志用于区分换入的文件。
- 单个槽位失败不影响其他槽位；槽位 1 不存在时尝试读取 `SHUTTER.WAV`。所有槽位都无效时不注册任何自定义 kind，保持原厂声，启动候选为原厂（`SND STOCK`）。

最终版的注册与生命周期（[m2.c](../src/m2.c) 的 `M3_SD_WAV` / `M3_5_MENU` / `M3_5_BETA` / `M35_DIAG` 编译分支）：

- 构建标识 `Sony-A1-Shutter-Sound/M3.5-diag;ILCE-1/4.00;sd-wav-menu-diag`，日志前缀 `A1SND/5`。
- 有效候选注册机械 kind 1/2（kind 2 为静音）、单拍 kind 3 与连拍 kind 7/8/9/11/12（整段 WAV、`continuous=0`），暂停/唤醒释放并重注册；最终版常驻运行，无 120 秒观察窗口与暂停次数上限，2 KiB RAM 日志写满后仅停止追加。
- 拍摄路径不读卡、不编码；无动态内存分配。

## 3. 日志协议与校验

`A1SND/5` 与槽位相关的记录（时间均为相对 READY 的毫秒）：

- `SLOT_OK <t> <slot> <file_bytes> <pcm_frames> <payload_bytes> <hash8>`：槽位读取/解析/编码成功。
- `SLOT_ERR <t> <slot> <stage> <rc>`：槽位失败及阶段。

错误阶段：

| stage | 含义 |
|---|---|
| `MEDIA` | 来源盘/挂载检查失败 |
| `API` | 文件接口解析失败 |
| `OPEN` | `Fsys_Open` 失败（含文件不存在） |
| `READ` | 读取失败或长度异常 |
| `SIZE` | 文件 > 128 KiB 或帧数 > 49,600 |
| `PARSE` | RIFF/WAVE 截断或损坏 |
| `FORMAT` | 非 24 kHz / 单声道 / 16-bit PCM |
| `EMPTY` | `data` 为空 |
| `ENC` | format-0 编码失败 |

校验与打包：

- [card_package.py](../card_package.py) 固定 ZIP 顺序 `A1PLUGIN.SO`、`A1PLUGIN.SHA`、`SHUTTER_SFX/SHUTTER_n.WAV` 与确定性时间戳。`build` 时写入 `manifest.json`，`verify` 校验 ELF 封装、SHA、清单、ZIP 内容与样例 WAV 规格。
- `python build.py verify-card E:/` 只读核对：SO/SHA 与当前构建一致、无 `A1PLUGIN.OFF`/`PRECAP.OFF` 停用标记、各槽位 WAV 存在且符合规格；输出每个槽位的字节数、帧数、payload 字节数（按 format-0 块向上取整）与 FNV 前缀。
- 实机日志中的 `SLOT_OK ... <hash8>` 应与 `verify-card` 打印的 `hash=` 一致。

## 4. 已知边界

- 只支持 24 kHz 单声道 PCM16 WAV；44.1/48 kHz、立体声、float32 等需在电脑用 `tools/wav_convert.py` 转换。
- 不做机内音量归一化；峰值过高会在 `a1_f0_encode` 的移位上限处削波。
- 最多 4 个自定义槽位；不支持目录递归、按文件名排序播放或运行期热加载，新增/替换 WAV 后需要冷启。

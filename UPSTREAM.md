# 上游来源与许可说明

本项目以 **GNU GPL v3** 发布，许可证全文见 [COPYING](./COPYING)。以下列出卡端属性读取、HUD/按键、声音接口与素材相关的上游来源、引用提交及本工程保留/改写的边界。原作者与原项目保留其权利；索尼官方固件、原厂音效文件、`cpapp-b.bin` 与用户备份不随本项目发布。

## 1. 卡端属性、HUD 与按键来源

来源：[Dragoonegg/Sony-A1-Plugin](https://github.com/Dragoonegg/Sony-A1-Plugin/tree/9727a9f3f0dc976fa715855ee83bc4c390e0e578)，V1.69，提交 `9727a9f3f0dc976fa715855ee83bc4c390e0e578`（GPL-3.0-only）。引用与改编部分依照 [GNU GPL v3](./COPYING) 提供。

| 上游位置 | 本工程保留的内容与适配 |
|---|---|
| [基础读值](https://github.com/Dragoonegg/Sony-A1-Plugin/blob/9727a9f3f0dc976fa715855ee83bc4c390e0e578/src/precap/ap_precap_live.c#L118)、[属性定义](https://github.com/Dragoonegg/Sony-A1-Plugin/blob/9727a9f3f0dc976fa715855ee83bc4c390e0e578/src/precap/ap_precap_live.c#L705)、[属性访问器](https://github.com/Dragoonegg/Sony-A1-Plugin/blob/9727a9f3f0dc976fa715855ee83bc4c390e0e578/src/precap/ap_precap_live.c#L1072) | [v169_props.h](./src/v169_props.h) 直接保留所需定义、类型和函数；环境只保留应用基址。 |
| [入口](https://github.com/Dragoonegg/Sony-A1-Plugin/blob/9727a9f3f0dc976fa715855ee83bc4c390e0e578/src/precap/ap_precap_live.c#L3701)、[指纹](https://github.com/Dragoonegg/Sony-A1-Plugin/blob/9727a9f3f0dc976fa715855ee83bc4c390e0e578/src/precap/ap_precap_live.c#L3625) | [bind_app](./src/m2.c#L342) 保留两个导出符号、应用标记和四项指纹；使用系统 `Dl_info` 字段，先检查可读可执行映射。指纹位置仅读取，不调用对应控制函数。 |
| [首次就绪](https://github.com/Dragoonegg/Sony-A1-Plugin/blob/9727a9f3f0dc976fa715855ee83bc4c390e0e578/src/precap/ap_precap_live.c#L3495)、[待机电源分支](https://github.com/Dragoonegg/Sony-A1-Plugin/blob/9727a9f3f0dc976fa715855ee83bc4c390e0e578/src/precap/ap_precap_live.c#L2427) | [观察模块](./src/m1_monitor.c#L35) 使用原条件和优先级；由每轮属性样本提供局部变量，计数器改为实例字段，无效读值直接终止。 |
| [USB 断开确认](https://github.com/Dragoonegg/Sony-A1-Plugin/blob/9727a9f3f0dc976fa715855ee83bc4c390e0e578/src/precap/ap_precap_live.c#L2861)、[卡载暂停分派](https://github.com/Dragoonegg/Sony-A1-Plugin/blob/9727a9f3f0dc976fa715855ee83bc4c390e0e578/src/precap/ap_precap_live.c#L2889)、[唤醒条件](https://github.com/Dragoonegg/Sony-A1-Plugin/blob/9727a9f3f0dc976fa715855ee83bc4c390e0e578/src/precap/ap_precap_live.c#L2765) | 保留电源优先、USB 重插、稳定计数及清零条件；固定生产路径，只取到 AP 状态稳定为止。 |
| [事件名称](https://github.com/Dragoonegg/Sony-A1-Plugin/blob/9727a9f3f0dc976fa715855ee83bc4c390e0e578/tools/decode_precap.py#L39)、[原因编号](https://github.com/Dragoonegg/Sony-A1-Plugin/blob/9727a9f3f0dc976fa715855ee83bc4c390e0e578/src/precap/ap_precap_live.c#L824) | [状态记录](./src/m2.c#L556) 沿用暂停、恢复事件含义和原因值，输出受限 RAM 文本行；恢复也带原暂停原因，便于配对。 |
| [ap_precap_live.c](https://github.com/Dragoonegg/Sony-A1-Plugin/blob/9727a9f3f0dc976fa715855ee83bc4c390e0e578/src/precap/ap_precap_live.c) | 底部 Sprite HUD、`drawFramebuffer` GOT 挂钩（`appFw.so + 0x50a02d0`）、libObj WidgetSystem/Sprite 调用、安全区/64 矩形限制及 `InfraInput` 只读按键选择思路。本工程在 [m35_hud.c](./src/m35_hud.c) 中只保留菜单显示所需的 HUD 适配与按键读取，不包含预拍摄控制、CP 注入或上游私有数据。 |
| [ap_precap_live.c](https://github.com/Dragoonegg/Sony-A1-Plugin/blob/9727a9f3f0dc976fa715855ee83bc4c390e0e578/src/precap/ap_precap_live.c) 的按键读取与指纹证据 | 沿用上游在 ILCE-1 4.00 上使用的 17 个 libObj 指纹、4 个 appFw 属性 getter 指纹与 `InfraInput::GetPhyKeyStatusCache` 调用方式；C1～C4 键码、属性「未设置」值 `0x506` 为上游只读证据。地址/指纹在启动时逐项校验，不匹配只禁用菜单。 |

本工程中的 HUD 文本/字形布局（[m35_hud_draw.c](./src/m35_hud_draw.c) 的 `SND STOCK` / `SND k/N`）与菜单短按状态机（[m35_menu.c](./src/m35_menu.c)）为新实现，不是预拍摄横幅或预拍摄控制流程的复制。

## 2. ILCE-1 4.00 声音接口与素材来源

A1 声音接口来自对 ILCE-1 4.00 官方固件包离线解包得到的 `appFw.so`（87,727,872 B，SHA-256 `3363623b38b6b90432ca21ba11278a8fde21023c634a9ac19058986037683323`）。分析方法是沿原厂 `model::sequence_boot::regist_beep_signals_i()` 的调用链静态反汇编；所有 RVA、结构体与指令指纹记录在 [docs/A1-Sound-API.md](./docs/A1-Sound-API.md) 和 [src/a1_sound_api.h](./src/a1_sound_api.h)，未复用 A9M3 / V1.69 的 appFw 地址。

| 来源 | 本工程使用内容与边界 |
|---|---|
| A1 4.00 `appFw.so`（官方 `BODYDATA_ILCE-1_V400.DAT` 离线解包） | 5 个内部声音封装函数的 RVA 与指令指纹（分配 `0x2ea85e0`、释放 `0x2ea86e0`、传输 `0x2ea0c60`、注册 `0x2e9d840`、播放 `0x2e9e080`），结构体布局 `a1_alloc_req_t / a1_alloc_t / a1_xfer_t / a1_reg_t / a1_play_t`，以及 `PROP_SILENT_MODE_RVA` / `PROP_AUDIO_SIG_RVA` 诊断属性。只读分析与运行期调用，不修改 appFw。 |
| A1 4.00 `/usr/share/avsystemsound/`（同一固件的 `nflasha15` 离线解包） | `beeplist.txt` 的 kind 表（kind 1 = KA、kind 2 = SHA、kind 3 = 单拍 KASHA；kind 7/8/9/11/12 = 连拍/Hi 速快门，priority 6；原厂连续 kind 的 loop/first 长度用于原厂候选几何；`0x0A..0x0F` 保留）以及 8 个原厂快门文件（含 KA/SHA，用于原厂候选/退出恢复，均在相机本机读取）。原厂文件不随包发布。 |
| A1 4.00 `libObj.so`（同一固件离线解包） | `InfraInput::GetInstance`（`0xc9b00`）与 `InfraInput::GetPhyKeyStatusCache`（`0xcab54`）的符号/RVA/首字校验及单例槽 `0x2d0eb0`；用于只读采样 S2 与 C1～C4 按键状态，布局与 V1.69 precap 证据一致。 |
| [A9 III 自定义声音引擎](https://github.com/aquamoedev/a9m3-custom-firmware/blob/ee98f1997d/native/a9csnd/src/a9_sound_engine.c)（提交 `ee98f1997d`） | 仅对照「分配 AP/CP 缓冲 → 写 AP → 传输 → 注册 kind → `play_ctl` → 恢复原厂」的调用顺序与 131 重试思路；**不使用其任何 RVA、结构体偏移或 CP 注入代码**。 |
| [A7M4 自定义声音编码器](https://github.com/Erlla/sony-a7m4-custom-firmware/blob/f1e2e8a7b8/native/custom-sounds/worker/src/convert.c)（提交 `f1e2e8a7b8`） | 仅对照 format-0 块编码（1 B 指数 0..7 + 31 B signed int8）；本工程采用同一 0..7 块头子集。 |
| [A1 快门声静态研究](https://github.com/yeyuaaaaaa/Sony-A1-RE/blob/ce516a52ad/docs/analysis/a1-custom-shutter-sound-research-20261119.md)（提交 `ce516a52ad`） | 原厂资源身份与「原厂块头仅 9/92 在 0..7 子集」的边界说明；未作为接口地址来源。 |

原厂 `BODYDATA_ILCE-1_V400.DAT`、`appFw.so`、`cpapp-b.bin`、原厂音效 bin、实机日志与录音不随本项目发布。

## 3. SD 卡 WAV 读取来源

读取卡上 `SHUTTER_SFX/SHUTTER_n.WAV` 的文件接口、路径拼法（`X:/...`）与 `FSYS_READ_FLAG=1` 沿用 [Sony-A1-Plugin 卡加载器](https://github.com/Dragoonegg/Sony-A1-Plugin/blob/9727a9f3f0dc976fa715855ee83bc4c390e0e578/src/cardload/a1_card_loader.c)（提交 `9727a9f3f0`）已验证的 `Fsys_Open / Fsys_Read / Fsys_Close` 调用方式，不修改加载器。本工程的 [m3_wav.c](./src/m3_wav.c) / [m35_wav.c](./src/m35_wav.c) 只做有上限的分块读取、关闭句柄、严格 RIFF 解析（复用 [wav.c](./src/wav.c)）与 format-0 编码（复用 [snd_codec.c](./src/snd_codec.c)），不读取其他工程二进制或原厂资源。

- 输入规格：24 kHz、单声道、16-bit 未压缩 PCM WAV，最多 49,600 帧（≤ 2.066 秒），文件 ≤ 128 KiB；其他格式由电脑端 [tools/wav_convert.py](./tools/wav_convert.py) 转换。
- 随项目示例为 [wav_samples/](./wav_samples/) 下三个归一化 WAV（`SHUTTER_1..3.WAV`）；[tools/wav_convert.py](./tools/wav_convert.py) 可用于将任意输入 WAV 转为卡包规格，`tools/sample_gen.py` 可纯标准库合成测试提示音。示例不写入 SO。
- 原厂音效文件只在相机本机读取，不随项目发布。

## 4. 本工程新增实现与许可边界

- 除上述上游片段与接口研究外，本工程的菜单状态机、多槽位 WAV 读取、候选切换/原厂恢复事务、焦距 HUD 显示、日志判读与构建打包脚本均为独立实现。
- 上游引用的 GPL-3.0-only 代码/思路按 GNU GPL v3 提供；本工程整体以 GNU GPL v3 发布，详见 [COPYING](./COPYING)。保留上游版权与许可声明；如需再分发，请同时保留本文件与 `COPYING`。
- 本项目为独立开源研究项目，与索尼公司无关联；不包含索尼官方固件或原厂音效文件。使用本软件产生的任何风险由使用者自行承担。

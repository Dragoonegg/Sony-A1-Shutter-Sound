# ILCE-1 4.00 声音接口（离线静态参考）

对象：初代 ILCE-1（ILCE-1）官方固件 4.00 离线解包得到的 `appFw.so`，87,727,872 B，SHA-256
`3363623b38b6b90432ca21ba11278a8fde21023c634a9ac19058986037683323`。`.text` / `.rodata` 的
`sh_addr == sh_offset`，以下 RVA 即文件偏移/虚拟地址。未复用 A9M3 或 V1.69 的 appFw 地址；
所有 RVA 与指令字均在该版本 appFw 上直接读取。

## 1. 运行期入口（5 个内部封装函数）

`model::sequence_boot::regist_beep_signals_i()`（RVA `0x2b014ec` 起的函数）在开机时读取
`/usr/share/avsystemsound/beeplist.txt` 和 `*.bin`，依次完成：分配 AP/CP 缓冲、mmap
`/dev/mem`、读文件到 AP 缓冲、AP→CP 传输、`adf_sys_set_table` 注册。它调用的五个内部
封装函数如下（均带自身互斥锁，可从插件线程直接调用）：

| 操作 | 封装函数 RVA | 内部实现 RVA | 原型（C ABI） |
| --- | --- | --- | --- |
| 分配 AP/CP 缓冲 | `0x2ea85e0` | `0x2f17af4`（QID 15 cmd 6） | `void alloc(const a1_alloc_req_t *req, a1_alloc_t *out)` |
| 释放缓冲 | `0x2ea86e0` | `0x2f17cdc`（QID 15 cmd 10） | `void release(const uint32_t *handle, uint32_t *status_out)` |
| AP→CP 传输 | `0x2ea0c60` | `0x2edde30`（QID 9 cmd 4 `interchip_transfer_async`） | `void transfer(const a1_xfer_t *req, uint32_t *status_out)` |
| 注册/启用 kind | `0x2e9d840` | `0x2ec0e1c`（`adf_sys_set_table`） | `void register_kind(const a1_reg_t *reg, uint32_t *status_out)` |
| 播放/停止控制 | `0x2e9e080` | `0x2ec8228`（`adf_sys_request`） | `void play_ctl(const a1_play_t *ctl, uint32_t *status_out)` |

结构体布局（与 `src/a1_sound_api.h` 一致）：

```c
typedef struct { uint32_t type, remote; } a1_alloc_req_t;      /* type=0x70817, remote=0(AP)/1(CP) */
typedef struct {
    uint32_t type, handle; uint64_t address;
    uint32_t size, rsv0, status /* +0x18 */, rsv2;
} a1_alloc_t;
typedef struct { uint32_t ap_handle, ap_offset, cp_handle, cp_offset, length; } a1_xfer_t;
typedef struct {
    uint32_t enable, kind;      /* kind low byte; enable=0 removes/disables */
    uint64_t address, length;
    uint32_t priority, format /* 0=f0 */, continuous, loop, first_length, rsv0;
} a1_reg_t;
typedef struct { uint32_t kind, count; uint8_t enable, pad[3]; } a1_play_t;
```

语义与状态码：

- `alloc`：`type=0x70817` 是 DMM 共享缓冲类型；`remote=0` 返回 AP 物理地址，`remote=1` 返回
  CP 地址。成功判据：`status==0 && handle!=0xffffffff && address!=0 &&
  size>=length`（stock 装载代码只使用 status/handle/address/size，不依赖响应里的 type）。
  响应 `status` 在 `+0x18`。
- `release`：输入指向 32 位 handle，输出写入 32 位状态；失败时只记录，不强制重试。
- `transfer`：输入 5 个 u32（AP handle/offset、CP handle/offset、length），状态 0 表示完成。
- `register_kind`：CP 消息 `0x92840747 / 0x200d / 0x329`，载荷 `0x28` 字节，包含
  `address`、`length`（截断为 32 位）、`kind`、`priority`、`enable`、`format`、`continuous`、
  `loop`、`first_length`。stock 装载循环（RVA `0x2b01c90` 附近）明确显示：`continuous` 为
  `contLength != 0`，`loop` 取 beeplist 的 `contLength`，`first_length` 取
  `contFirstLength`。若 `status==131`（kind 已注册），stock 启动代码会以 `enable=0`
  重发一次再以 `enable=1` 重发。`enable=0` 只带 kind 可解除注册。
- `play_ctl`：CP 消息 `0x92840747 / 0x200d / 0x32b`，载荷 `0x10` 字节，包含 `kind` 与
  `count`；`enable=1` 走同步等待发送（`0x2eba1a8`），`enable=0` 走异步发送
  （`0x2eb982c`）。`count=1, enable=1` 试听一次；`kind=K, count=0, enable=0` 停止。

## 2. 运行期指纹

`src/a1_sound_api.h` 固定以下指令字（小端 u32）作为版本门禁；插件在调用前逐一校验：

| 函数 | `+0x00` | `+0x14` | `+0x18` |
| --- | --- | --- | --- |
| alloc `0x2ea85e0` | `0xa9be7bfd` | `0x528001e0` | `0x528000c1` |
| release `0x2ea86e0` | `0xa9be7bfd` | `0x528001e0` | `0x52800141` |
| transfer `0x2ea0c60` | `0xa9be7bfd` | `0x52800120` | `0x52800081` |
| register `0x2e9d840` | `0xa9be7bfd` | `0x52800000` | `0x52800da1` |
| play `0x2e9e080` | `0xa9be7bfd` | `0x52800000` | `0x528011c1` |

此外校验 appFw 4 个属性 getter 指纹与映射（`src/v169_props.h`）。

## 3. InfraInput 按键与属性

- `libObj.so`（A1 4.00 `/usr/lib/libObj.so`，2,888,992 B）导出
  `_ZN10InfraInput11GetInstanceEv`（RVA `0xc9b00`，首字 `0xa9bd7bfd`）与
  `_ZN10InfraInput20GetPhyKeyStatusCacheEiP21_InfraInputPhyKeyData`（RVA `0xcab54`，
  首字 `0xa9be7bfd`）。插件通过 `dlsym` 解析并用 `dladdr` 校验符号 RVA 与首字后，按
  V1.69 precap 已验证的布局直接读单例指针槽 `libObj_base + 0x2d0eb0`（`GetInstance`
  本身也从该槽读取），不调用可能等待信号量的 `GetInstance`；随后按只读方式调用
  `get_key_cache(instance, key, NULL)` 采样按键状态（key table stride `0x30`、缓存
  stride `0x2c`）。S2 全按键码为 `0x0a7`，菜单使用 C1～C4 键码
  `0x0066 / 0x70e7 / 0x70ec / 0x01f8`。
- 音频诊断属性（V1.69 precap 已用）：
  - `PROP_SILENT_MODE_RVA = 0x2441948`：静音模式属性。
  - `PROP_AUDIO_SIG_RVA = 0x24463a4`：音频信号属性。
  - 这些属性只写入 `CFG` 日志供诊断，**不作为硬门控**：`is_audio_signal_on`（RVA
    `0x2e1d4d0`）受调用参数与其他状态影响，不能仅按静态枚举推断是否发声；kind
    3/7/8/9/11/12 在活动窗口内始终注册为所选候选，是否发声由相机自身的音频信号/静音
    逻辑决定；属性变化时重新上传注册以覆盖相机重设的蜂鸣表。

## 4. 音频载荷格式与 A1 原厂资源

- `/usr/share/avsystemsound/beeplist.txt`：kind 1 = KA、kind 2 = SHA、kind 3 = KASHA
  （`Dslr_Emnt_High_10FPS_Kasha.bin`，2,944 B）、kind 4 = FocusLock；快门/连拍相关 kind：

  | kind | beeplist 名称 | 原厂文件（大小） | continuous | contLength（loop） | contFirstLength |
  | --- | --- | --- | --- | --- | --- |
  | 1 | BEEP_ID_KA | `Dslr_Emnt_High_Shutter_Ka.bin` (0x100) | 0 | 0 | 0 |
  | 2 | BEEP_ID_SHA | `Dslr_Emnt_High_Shutter_Sha.bin` (0xB80) | 0 | 0 | 0 |
  | 3 | BEEP_ID_KASHA | `Dslr_Emnt_High_10FPS_Kasha.bin` (0xB80) | 0 | 0 | 0 |
  | 7 | BEEP_ID_KASHA_CONTINUOUS | `Dslr_Emnt_High_Shutter_Burst.bin` (0xB40) | 0 | 0 | 0 |
  | 8 | BEEP_ID_SPOT_KASHA | `20fps_KaSha.bin` (0x15C0) | 1 | 0x4E0 | 0x720 |
  | 9 | BEEP_ID_KASHA_CONTINUOUS_2 | `Dslr_Emnt_High_Shutter_CONTINUOUS.bin` (0x15C0) | 1 | 0x4E0 | 0x720 |
  | 11 | BEEP_ID_KASHA_CONTINUOUS_3 | `..._CONTINUOUS_60fps.bin` (0xF80) | 1 | 0x380 | 0x500 |
  | 12 | BEEP_ID_KASHA_CONTINUOUS_4 | `..._CONTINUOUS_120fps.bin` (0xD40) | 1 | 0x300 | 0x440 |

  以上 kind 的 priority 均为 6；`0x0A..0x0F` 为保留 kind（无资源）。beeplist 的 KindID
  列按十六进制解释（与 A9M3 文档一致）。A1 CP 快门声音选择器在慢门/机械状态依次播放
  kind 1 (KA) + kind 2 (SHA)，电子单拍为 kind 3，连拍状态为 kind 7/9（30 fps 走 kind 9）。
  最终版同时注册 kind 1/2/3/7/8/9/11/12。
- 载荷按 32 B 分块：1 B 块头 + 31 个有符号 8 位采样，24 kHz 单声道；采样值为
  `int8 << (header & 0x0f)` 量级（原厂文件低 4 位指数 0..8，可容纳原厂峰值 ≤30,720）。
- A1 原厂 KASHA 92 块中仅 9 块块头在 `0..7`，其余为 `0x08`/`0x12..0x18`；低 4 位为指数、
  bit4 为附加标志（含义尚未完全确认）。A7M4 已验证的 format-0 编码器只输出
  `0..7`（指数 0..7），A1 原厂 FocusLock 资源本身也包含 `0x00..0x07` 块头，因此插件
  采用 `header = 0..7` 的 format-0 编码（`src/snd_codec.c`）。
- 示例素材：`wav_samples/SHUTTER_1.WAV`（Ciallo 音效）→ 24 kHz / 单声道 / PCM16（0.68 s = 16,320 采样，峰值
  -14.0 dBFS ≈ 6538/32767），f0 编码 527 块 = 16,864 B，尾部不足 31 采样的 17 个采样补 0；
  另有 64 B 零 guard 留在缓冲内但注册长度仅 16,864 B。

## 5. 插件使用方式

- **自定义候选**：把所选槽位预编码的 format-0 载荷上传到自有 CP 缓冲，以
  priority 6 / format 0 注册 8 个快门 kind：kind 1/3/7/8/9/11/12 为整段载荷单次播放
  （`continuous=0`、`loop=0`、`first_length=0`）；kind 2 注册 64 B 全零静音（机械开帘
  kind 1 响一次，关帘 kind 2 静音）。连拍 kind 每帧重新从头触发，松开快门后最后一次
  触发继续播完整段 WAV；`continuous=1` 会在循环窗口边界截止，导致 30 fps（kind 9）
  连拍结束后只剩约 50 ms 短音。
- **原厂候选**：从 `/usr/share/avsystemsound/` 读取 8 个原厂快门文件（含 KA/SHA）并拼进
  单个 CP 缓冲，按原厂 beeplist 几何注册 kind 1/2/3/7/8/9/11/12；切换/恢复过程使用
  staging 缓冲，全部注册成功后才释放旧缓冲，失败时回滚旧候选。
- **属性与生命周期**：相机切到静音/音频关闭时由相机自身决定是否请求这些 kind，插件只把
  属性写入 `CFG` 日志。属性变化时重新上传/注册。暂停时对所有已注册 kind 发送
  `enable=0` 并释放自有 CP 与 HUD；唤醒后按当前候选重建并向 HUD 重新安装。菜单切到原厂
  候选时重新读取并注册全部 8 个原厂 kind，成功后释放自定义缓冲；冷启/拔电池/换卡后由
  原厂启动流程恢复全部原厂声音。不改 FocusLock(4)/提示音等其它 kind。
- 保留 kind `0x0A` 不在当前发布版中使用；发布版替换快门 kind 1/2/3/7/8/9/11/12，不触碰
  其它提示音。

## 6. 来源与限制

- 原厂资源由官方 `BODYDATA_ILCE-1_V400.DAT`（798,702,984 B）离线解包获得；未从相机写入或
  刷写任何内容。`cpapp-b.bin`（16,743,272 B，来自 `nflasha8` FAT 镜像）不随包发布。
- 以上为静态确认 + 与 A9M3/A7M4 同代结构对照。插件在调用前逐项校验指令指纹、导出符号与
  固件基址；版本或映射不匹配时 fail-safe 退出或禁用相关功能，不猜测地址。
- 原厂 `/usr/share/avsystemsound/` 文件只在相机本机读取，不随项目发布；不同固件版本的
  RVA、结构体布局与指纹可能不同，本项目仅面向 ILCE-1 4.00。

# Sony α1 自定义电子快门声

面向 **初代 ILCE-1（ILCE-1，官方固件 4.00）** 的卡端自定义快门声插件：从存储卡读取自定义 WAV，替换单拍与连拍电子快门声，并通过机身按键与底部 HUD 在「原厂声 + 最多 4 个自定义音效」之间即时切换。

> **适用范围**：严格仅限初代 ILCE-1 / 固件 4.00。**不适用** ILCE-1 II（ILCE-1M2）、其他机型或其他固件版本。
>
> **使用前提**：相机需已安装可加载 `A1PLUGIN.SO` 的卡载加载器（例如 [Sony-A1-Plugin](https://github.com/Dragoonegg/Sony-A1-Plugin) 的卡端加载器）。本项目只提供 `A1PLUGIN.SO`、`A1PLUGIN.SHA` 与 `SHUTTER_SFX/` 音效，不安装、不修改加载器，不刷写相机固件。
>
> **安全边界**：插件只读写运行期 RAM，不写存储卡、不写闪存、不修改相机固件；冷启（拔插电池）后由原厂流程恢复全部原厂声音。首次使用建议使用单独的测试卡，并确认可以承受卡端插件的常规风险。本项目为独立开源研究项目，与索尼公司无关。

## 功能特性

- **最多 5 个候选**：原厂声 + `SHUTTER_SFX/SHUTTER_1.WAV` ～ `SHUTTER_4.WAV` 最多 4 个自定义 WAV。
- **HUD 短按菜单**：在 C1～C4 中把任意一个自定义键设为「未设置」，插件自动取 C1→C4 顺序中第一个「未设置」的键作为菜单键：
  - 关闭状态短按：打开底部 HUD，显示当前候选（`SND STOCK` 或 `SND k/N`），不切换声音；
  - 打开状态短按：切到下一个有效候选，立即生效；
  - 3 秒无操作自动隐藏；长按超过 1.5 秒视为长按并忽略。
- **单拍与连拍替换**：单拍 kind 3 与连拍 kind 7/8/9/11/12 使用所选候选；选「原厂」时从相机本机读取原厂音效文件恢复全部 6 个 kind。
- **卡上 WAV 直读**：启动进入 READY 前一次性读取并编码到静态 RAM，拍摄与切换期间不再访问卡；缺失、损坏、格式不符或超限的槽位会被跳过，全部无效时保持原厂声。
- **焦距显示**：在屏幕右下角以白色小字显示当前全画幅焦距（`zoom_focal_length_current / 10`）；菜单打开时由菜单 HUD 接管。
- **生命周期安全**：常驻运行（无 120 秒观察窗口、无暂停次数上限）；电源暂停/唤醒后按当前候选重新注册；切到「原厂」立即恢复全部 6 个原厂 kind；冷启恢复全部原厂声音；不改变静音/音频信号等相机设置。
- **WAV 规格**：24 kHz、单声道、16-bit PCM、1～49,600 帧（≤ 2.066 秒）、文件 ≤ 128 KiB。

## 发布包

`release/` 目录提供最终版发布包，已完成打包与格式校验，校验值见 [release/SHA256SUMS.txt](./release/SHA256SUMS.txt)：

- [Sony-A1-Shutter-Sound-M3.5-diag-sd-wav-menu.zip](./release/Sony-A1-Shutter-Sound-M3.5-diag-sd-wav-menu.zip)：常驻运行 + 5 候选 HUD 菜单 + 右下角焦距显示（构建标识 `Sony-A1-Shutter-Sound/M3.5-diag;ILCE-1/4.00;sd-wav-menu-diag`）。
- 包内包含 `A1PLUGIN.SO`、`A1PLUGIN.SHA` 以及示例音效 `SHUTTER_SFX/SHUTTER_1..3.WAV`（Ciallo / manbo / man），槽 4 可自行添加。
- 2 KiB RAM 日志写满后仅停止追加日志，不退出、不影响拍摄。
- `A1PLUGIN.SO` 与 `A1PLUGIN.SHA` 必须来自同一发布包，**不能混用**。

## 快速开始

1. 关闭相机并取出存储卡。把发布包 ZIP **根目录内容**解压到存储卡根目录，保持如下结构：

   ```text
   存储卡根目录/
   ├── A1PLUGIN.SO
   ├── A1PLUGIN.SHA
   └── SHUTTER_SFX/
       ├── SHUTTER_1.WAV
       ├── SHUTTER_2.WAV
       ├── SHUTTER_3.WAV
       └── SHUTTER_4.WAV        （可选）
   ```

   确认卡根没有 `A1PLUGIN.OFF` 或 `PRECAP.OFF`。不要放入 ZIP、`manifest.json` 或上层文件夹。

2. 在相机自定义键菜单中，把 **C1/C2/C3/C4 中任意一个设为「未设置」**。插件会按 C1→C4 顺序自动使用第一个「未设置」键作为菜单键；没有可用键时菜单禁用，但默认候选声音仍正常工作。

3. 相机设置建议：选择**电子快门**；「音频信号」设为「开：全部」或「开：仅电子快门」；关闭静音模式。最终是否发声仍由相机自身的音频/静音设置决定。

4. 插入存储卡，**拔插电池冷启**，进入照片取景等待几秒。

5. 短按菜单键一次：取景底部出现 `SND 1/3`（数字为当前自定义序号 / 有效自定义总数）或 `SND STOCK`。此时再短按一次即按 `1 → 2 → … → STOCK → 1` 的顺序切换候选并立即生效；3 秒无操作自动隐藏，长按不切换。

未打开菜单时，屏幕右下角边缘会显示白色焦距数字（例如 `35`、`50`、`150`；非整十保留一位小数）。

更完整的操作、回退与故障排查见 [docs/User-Guide.md](./docs/User-Guide.md)。

## 自定义音效

- 目录与文件名固定为 `SHUTTER_SFX/SHUTTER_1.WAV` ～ `SHUTTER_4.WAV`（区分大小写）。槽 1 不存在时兼容旧的 `SHUTTER_SFX/SHUTTER.WAV`。
- 仅支持 **24 kHz、单声道、16-bit 未压缩 PCM WAV**，1～49,600 帧（≤ 2.066 秒），文件 ≤ 128 KiB；建议峰值 ≤ -6 dBFS。
- 其他格式可先用纯 Python 标准库工具转换：

  ```powershell
  python .\tools\wav_convert.py --wav <输入.wav> --out .\SHUTTER_SFX\SHUTTER_1.WAV
  ```

- 有效槽位按槽号升序组成候选环，启动默认候选为第一个有效自定义槽位；全部无效时启动为原厂候选。缺失/无效槽位会被跳过并在日志中记录 `SLOT_ERR`。
- 更换或增删 WAV 后无需更换 SO/SHA，**冷启相机**即可重新读取；插件不热重载 WAV。

技术细节见 [docs/SD-WAV.md](./docs/SD-WAV.md) 与 [docs/HUD-Menu.md](./docs/HUD-Menu.md)。

## 构建与校验

构建依赖仅 `ziglang==0.13.0`（或 PATH 中的 Zig 0.13）：

```powershell
python -m pip install -r .\requirements-build.txt
```

主入口为 [build.py](./build.py)（构建、打包、判读均不需要联网）：

```powershell
python .\build.py build
python .\build.py verify
python .\build.py verify-card E:/               # 只读核对存储卡，盘符按实际修改
python .\build.py report <a1cardload.log 或会话目录>
```

构建产物输出到 `dist/`，包含 `card-files/`、`manifest.json`、`samples/` 与最终版 ZIP 包。`verify-card` 会核对卡上 SO/SHA 是否与当前构建一致，并检查各槽位 WAV 的格式、字节数、帧数、payload 大小与 FNV 校验前缀。`report` 只读取电脑端导出的日志，按 `A1SND/5` 协议核对加载 SHA、READY 与声音错误；日志通过不等同于实机听音与按键验收。

## 项目结构

```text
.
├── README.md
├── COPYING                   GPL-3.0 许可证全文
├── UPSTREAM.md               上游来源与许可说明
├── requirements-build.txt
├── wav_samples/              构建用示例 WAV（SHUTTER_1..3.WAV）
├── docs/
│   ├── User-Guide.md         安装、操作、回退与故障排查
│   ├── HUD-Menu.md           HUD 菜单、候选事务与日志协议
│   ├── SD-WAV.md             卡上 WAV 读取、格式与错误阶段
│   └── A1-Sound-API.md       ILCE-1 4.00 声音接口静态参考
├── build.py                  构建 / 校验 / 判读入口
├── card_package.py           ELF 校验与卡包打包
├── report.py                 日志判读模块
├── toolchain.py              Zig 工具链
├── tools/
│   ├── wav_convert.py        WAV 归一化转换工具（仅标准库）
│   └── sample_gen.py         示例音效合成工具
├── src/                      C 源码与头文件
└── release/                  最终版发布包与 SHA256SUMS.txt
```

## 回退与停用

- 在菜单中选择 `SND STOCK` 即可立刻恢复原厂单拍/连拍声。
- 删除或移走 `SHUTTER_SFX/` 后冷启：没有有效 WAV 时保持原厂声。
- 在卡根放置空文件 `A1PLUGIN.OFF` 后冷启可停用卡端插件（由加载器处理）；删除该文件即可恢复。
- 换回不含本插件的存储卡并冷启，相机即恢复原厂状态。
- 任何情况下都不要在相机写卡时拔出存储卡或电池。

## 致谢

本项目在研究与开发过程中受益于以下开源项目与社区工作，特此致谢：

- **[Himpq/Pilot](https://github.com/Himpq/Pilot)**
- [ma1co/Sony-PMCA-RE](https://github.com/ma1co/Sony-PMCA-RE)
- [Abyjon/Sony-A1-Plugin](https://github.com/Abyjon/Sony-A1-Plugin)：特别感谢该项目 UI 设计和注入思路提供的参考。
- [YuuLuo/a7c2-service-preload](https://github.com/YuuLuo/a7c2-service-preload)

感谢这些项目的作者与贡献者无私分享研究成果、逆向分析、工具与实现思路，为本项目在 ILCE-1 4.00 卡端加载、声音接口探索、HUD 菜单与 UI 设计、WAV 音效处理等方面提供了重要参考与帮助。

## 来源与许可

本项目以 **GNU GPL v3** 发布，许可证全文见 [COPYING](./COPYING)。卡端属性读取、HUD/按键思路与声音接口研究等上游来源、提交号及许可边界见 [UPSTREAM.md](./UPSTREAM.md) 与 [docs/A1-Sound-API.md](./docs/A1-Sound-API.md)。索尼官方固件、原厂音效文件及用户备份不随本项目发布。

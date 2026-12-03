<div align="center">

<img src="icon.jpg" width="128" height="128" alt="SwitchFlipClock Logo" />

# SwitchFlipClock

**Nintendo Switch 大气层（Atmosphère）常亮翻页时钟**

**简体中文** | [English](README_EN.md)

![Platform](https://img.shields.io/badge/Platform-Nintendo%20Switch%20(libnx)-E60012?style=flat-square)
![Version](https://img.shields.io/badge/Version-v1.1.0-F59E0B?style=flat-square)
![Resolution](https://img.shields.io/badge/Display-1280%C3%97720%20Safe%20Area-38BDF8?style=flat-square)
![License](https://img.shields.io/badge/License-MIT-34D399?style=flat-square)

</div>

---

**SwitchFlipClock** 是一款面向 Nintendo Switch 自制系统开发的桌面常亮翻页时钟。基于 **SDL2 / SDL2_ttf / SDL_Audio** 与 **libnx** 构建，聚焦于 **长期目标倒计时**、**`ZR` 短期计时器** 与 **OLED 硬件防护策略** 三大核心体验，搭配 `165ms` 机械重力翻页与无级背光调节，开机即做干净趁手的桌面摆件。

---

## 核心特性

| 核心板块 | 特性说明 |
| --- | --- |
| **目标倒计时（长期日程）** | 支持开关控制与 Switch 系统软键盘自定义目标名称，精确显示剩余**天 / 时 / 分 / 秒**及目标时间（支持 `YYMMDD` 等 5 种日期格式，到期后自动隐藏）；与短期计时器共用前后层叠 Dock，按 `ZL` 或触屏滑动一键切换卡片。 |
| **短期计时器（`ZR` 专注计时）** | 按 `ZR` 打开大字计时面板（`00 时 15 分 00 秒`，`L/R` 切位调节，内置 `5m / 10m / 15m / 30m / 1h / 2h` 一排快捷预设）；底部配有实时进度条，并通过 `SDL_QueueAudio` 实时合成 4 档结束铃声（`柔和风铃` / `清脆双铃` / `学院铃声` / `静音`），支持入场/退场动画与 `-` 键随时取消。 |
| **OLED 护屏与防烧屏策略** | 内置「屏幕常亮」开关与 3 档防烧屏（`关闭` / `标准漂移` / `严格护屏`）；只读检测主板是否为 **Switch OLED (`Aula`)**，在高危常亮或高亮度设置下弹出醒目警告（LCD 机型静默不打扰）；严格模式下强制 `#000000` 纯黑背景、降低高亮对比度、30 秒像素巡航偏移、**每 20 分钟缓入缓出上下互换时钟与 Dock 位置**，闲置自动隐藏边栏并柔和压暗，配合 `L/R` 长按无级调节掌机亮度。 |
| **翻页显示与个性化** | **`165ms` 重力加速翻页** + 纵向动态模糊残影，数字自带柔和微辉光，冒号 **2 秒干脆闪烁**；内置 **`经典黑金`**、**`深夜蓝调`**、**`暖木护眼`** 3 套主题，统一系统无衬线 UI 字体搭配 4 款时钟字体（`工业窄黑`、`经典衬线`、`现代等宽`、`复古数码`）及外置 `.ttf / .otf` 字体加载，支持纯净模式与中英双语设置。 |

---

## 按键与触屏操作

### 主界面
| 按键 / 手势 | 功能说明 |
| --- | --- |
| `A` | 打开二级分类「设置」面板 |
| `B` | 切换时钟数字字体 |
| `X` | 切换 3 套主题配色 |
| `Y` / `点击空白处` | 无打扰静默切换「纯净模式」（隐藏状态栏与底栏提示） |
| `ZR` | 打开「短期计时器」设置面板 |
| `ZL` / `触屏滑动` | 切换长期倒计时 / 短期计时卡 |
| `-` | 取消当前短期计时 |
| `L` / `R` | 单按微调 / **长按快速连续调节掌机亮度** |
| `+` | 安全退出，自动恢复系统原有自动休眠与初始亮度设置 |

### 短期计时器（`ZR`）
| 按键 / 触屏 | 功能说明 |
| --- | --- |
| `↑` / `↓` | 在「时间设定 / 快捷预设 / 提示音效」三区之间切换 |
| `L` / `R` | 在大字时间区内切换 **时 / 分 / 秒** 调节位 |
| `←` / `→` | 增减数值、选择预设或切换提示音效（支持长按连发） |
| `A` / `X` / `Y` | `A` 开始或暂停计时 · `X` 试听铃声 · `Y` 重置为当前预设 |
| `-` / `B` / `ZR` | `-` 停止并清除当前计时 · `B` / `ZR` 关闭弹窗 |

---

## 安装与配置

1. 将编译得到的 `SwitchFlipClock.nro` 放入 Switch 内存卡：
   `SD卡:/switch/SwitchFlipClock.nro`
2. 从相册（hbmenu）或按住 `R` 打开游戏进入高权限 hbmenu 启动。
3. 首次运行会自动生成配置目录 `SD卡:/config/SwitchFlipClock/`：
   - `config.ini`：完整参数说明见 [`config.example.ini`](config.example.ini)
   - `fonts/`：可放入自定义时钟数字 `.ttf` / `.otf` 字体文件

---

## 本地与云端编译

### 方式一：GitHub Actions 云端自动构建
推送代码至 GitHub 后，[`.github/workflows/build.yml`](.github/workflows/build.yml) 会自动在官方 `devkitpro/devkita64` 容器中拉取 3 款开源数字字体并编译产出可直接运行的 `SwitchFlipClock.nro`（于 **Actions → Artifacts** 下载）。

### 方式二：Windows 本地编译（MSYS2 + devkitPro）
1. 安装 [MSYS2](https://www.msys2.org/) 并配置 `dkp-libs` / `dkp-windows` 源与密钥后，安装依赖：
   ```bash
   pacman -S --noconfirm make pkg-config switch-dev switch-pkg-config switch-sdl2 switch-sdl2_ttf
   ```
2. 将 `clock_oswald.ttf`、`clock_serif.ttf`、`clock_mono.ttf` 放入项目根目录 `romfs/fonts/`（可选，不放则自动回退到系统共享字体）。
3. 在 MSYS2 环境设置 `DEVKITPRO=/opt/devkitpro` 后编译：
   ```bash
   make -j$(nproc)
   ```

---

## OLED 护屏建议与常见问题

> **日常使用建议**：OLED 机型室内常亮摆件推荐开启 **`严格护屏`** 并长按 `L` 将亮度控制在 **15% ~ 35%**；不看桌面时顺手按电源键休眠或关闭「屏幕常亮」。

### 1. 防烧屏功能是否经过长期实机老化测试？
**未经过数千小时实验室级 OLED 老化对比测试，请勿将本软件视为“绝对不会烧屏的硬件保险”。**
- 软件内置的像素巡航偏移、20 分钟上下动态表盘轮换、纯黑底色、柔和微辉光降噪以及闲置压暗均属于**软件层面的辅助缓解策略**，只能降低静止子像素持续高亮的概率。
- 物理层面，**任何软件都无法保证 OLED 屏幕在长期常亮下 100% 不出现残影或烧屏**。长期常亮带来的硬件损耗与烧屏风险需由使用者自行评估承担。

### 2. 如何一键安装桌面图标？
向 Switch 主桌面写入未签名 NSP 快捷方式会修改系统安装数据库，在**真实系统（SysNAND）**联网状态下存在极高 **Ban 机风险**。为保障绿色安全、零系统入侵，本项目坚持仅以独立 `.nro` 形态发布。如你确需在**纯离线虚拟系统（EmuNAND）**固定到桌面，请自行评估风险后使用开源离线 Forwarder 工具。

---

## 更新日志与开源协议

- **v1.1.0**：聚焦目标倒计时、短期计时器与 OLED 保护；3 套主题、4 款时钟字体（统一系统 UI 字体）、`165ms` 动态模糊重力翻页、2 秒闪烁冒号、`ZR` 大字短期计时器（4 档 `SDL_QueueAudio` 合成音效）、前后层叠 Dock（`ZL` / 触屏滑动切换 + `-` 动画停止）、动态亮度浮窗、每 20 分钟上下动态表盘、只读 OLED 检测预警与中英双语设置菜单。
- 本项目基于 **[MIT License](LICENSE)** 开源发布。

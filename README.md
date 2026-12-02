# SwitchFlipClock · 大气层 Switch 拟物翻页常亮时钟

专为 Nintendo Switch 大气层（Atmosphère）自制系统打造的**拟物翻页桌面常亮时钟**，附带可自由开关、到时自动隐藏的泛用倒计时功能，并严格对齐 1280×720 安全区边距。

---

## 核心特性

- **拟物机械翻页时钟**：
  - 独立分体式翻页卡片（高光顶沿、上下双色调哑光板、中轴机械铰链、3 层阴影与 420ms 翻页折叠动画）。
  - 支持 `HH:MM:SS` 三卡模式与 `HH:MM` 大双卡模式切换。
- **三种时钟字体 + 支持 SD 卡外置字体**：
  - 内置 3 套字体风格（按 `B` 键一键循环切换）：`机械粗体`、`经典衬线`（GitHub Actions 编译时自动内置开源衬线字体，也可用 SD 卡 `serif.ttf` 覆盖）、`复古数码`（矢量七段数码管），并按字形实际墨迹边界精确居中对齐。
  - 支持将任意 `.ttf` / `.otf` 字体文件放到 `SD卡:/config/SwitchFlipClock/fonts/` 目录，程序自动扫描并在字体列表与设置中切换。
- **模块化倒计时（无进度条，到时自动消失）**：
  - 底部独立面板放大展示目标名称、目标时间与 `天 / 时 / 分 / 秒` 倒计时（可用于考研、考试、纪念日、项目截止或假期等任意目标）。
  - 可在设置中开关倒计时、预设或调用 **Switch 系统键盘（swkbd）** 自定义目标名称、修改目标日期与时间；**到达或超过目标时间后，倒计时模块自动隐藏**，主翻页时钟自动居中展开。
- **严格安全区对齐**：
  - 全部界面元素对齐于 `x: 64..1216`（1152px 宽）、`y: 36..684`（648px 高）的电视/掌机安全区内。
- **真·常亮防息屏 & OLED 保护**：
  - 启用 `appletSetAutoSleepDisabled`、`appletSetMediaPlaybackState`、`appletSetIdleTimeDetectionExtension`，长亮不休眠，退出后自动恢复系统设置。
  - 支持 4 套拟物配色（`经典黑金`、`深夜蓝调`、`暖木护眼`、`复古绿盘`）、OLED 微幅像素漂移与 `L/R` 掌机亮度调节。

---

## 按键与触屏操作

| 按键 / 操作 | 主界面功能 | 设置弹窗功能 |
| --- | --- | --- |
| `A` | 打开设置面板 | 目标名称行打开系统键盘；其余行保存并退出 |
| `B` | 切换时钟字体 | 取消修改并恢复原字体 |
| `X` | 切换配色主题并保存 | — |
| `Y` | 开启 / 关闭纯净模式（隐藏底部提示） | — |
| `L` / `ZL` | 降低屏幕亮度（-5%，仅掌机模式） | — |
| `R` / `ZR` | 提高屏幕亮度（+5%，仅掌机模式） | — |
| `方向键 / 左摇杆` | — | 上下选择项目，左右调整数值/预设 |
| `触屏` | 点击倒计时面板打开设置；点击右上角增亮；点击其余区域切换纯净模式 | 点击行选中，点击左右半区调整，点击弹窗外保存退出 |
| `+` | 退出回到相册 / hbmenu | 退出回到相册 / hbmenu |

---

## 安装与编译

1. 将编译好的 `SwitchFlipClock.nro` 复制到 Switch SD 卡的 `/switch/SwitchFlipClock.nro`（项目已内置 `256×256` 翻页时钟 [`icon.jpg`](icon.jpg)，`Makefile` 会自动将其打包为 hbmenu 图标）。
2. 配置文件自动保存在 `SD卡:/config/SwitchFlipClock/config.ini`（可参考 [`config.example.ini`](config.example.ini)）。
3. 自定义字体请放入 `SD卡:/config/SwitchFlipClock/fonts/`（支持 `.ttf` / `.otf`）。

### 编译方式
- **GitHub Actions 云端编译**：推送到 GitHub 后运行 [`.github/workflows/build.yml`](.github/workflows/build.yml)，在 Artifacts 下载 `SwitchFlipClock-nro` 即可。
- **Docker 本地编译**：
  ```bash
  docker run --rm -v "$(pwd):/work" -w /work devkitpro/devkita64:latest \
    bash -c "dkp-pacman -Syu --noconfirm switch-dev switch-pkg-config switch-sdl2 switch-sdl2_ttf && make -j\$(nproc)"
  ```
- **本地 devkitPro 编译**：安装 `switch-dev switch-pkg-config switch-sdl2 switch-sdl2_ttf` 后执行 `make`。

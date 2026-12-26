# EU4 Unicode Patch

为《欧陆风云 IV》提供标准 **UTF-8** 文本支持，支持中文与拼音搜索、Unicode 输入编辑和复杂文字排版，可直接使用现有双字节转义汉化包。

作者：**VulonLok**。

适用于 **EU4 1.37.5.0 Inca / Windows x64**。

另有 **Steam Linux 原生版 / x86_64 通用 glibc 构建**，与 Windows 共用 Unicode 核心并分别构建原生插件。支持通过 P 社启动器加载，安装一次后 Steam 启动选项留空，也可使用自动恢复集成的启动项；安装方法、游戏布局与指令校验及功能范围见 [Linux 原生适配](docs/linux.md)。Linux 包按宿主机 ICU 主版本运行时加载，使用 Ubuntu LTS、Arch 和 Fedora 43/44 进行构建检查，并在 Fedora 验证 Ubuntu 22.04 生成的同一个通用包；Fedora 桌面游戏与 Steam Linux Runtime 仍需单独验证。运行时仍需要系统提供 Pango、Cairo、Fontconfig、SDL2 兼容库和 glibc。

Linux **Augustus 玩家包已包含启动器**，将包解压到游戏根目录，并在 Steam 的游戏兼容性设置中选择 **Steam Linux Runtime 3.0 (sniper)**。此包由 Valve 官方 Sniper SDK `3.0.20261007.263965` 和 SDK 自带的 GCC 14 构建，ICU、Pango、Cairo、Fontconfig 与 SDL 使用 Runtime 提供的库，玩家包包含启动器、插件、配置、使用说明和 `LICENSE`。[使用方法](docs/linux-plugin.txt)。构建前初始化子模块，再运行 `docker build -f packaging/Dockerfile.linux-plugin --output dist .`，产物为 `dist/EU4UnicodePatch-Linux-Augustus.zip`。构建会检查 glibc 2.31 ABI 上限、动态依赖与导出符号，拒绝混入构建机运行库。

[正式版与可选字体包](https://github.com/YozoraTempest/EU4-Unicode-Patch/releases/latest) · [Nightly 测试版](https://github.com/YozoraTempest/EU4-Unicode-Patch/releases) · [更新记录](CHANGELOG.md) · [问题反馈](https://github.com/YozoraTempest/EU4-Unicode-Patch/issues)

开发者可直接链接 [EU4Text 文本核心](core/README.md)，独立使用格式处理、字素编辑及可选的拼音搜索。

## 功能

- **标准 UTF-8**：本地化和编辑文本保留标准 UTF-8，支持 UTF-8 BOM 与 ParaTranz 导出文件，便于直接编辑、维护和分享汉化。
- **旧汉化包直接使用**：本地化、GUI 和脚本中的 EU4dll 双字节转义在导入时转换为 UTF-8，无需修改原汉化文件。
- **生僻字支持**：支持“𠮷”等补充平面汉字，字形由所用字体提供。
- **中文输入与编辑**：支持输入法候选窗和未提交拼音；单行、多行编辑按字素边界处理光标、整字退格与选区替换。`Esc` 取消未提交输入并退出输入状态，`Ctrl+A` 全选，`Ctrl+Z` 撤销，`Ctrl+Shift+Z` 重做。
- **中文与拼音搜索**：外交国家列表与省份查找支持中文、全拼、首字母、部分拼音及混合输入，例如用 `法兰西`、`falanxi`、`flx` 或 `法lanxi` 查找法兰西。支持简繁匹配和词组读音，长全拼容忍一次输错，模糊音匹配可[按需开启](docs/development.md#输入与保存)。
- **复杂文字排版**：支持阿拉伯文连写、从右向左文字、天城文组合字与附加符号；颜色、国旗、点数及货币图标参与整段排版，地图文字按字形簇适配领土布局。
- **系统与模组字体**：优先使用系统字体，额外字库作为可选包提供；保留模组已有字形、字号和字宽，缺字按需补齐。
- **按文化处理姓名**：汉文化、日文、韩文和匈牙利姓名采用姓在前的顺序，覆盖商人、外交官、传教士和随机顾问等新生成的人物；模组可[自定义顺序与分隔符](docs/development.md#姓名顺序)。历史文件或旧存档中已经合成的完整姓名保留原来的顺序；旧转码内容在读入时转换为 UTF-8，见[旧转码存档读取](docs/legacy-save-import.md)。
- **Steam 中文状态**：游戏状态文字直接使用 UTF-8，正确显示中文国家名等内容。

## 与双字节补丁的区别

以下对比以 [EU4dll Release 93](https://github.com/matanki-saito/EU4dll/releases/tag/93) 的 Windows x64 实现为参考。

| 对比项 | 双字节补丁 | EU4 Unicode Patch |
| --- | --- | --- |
| 文本表示 | UTF-8 输入转换为自定义双字节转义 | 本地化和编辑文本保留标准 UTF-8 |
| 字符处理 | 以 16 位字符和字形索引处理文字 | 按 Unicode 码点处理，支持补充平面汉字 |
| 输入与编辑 | 支持文字输入与退格 | 支持输入法候选窗，按字素边界处理光标、退格与选区替换 |
| 字体 | 使用预生成的 `.fnt` 和位图字库 | 系统字体优先，图集按需生成；字库可选，模组字体仍可覆盖 |

模组位图字体保留已收录的字形和字宽，缺字写入额外图集页面；复杂文字使用系统字体完成塑形。

## 安装

需要 **Windows 10 1903 或更新版本**。包内已包含 `VERSION.dll` 加载器；已有该文件时，先备份原文件。

1. 保存战役并完全退出游戏。
2. 下载补丁 ZIP，将里面的全部内容复制到 `eu4.exe` 所在目录，合并文件夹并覆盖同名文件。Source code 是源码。
3. 正常从 Steam 或启动器启动游戏。

安装后的目录：

```text
Europa Universalis IV/
├── eu4.exe
├── VERSION.dll
├── plugins/
│   ├── eu4_unicode_patch.dll
│   └── eu4_unicode_patch/
│       └── LICENSE.txt
└── EU4UnicodePatch.README.txt
```

安装不需要运行脚本或安装系统字体。不要把整个 ZIP 放进 `plugins`，也不要多套一层文件夹。

系统字体缺字时，再下载可选字体包，同样解压覆盖到游戏目录后重启。已安装字体包时仍优先使用系统字体；移除 `plugins/eu4_unicode_patch/fonts/` 即可取消可选字库。字体缓存由补丁在启动时生成于 `gfx/fonts/eu4-unicode/cache/`，无需另行下载。

## 卸载

退出游戏，删除 `plugins/eu4_unicode_patch.dll`、`plugins/eu4_unicode_patch/`、`plugins/eu4_unicode_patch.log`、`gfx/fonts/eu4-unicode/`、`EU4UnicodePatch.README.txt` 和可选包的 `EU4UnicodePatch.FONTS.txt`。恢复备份的 `VERSION.dll`；此前没有加载器时，删除本包的 `VERSION.dll`。其他插件仍需加载器时，保留或重新安装所需加载器。

恢复旧加载器后，旧双字节补丁及其自动更新也会恢复原来的行为。

## 兼容性

- **游戏版本：** 支持 1.37.5.0 Inca，Windows x64。补丁检查程序布局及依赖的代码；同一布局上的兼容 EXE 修改可以加载。SHA-256 仅用于日志诊断，关键代码冲突时拒绝应用。
- **旧双字节补丁：** 包内加载器跳过 `plugins/plugin64.dll`、开发探针 `eu4_unicode_probe.dll` 和旧补丁的自动更新，旧文件保留。其他插件仍正常加载。安装 Unicode 补丁期间不要换回旧加载器，以免同时加载两套补丁。
- **汉化模组：** 支持 UTF-8、UTF-8 BOM 和 EU4dll 双字节转义汉化。旧文本在本地化、GUI 和脚本导入时转为 UTF-8，无需先转换模组文件。保留模组的 `.fnt` 字宽、字号与位图字形，支持同名路径覆盖和动态补字。
- **当前限制：** 图集和排版缓存有内存上限，字体缺字时仍可能出现占位符。文字方向不会自动改变界面控件的布局；控件能否输入换行仍由游戏或模组决定。

## 排查问题

加载日志位于 `plugins/eu4_unicode_patch.log`。正常启用时包含：

```text
UTF-8 import, UI, format, map and bitmap iterators enabled.
```

没有日志时，检查文件位置和加载器。日志出现 `Refused` 表示版本或冲突检查未通过；出现缺字占位时，尝试安装可选字体包，并查看是否有图集容量错误。

遇到崩溃、乱码或输入异常，请[提交 Issue](https://github.com/YozoraTempest/EU4-Unicode-Patch/issues/new)，附上游戏版本、模组列表、复现步骤和补丁日志。

## 交流

[加入 QQ 交流群：欧陆风云 · 永夜的星月回廊](https://qm.qq.com/q/Csnqqd8rUO)

## 构建

Windows 构建使用 C++17、MSVC、MASM 和 Windows SDK，命令见[构建说明](docs/build.md)。Linux 原生插件使用 C++23、SafetyHook、PicoSHA2 和系统 ICU，构建与依赖见 [Linux 原生适配](docs/linux.md)；两平台的共享边界见 [platforms.md](docs/platforms.md)。

## 许可证

[MIT](LICENSE) © 2026 VulonLok。可选字体包中的思源黑体与遍黑体采用 SIL OFL 1.1，见[第三方说明](THIRD_PARTY_NOTICES.md)。

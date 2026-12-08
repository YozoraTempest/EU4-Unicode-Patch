# 构建与发布

需要 Windows x64、Visual Studio 2022 C++ Build Tools、MASM、Windows SDK、PowerShell 7、CMake 3.24+、Ninja、Python 3 和 Git。Python 仅用于构建时生成拼音数据表，玩家安装无需 Python。

## 构建

```powershell
git clone --recurse-submodules https://github.com/YozoraTempest/EU4-Unicode-Patch.git EU4UnicodePatch
cd EU4UnicodePatch
.\tools\build.ps1
.\tools\test-guards.ps1
```

`build.ps1` 查找 MSVC 工具链，构建后运行 CTest。重建前退出测试实例，避免 PDB 被占用。

| 输出 | 用途 |
| --- | --- |
| `build/VERSION.dll` | 玩家加载器 |
| `build/eu4_unicode_patch.dll` | 正式目录补丁，输入默认开启 |
| `build/eu4_unicode_probe.dll` | 保留隔离目录保护的开发探针 |
| `build/fontpack.exe` | 字体图集生成工具 |
| `build/*.map` | 对应 DLL 的原生符号 |

## 字体与设备检查

```powershell
.\tools\fetch-open-fonts.ps1
.\build\open_font_tests.exe private\open-fonts private\open-fonts.png
.\build\native_font_atlas_tests.exe build\runtime-font-assets private\no-font-pack --system-only
.\build\native_font_atlas_tests.exe build\runtime-font-assets private\open-fonts --player
.\build\native_font_pages_tests.exe build\runtime-font-assets
```

设备检查需要本机 D3D9 设备及支持相应字符的字体。系统字形及生成的缓存不进入发行包。

## 玩家包与发布

版本号由仓库根目录的 `VERSION` 管理。完整构建、自动检查和打包：

```powershell
.\tools\ci.ps1
.\tools\ci.ps1 -Channel Nightly
```

主包只有加载器、补丁 DLL、安装说明和合并许可证，直接覆盖进游戏目录。可选字体另包提供。自动检查记录、DLL 指纹与构建信息保存在 `build/`，不进入主包。

`main` 是唯一主干。向 `main` 提交 PR 或推送到 `main` 时运行 Windows 和 Linux CI。Actions 中手动运行 **Nightly**，默认构建 `main` 的最新提交，也可填写 `main` 历史中的提交 SHA。

工作流的 `run` 步骤使用 `sh`，Windows 构建和打包调用现有 PowerShell 7 脚本。

| 渠道 | 标签 | 主包 |
| --- | --- | --- |
| Nightly | `v版本-nightly-yyyyMMdd-短SHA` | `EU4UnicodePatch-1.37.5-nightly-yyyyMMdd-短SHA.zip` |
| 正式版 | `v版本` | `EU4UnicodePatch-1.37.5-v版本.zip` |

Nightly 日期按北京时间计算，标记为 Pre-release。正式发布前，通过 PR 更新 `VERSION` 和 `CHANGELOG.md`。合并后，在 `main` 历史中要发布的提交上创建与 `VERSION` 一致的 `v版本` 标签，并推送到 `origin`（例如 `git push origin v0.1.17`）。**Release** 工作流构建标签指向的提交并上传 Windows 和 Linux 安装包到正式版草稿。检查构建、安装包及验证范围后，将草稿公开并设为 Latest。

两种 Release 均附主包、可选字体包及 `SHA256SUMS.txt`。先上传到草稿，全部上传成功后公开；重跑可恢复草稿，已经公开的版本保留原标签和文件。正式版本号必须递增。

打包要求当前提交、DLL 和加载器与本次自动检查记录一致。

主包许可证为 `plugins/eu4_unicode_patch/LICENSE.txt`；字体包许可证为 `FONT_LICENSES.txt`。UTFCPP 的许可文本保留在源码中，纯二进制玩家包使用 Boost 许可证的分发例外。

## 版本校验

EU4 1.37.5.0 x64 EXE 的 SHA-256：

```text
9ad3efe1af169f40ee577f9dae5debbc87af6fb8b5450fb345ebf110dc4d771a
```

正式 DLL 检查 EXE、已加载的旧插件及目标指令；开发探针另检查 `EU4UnicodePatch/private/runtime` 路径。适配其他游戏版本需要重新调查引擎入口。

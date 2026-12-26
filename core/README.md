# EU4Text 文本核心

EU4Text 是同一源码树内可独立构建的 C++17 静态库。Windows 和原生 Linux 补丁都链接这些目标。仅使用文本库时无需游戏、加载器、挂接库、Anvil 或额外的补丁 DLL。

## 构建与测试

需要 CMake 3.24 及以上、支持 C++17 的编译器、UTFCPP 和 ICU。Windows 使用 Windows SDK 的 `icu.h` 和系统 ICU，Linux 安装 ICU 开发包（uc、i18n）。UTFCPP 默认取自仓库的 `vendor/utfcpp/source`，也可以用 `-DEU4TEXT_UTFCPP_DIR=...` 指定含 `utf8.h` 的目录。保留完整仓库目录结构，`core` 复用相邻的 `src`、`include` 和 `tests`，方便已有源码消费者升级。

在仓库根目录运行以下命令。多配置生成器可在构建时追加 `--config Release`，在测试时追加 `-C Release`。

```sh
cmake -S core -B build/text
cmake --build build/text
ctest --test-dir build/text --output-on-failure

cmake -S core/tests/consumer -B build/consumer
cmake --build build/consumer
ctest --test-dir build/consumer --output-on-failure
```

第一组构建核心和独立测试。第二组构建[外部示例](tests/consumer)，只使用公开头和 CMake 目标。作为子目录时测试默认关闭，可用 `EU4TEXT_BUILD_TESTS` 控制。

## 外部项目

```cmake
# UPSTREAM 指向 EU4-Unicode-Patch 源码树
add_subdirectory("${UPSTREAM}/core" eu4text)
target_link_libraries(my_plugin PRIVATE EU4Text::Core)
```

```cpp
#include <eu4text/text_operations.hpp>
#include <eu4text/formatted_text.hpp>

using namespace eu4unicode;
auto rows = condition_parts("£yes 港口£adm££no 山地");
auto name = abbreviated_label("1北方远征军", 8, LabelKind::name);
auto bytes = FormattedText("城£adm£港").prefix(7);
```

输入为 UTF-8 字节串。MSVC 读取 UTF-8 源文件时可为自己的目标设置 `/utf-8`。示例分别得到两个借用原串的条件片段、显示名“1北方...”和字节上限内的完整前缀长度 3。条件片段保留 `yes ` 或 `no ` 供调用者决定图标、颜色和数值，使用期间应保持原串有效。显示名为空可选值时保留完整原文。修正标签用 `LabelKind::modifier` 保留最后一个冒号起的后缀。包含宽字符且以逗号和空格分开的多项数值修正，会优先为每项数值分配空间，再缩略名称。列预算近似拉丁字宽。对单行控件再用 `fit_label_pixels(text, available, formatted, measure)`。回调使用当前字体和缩放测量完整候选串，包含省略号和重置。多行正文和正在编辑的文档保留原来的显示路径。

| 目标 | 公开头目录 `eu4text/` 下的主要接口 |
| --- | --- |
| `EU4Text::Unicode` | `unicode_text.hpp` 和 `unicode_services.hpp` 提供严格解码、混合字节解码、ICU 字素及断行。 `decode_mixed` 遇到无效 UTF-8 返回单字节 Windows-1252 字符，`valid` 仍表示源序列是否有效。 |
| `EU4Text::Legacy` | `legacy_text.hpp` 根据导入场景识别并解码旧转义。 |
| `EU4Text::Format` | `formatted_text.hpp`、`formatted_text_cache.hpp`、`text_operations.hpp` 提供 EU4 格式、去色、边界缓存、条件和省略。 |
| `EU4Text::Editor` | `unicode_editor.hpp` 和 `editor_document.hpp` 提供选区、编辑计划、行列映射和撤销。 |
| `EU4Text::Core` | 聚合上述各项。 |
| `EU4Text::Search` | 可选的 `unicode_search.hpp` 和 `unicode_pinyin.hpp` 提供搜索、拼音和模糊匹配。 |

原始偏移都按字节计。`native_text_unit` 返回左闭右开的原串范围，格式关闭时按正文处理。`FormattedText::prefix` 处理硬容量，`wrap_after` 接受已测字符的最后一个字节下标。`native_marker_text` 生成供单字节解析器使用的临时视图，可能借用输入或调用者的缓冲区。不得把临时视图的偏移用于原串，也不应回写显示结果。

搜索默认关闭。启用时在加入核心前设置 `EU4TEXT_ENABLE_SEARCH ON`，再链接 `EU4Text::Search`。这需要 Python 3 和仓库内的 `vendor/phrase-pinyin-data`，正常构建会生成内置词表。字体、系统输入法、配置文件路径、日志和引擎对象生命周期由宿主负责。

## Windows 宿主与 Mei

Mei 等 Windows x64 项目可选用独立的[适配层](../adapters/windows/CMakeLists.txt)。它保留既有原生调用接口以及不带目录的头文件名，按需使用 DirectWrite。调用方应在加入子目录前选好与自身一致的 MSVC 运行库。只用通用文本功能时省去这个目录。

```cmake
set(EU4TEXT_ENABLE_SEARCH ON)
add_subdirectory("${UPSTREAM}/core" eu4text)
add_subdirectory("${UPSTREAM}/adapters/windows" eu4text-windows)
target_link_libraries(my_plugin PRIVATE EU4Text::WindowsSearch EU4Text::DirectWrite)
```

- `EU4Text::Windows` 链接核心，提供 `<eu4text/windows/...>` 下的字符串、去色、编辑、输入事件、YAML、旧格式导入、姓名与字形登记等原生辅助接口。
- `EU4Text::WindowsSearch` 链接 Windows 适配和搜索，提供游戏查找及搜索资源读取。`EU4Text::DirectWrite` 提供 Windows 字体、段落与图集生成接口。
- 迁移时移除调用方重复的上游源文件清单、词表生成和私有头路径。各个编译源文件的目标都需要链接对应模块。插件注册、版本符号、回调安装及设置继续由宿主实现。
- 默认保留 Standalone 对混合编码的导入。要求严格 UTF-8 的宿主可把 `LocalizationEncoding::utf8` 同时传给 `yaml_parse_buffer(input, encoding)` 和 `register_localization_value(key, value, version, context, encoding)`，保留 UTF-8 包装的旧转义，并在注册时按键报告无效值。
- 可用 `decode_mixed`、`FormattedText(text, false).prefixes()` 和 `abbreviated_label` 替代独立解码、偏移回算和简称实现。取临时对象的边界时须复制返回的容器。思潮仍须由宿主在原生错误拆分前调用 `condition_parts`。

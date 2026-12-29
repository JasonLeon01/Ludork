# Ludork 1.0.0 许可证与第三方声明

Ludork 软件本体适用 [`LICENSE.md`](https://github.com/JasonLeon01/Ludork/blob/main/LICENSE.md) 中的 Zlib 许可证。该许可证适用于 Ludork 软件，不替代下列组件和资产各自的许可证。

本声明覆盖 Ludork 1.0.0 的 Windows x64、macOS Apple Silicon 自包含编辑器包、随附工程模板，以及这些模板原样带入所生成游戏包的 Ludork runtime 与资产材料。工程自行添加的代码和资产需要另行提供声明。许可证完整正文见 [`Licenses` 索引](https://github.com/JasonLeon01/Ludork/blob/main/Licenses/README_zh_CN.md)；C++ Source 模板还会在第三方源码树中保留原始声明。

C++ Source 模板附带 [`Server/third-party/README.md`](https://github.com/JasonLeon01/Ludork/blob/main/Game/Server/third-party/README.md) 中列出的服务端组件声明与许可证正文。服务器部署包中的对应文件为 `LudorkServer/third-party/README.md`。已安装的服务端依赖保留各自包内的许可证。

## 编辑器与托管运行时

| 组件 | Ludork 1.0.0 使用版本 | 用途与分发范围 | 许可证 | 完整正文 | 官方来源 |
| --- | --- | --- | --- | --- | --- |
| .NET Runtime | 9.0.15 | 编辑器自包含运行时 | MIT 及其随附第三方条款 | `Licenses/DotNet/LICENSE.txt`、`Licenses/DotNet/THIRD-PARTY-NOTICES.txt` | [dotnet/runtime](https://github.com/dotnet/runtime) |
| CPython 及其包含的组件 | 每个发行包记录 Python 3.12 patch 版本；已审计 macOS 构建为 3.12.0 | 随编译后的 `ludork-toolchain` 可执行文件一同放在 `BuildTools/Toolchain` 中的共享运行时 | Python Software Foundation License 及 CPython 复现的随附许可证，包括 OpenSSL 3 许可证 | `Licenses/Toolchain/Python-3.12-LICENSES-AND-ACKNOWLEDGEMENTS.rst.txt` | [python/cpython](https://github.com/python/cpython) |
| OpenSSL | 每个发行包记录实际版本；已审计 macOS 构建为 3.0.11 | macOS `Toolchain` 运行时目录中的 `libssl` 与 `libcrypto`；Windows 可能包含等效的 Python runtime 库 | OpenSSL 3.0 及更高版本适用 Apache License 2.0 | `Licenses/Toolchain/Python-3.12-LICENSES-AND-ACKNOWLEDGEMENTS.rst.txt`（OpenSSL 章节） | [openssl/openssl](https://github.com/openssl/openssl) |
| Nuitka runtime library | 4.1.3 | 编译后的 `ludork-toolchain` 可执行文件包含的生成 runtime 代码 | AGPL 3.0；生成的 target code 适用 Nuitka Runtime Library Exception | `Licenses/Toolchain/Nuitka-4.1.3-AGPL-3.0.txt`、`Licenses/Toolchain/Nuitka-4.1.3-RUNTIME-EXCEPTION.txt`、`Licenses/Toolchain/Nuitka-4.1.3-NOTICE.txt` | [Nuitka/Nuitka](https://github.com/Nuitka/Nuitka) |
| Pillow 及其包含的组件 | 12.2.0 | Toolchain 动画导出与打包使用的图像处理 | MIT-CMU 及 Pillow wheel 复现的随附许可证 | `Licenses/Toolchain/Pillow-12.2.0-LICENSE.txt` | [python-pillow/Pillow](https://github.com/python-pillow/Pillow) |
| Avalonia 软件包族 | 12.1.0 | 编辑器 UI、桌面后端、渲染、主题、颜色选择器与 Inter 字体集成 | MIT | `Licenses/Avalonia/LICENSE.txt` | [AvaloniaUI/Avalonia](https://github.com/AvaloniaUI/Avalonia) |
| Avalonia.Controls.WebView | 12.1.0 | 编辑器在线帮助、关于与声明 | MIT | `Licenses/EditorPackages/Avalonia.Controls.WebView-LICENSE.txt` | [AvaloniaUI/Avalonia.Controls.WebView](https://github.com/AvaloniaUI/Avalonia.Controls.WebView) |
| Avalonia.AvaloniaEdit | 12.0.0 | 文本与代码编辑 | MIT | `Licenses/EditorPackages/AvaloniaEdit-LICENSE.txt` | [AvaloniaUI/AvaloniaEdit](https://github.com/AvaloniaUI/AvaloniaEdit) |
| Avalonia.Labs.Notifications | 12.0.2 | Windows 与 macOS 编辑器任务完成时的原生系统通知 | MIT | `Licenses/EditorPackages/Avalonia.Labs.Notifications-LICENSE.txt` | [AvaloniaUI/Avalonia.Labs](https://github.com/AvaloniaUI/Avalonia.Labs/tree/fe1fd16ba0f18540afcdc5007b57f4dbb8528712) |
| Svg.Controls.Avalonia | 12.0.0.17 | 编辑器 SVG 图标渲染 | MIT | `Licenses/EditorPackages/Svg.Skia-LICENSE.txt` | [wieslawsoltes/Svg.Skia](https://github.com/wieslawsoltes/Svg.Skia/tree/7910666415a96a09643d1729eb5da5d115d75748) |
| Svg.Model、Svg.SceneGraph 与 ShimSkiaSharp | 5.2.3 | SVG 渲染模型、保留式场景图与绘制记录 | MIT | `Licenses/EditorPackages/Svg.Skia-LICENSE.txt` | [wieslawsoltes/Svg.Skia](https://github.com/wieslawsoltes/Svg.Skia/tree/7910666415a96a09643d1729eb5da5d115d75748) |
| Svg.Custom | 5.2.3 | SVG 文档模型与解析 | Microsoft Public License（MS-PL） | `Licenses/EditorPackages/Svg.Custom-LICENSE.txt` | [Svg.Custom 源码与许可证](https://github.com/wieslawsoltes/Svg.Skia/tree/7910666415a96a09643d1729eb5da5d115d75748/src/Svg.Custom) |
| ExCSS | 4.3.1 | SVG 文档中的 CSS 解析 | MIT | `Licenses/EditorPackages/ExCSS-LICENSE.txt` | [TylerBrinks/ExCSS](https://github.com/TylerBrinks/ExCSS/tree/c97e84d6126bb2e42658cf5af627d52e697c8779) |
| CommunityToolkit.Mvvm | 8.4.2 | 编辑器 ViewModel 基础设施 | MIT 及其随附第三方声明 | `Licenses/EditorPackages/CommunityToolkit.Mvvm-LICENSE.md`、`Licenses/EditorPackages/CommunityToolkit.Mvvm-THIRD-PARTY-NOTICES.txt` | [CommunityToolkit/dotnet](https://github.com/CommunityToolkit/dotnet) |
| SharpCompress | 0.50.7 | 解压下载的 WinLibs MinGW 7z 归档 | MIT | `Licenses/EditorPackages/SharpCompress-LICENSE.txt` | [adamhathcock/sharpcompress](https://github.com/adamhathcock/sharpcompress/tree/b4af8afe6683d019d504954a3b4e4f18b06e2cd6) |
| MoonSharp | 2.0.0 | 在独立环境中读取编辑器侧 Lua metadata | BSD 3-Clause | `Licenses/EditorPackages/MoonSharp-LICENSE.txt` | [moonsharp-devs/moonsharp](https://github.com/moonsharp-devs/moonsharp) |
| NAudio 包族（NAudio、Core、Asio、Midi、Wasapi 与 WinMM） | 2.2.1 | Windows 及共享编辑器音频服务 | MIT | `Licenses/EditorPackages/NAudio-LICENSE.txt` | [naudio/NAudio](https://github.com/naudio/NAudio) |
| NAudio.Vorbis | 1.5.0 | 编辑器 Vorbis 音频集成 | MIT | `Licenses/EditorPackages/NAudio.Vorbis-LICENSE.txt` | [naudio/Vorbis](https://github.com/naudio/Vorbis) |
| NVorbis | 0.10.4 | 托管 Vorbis 解码器 | MIT | `Licenses/EditorPackages/NVorbis-LICENSE.txt` | [NVorbis/NVorbis](https://github.com/NVorbis/NVorbis) |
| NodifyM.Avalonia | 12.0.0 | Blueprint 图控件 | MIT | `Licenses/EditorPackages/NodifyM.Avalonia-LICENSE.txt` | [MakesYT/NodifyM.Avalonia](https://github.com/MakesYT/NodifyM.Avalonia) |
| Microsoft.CodeAnalysis.CSharp 与 Common | 5.6.0 | 编译具有完全信任权限的 C# 源码插件 | MIT 及其随附第三方声明 | `Licenses/EditorPackages/Roslyn-LICENSE.txt`、`Licenses/EditorPackages/Roslyn-THIRD-PARTY-NOTICES.rtf` | [dotnet/roslyn](https://github.com/dotnet/roslyn) |
| SkiaSharp 与原生资产 | 3.119.4 | Avalonia 图形后端 | MIT 及原生资产随附第三方声明 | `Licenses/EditorPackages/SkiaSharp-LICENSE.txt`、`Licenses/EditorPackages/SkiaSharp-and-HarfBuzzSharp-NativeAssets-THIRD-PARTY-NOTICES.txt` | [mono/SkiaSharp](https://github.com/mono/SkiaSharp) |
| HarfBuzzSharp 与原生资产 | 8.3.1.3 | 文本塑形 | MIT 及原生资产随附第三方声明 | `Licenses/EditorPackages/HarfBuzzSharp-LICENSE.txt`、`Licenses/EditorPackages/SkiaSharp-and-HarfBuzzSharp-NativeAssets-THIRD-PARTY-NOTICES.txt` | [mono/SkiaSharp](https://github.com/mono/SkiaSharp) |
| System.Reactive | 6.0.1 | 响应式事件基础设施 | MIT | `Licenses/EditorPackages/System.Reactive-LICENSE.txt` | [dotnet/reactive](https://github.com/dotnet/reactive) |
| MicroCom.Runtime | 0.11.6 | Avalonia 原生互操作 | MIT | `Licenses/EditorPackages/MicroCom.Runtime-LICENSE.txt` | [AvaloniaUI/MicroCom](https://github.com/AvaloniaUI/MicroCom) |
| Microsoft.IO.RecyclableMemoryStream | 3.0.1 | 开发构建中的诊断传输依赖 | MIT | `Licenses/EditorPackages/Microsoft.IO.RecyclableMemoryStream-LICENSE.txt` | [microsoft/Microsoft.IO.RecyclableMemoryStream](https://github.com/microsoft/Microsoft.IO.RecyclableMemoryStream) |
| ModelContextProtocol.Core | 2.4.1 | 编辑器本地 MCP 服务 | Apache-2.0, MIT | `Licenses/EditorPackages/ModelContextProtocol.Core-LICENSE.txt` | [modelcontextprotocol/csharp-sdk](https://github.com/modelcontextprotocol/csharp-sdk/tree/668a3f817e379f3b74353328ea75b9ac476c56eb) |
| Microsoft.Extensions.AI.Abstractions | 10.11.0 | MCP 工具抽象 | MIT | `Licenses/DotNetPackages/Microsoft.Extensions.AI.Abstractions-LICENSE.txt` | [dotnet/extensions](https://github.com/dotnet/extensions/tree/25f07afa51034e37b334210642d7dc5f191c142d) |
| Microsoft.Extensions 依赖注入与日志抽象, System.Diagnostics.DiagnosticSource, System.Net.ServerSentEvents | 10.0.14 | 托管基础设施依赖 | MIT 及其随附第三方声明 | `Licenses/DotNetPackages/DotNetRuntimePackages-10-LICENSE.txt`、`Licenses/DotNetPackages/DotNetRuntimePackages-10-THIRD-PARTY-NOTICES.txt` | [dotnet/runtime](https://github.com/dotnet/runtime) |
| System.Collections.Immutable 与 System.Reflection.Metadata | 10.0.1 | Roslyn 依赖 | MIT 及其随附第三方声明 | `Licenses/DotNetPackages/System.Collections.Immutable-and-System.Reflection.Metadata-10.0.1-LICENSE.txt`、`Licenses/DotNetPackages/System.Collections.Immutable-and-System.Reflection.Metadata-10.0.1-THIRD-PARTY-NOTICES.txt` | [dotnet/dotnet](https://github.com/dotnet/dotnet) |
| System.IO.Pipelines, System.Text.Json, System.Text.Encodings.Web | 10.0.13 | 托管传输依赖 | MIT 及其随附第三方声明 | `Licenses/DotNetPackages/DotNetRuntimePackages-10-LICENSE.txt`、`Licenses/DotNetPackages/DotNetRuntimePackages-10-THIRD-PARTY-NOTICES.txt` | [dotnet/runtime](https://github.com/dotnet/runtime) |
| System.Memory | 4.5.3 | NVorbis 依赖 | MIT 及其随附第三方声明 | `Licenses/DotNetPackages/System.Memory-4.5.3-LICENSE.txt`、`Licenses/DotNetPackages/System.Memory-4.5.3-THIRD-PARTY-NOTICES.txt` | [dotnet/corefx](https://github.com/dotnet/corefx) |
| System.ValueTuple | 4.5.0 | NVorbis 依赖 | MIT 及其随附第三方声明 | `Licenses/DotNetPackages/System.ValueTuple-4.5.0-LICENSE.txt`、`Licenses/DotNetPackages/System.ValueTuple-4.5.0-THIRD-PARTY-NOTICES.txt` | [dotnet/corefx](https://github.com/dotnet/corefx) |
| Microsoft.Win32.Registry、System.Security.AccessControl、System.Security.Principal.Windows 与 Microsoft.NETCore.Platforms | 4.7.0；平台元数据 3.1.0 | NAudio 包族引入的 Windows 支持；平台包仅包含兼容性元数据 | MIT 及其随附第三方声明 | `Licenses/DotNetPackages/Microsoft.Win32.Registry-and-System.Security-4.7.0-LICENSE.txt`、`Licenses/DotNetPackages/Microsoft.Win32.Registry-and-System.Security-4.7.0-THIRD-PARTY-NOTICES.txt` | [dotnet/corefx](https://github.com/dotnet/corefx) |
| Tmds.DBus.Protocol | 0.94.1 | Avalonia FreeDesktop 还原依赖；会从 macOS 与 Windows 正式包中移除 | MIT | `Licenses/EditorPackages/Tmds.DBus.Protocol-LICENSE.txt` | [tmds/Tmds.DBus](https://github.com/tmds/Tmds.DBus) |
| Avalonia ANGLE Windows natives | 2.1.27548.20260419 | Windows 包中的 OpenGL ES 转换层 | BSD 3-Clause | `Licenses/Avalonia/ANGLE-LICENSE.txt` | [AvaloniaUI/angle](https://github.com/AvaloniaUI/angle) |
| Avalonia.Fonts.Inter 中的 Inter 字体 | 随 Avalonia.Fonts.Inter 12.1.0 分发 | 默认编辑器字体资源 | SIL Open Font License 1.1 | `Licenses/Avalonia/Inter-OFL-1.1.txt` | [rsms/inter](https://github.com/rsms/inter) |

每个发行包都会在 `BuildTools/Toolchain/runtime-versions.txt` 中记录 Toolchain 构建模式及实际使用的 CPython、OpenSSL、Nuitka 与 Pillow 版本。编辑器分发完整的运行时目录，包括所需的原生库与数据文件。

`AvaloniaUI.DiagnosticsSupport` 2.2.3 以及 analyser/build-service 软件包仅供开发使用，不进入 Release 包。编辑器打包脚本会移除不属于目标平台的程序集。

## 原生运行时与工程模板

| 组件 | 版本或 revision | 用途与分发范围 | 许可证 | 完整正文 | 官方来源 |
| --- | --- | --- | --- | --- | --- |
| LuaSF | 根据工程的 SFML-ME 头文件生成 | 所有工程模板与 UI preview host 中的 SFML 绑定 | MIT | `Licenses/LuaSF/LICENSE.txt` | [JasonLeon01/LuaSF-AutoGenerator](https://github.com/JasonLeon01/LuaSF-AutoGenerator) |
| LuaGlue | 1.0.0 | LuaSF 与游戏运行时共用的 Lua 绑定运行时 | MIT | `Licenses/LuaGlue/LICENSE` | [JasonLeon01/LuaSF-AutoGenerator](https://github.com/JasonLeon01/LuaSF-AutoGenerator) |
| Lua | 5.5.0 | 游戏脚本运行时与 `luac` | MIT | `Licenses/Lua/LICENSE.txt` | [Lua.org](https://www.lua.org/) |
| SFML | SFML-ME `310-ME-OH-GLESVER` 标签 | 图形、窗口、音频、系统与网络运行时 | Zlib/libpng | `Licenses/SFML/LICENSE.txt` | [JasonLeon01/SFML-ME](https://github.com/JasonLeon01/SFML-ME/releases/tag/310-ME-OH-GLESVER) |
| lua-cjson | 源码发行版本 2.1.0.19；上游运行时常量报告为 2.1.0.11 | 链接到游戏运行时的 JSON 模块 | MIT | `Licenses/lua-cjson/LICENSE.txt` | [openresty/lua-cjson](https://github.com/openresty/lua-cjson) |
| zlib | 1.3.1 | 游戏运行时压缩支持 | Zlib | `Licenses/zlib/LICENSE.txt` | [madler/zlib](https://github.com/madler/zlib) |
| IXWebSocket | 12.1.0，commit `bf7ad53c02612643e1cf72e37c8749491798d33d` | 静态链接的 Ludork Server WebSocket 传输 | BSD 3-Clause；包含 MIT 和 Zlib 代码 | `Licenses/IXWebSocket/LICENSE.txt`、`Licenses/IXWebSocket/THIRD-PARTY.txt` | [machinezone/IXWebSocket](https://github.com/machinezone/IXWebSocket/releases/tag/v12.1.0) |
| Microsoft.Web.WebView2 | 1.0.4191.47 | Windows 原生网页覆盖层；MSVC 静态链接 SDK Loader，MinGW 随附 `WebView2Loader.dll`；均使用系统已有 Evergreen Runtime，不分发浏览器内核 | BSD 3-Clause 及所含第三方声明 | `Licenses/NativeDependencies/WebView2-LICENSE.txt`、`Licenses/NativeDependencies/WebView2-NOTICE.txt` | [Microsoft NuGet](https://www.nuget.org/packages/Microsoft.Web.WebView2/1.0.4191.47) |
| GCC 运行库（`libgcc`、`libstdc++`） | 所选 MinGW-w64 GCC 分发包 | MinGW 构建的 Windows 游戏及预览随附的编译器运行库 DLL | GPL 3.0 或更高版本，附带 GCC Runtime Library Exception 3.1；运行库 DLL 本身仍适用对应源码要求 | `Licenses/NativeDependencies/GCC-COPYING3.txt`、`Licenses/NativeDependencies/GCC-RUNTIME-EXCEPTION.txt`、`Licenses/NativeDependencies/MinGW-RUNTIME-NOTICE.md` | [GCC](https://gcc.gnu.org/)、[Runtime Library Exception FAQ](https://www.gnu.org/licenses/gcc-exception-3.1-faq.html) |
| winpthreads | 所选 MinGW-w64 分发包 | MinGW 构建的 Windows 游戏及预览随附的 `libwinpthread-1.dll` | MIT 及所含 BSD 3-Clause 条款 | `Licenses/NativeDependencies/winpthreads-COPYING.txt`、`Licenses/NativeDependencies/MinGW-RUNTIME-NOTICE.md` | [MinGW-w64](https://www.mingw-w64.org/) |
| FreeType | 2.14.3 | 静态链接的 SFML 字体依赖 | FreeType License 或 GPLv2；Ludork 选用 FreeType License | `Licenses/NativeDependencies/FreeType-LICENSE.txt`、`Licenses/NativeDependencies/FreeType-FTL.txt` | [freetype/freetype](https://gitlab.freedesktop.org/freetype/freetype) |
| HarfBuzz | 14.1.0 | 静态链接的 SFML 文本塑形依赖 | Old MIT | `Licenses/NativeDependencies/HarfBuzz-COPYING.txt` | [harfbuzz/harfbuzz](https://github.com/harfbuzz/harfbuzz) |
| utf8proc | 2.11.3 | 静态链接到 Standard 与 UI 输入的 Unicode 字素分段和文字校验 | MIT 及 Unicode 数据条款 | `Licenses/NativeDependencies/utf8proc-LICENSE.md` | [JuliaStrings/utf8proc](https://github.com/JuliaStrings/utf8proc/tree/v2.11.3) |
| SheenBidi | 3.0.0 | 静态链接的 SFML 双向文字依赖 | Apache License 2.0 | `Licenses/NativeDependencies/SheenBidi-LICENSE.txt` | [Tehreer/SheenBidi](https://github.com/Tehreer/SheenBidi) |
| Ogg | 1.3.6 | 静态链接的 SFML 音频容器依赖 | BSD 3-Clause | `Licenses/NativeDependencies/Ogg-COPYING.txt` | [xiph/ogg](https://github.com/xiph/ogg) |
| Vorbis | 1.3.7 | 静态链接的 SFML 音频编解码依赖 | BSD 3-Clause | `Licenses/NativeDependencies/Vorbis-COPYING.txt` | [xiph/vorbis](https://github.com/xiph/vorbis) |
| FLAC | 1.5.0 | 静态链接的 SFML 音频编解码依赖 | BSD 3-Clause | `Licenses/NativeDependencies/FLAC-COPYING.Xiph.txt` | [xiph/flac](https://github.com/xiph/flac) |
| Mbed TLS | 3.6.5 | 静态链接的 SFML 网络加密依赖 | Apache License 2.0 或 GPLv2；Ludork 选用 Apache 选项 | `Licenses/NativeDependencies/MbedTLS-LICENSE.txt` | [Mbed-TLS/mbedtls](https://github.com/Mbed-TLS/mbedtls) |
| libssh2 | commit `704299e997bf518375dc9222670c57b800ac59e6`（1.11.2 开发分支） | 静态链接的 SFML SFTP 依赖 | BSD 3-Clause | `Licenses/NativeDependencies/libssh2-COPYING.txt` | [libssh2/libssh2](https://github.com/libssh2/libssh2) |
| SFML 随附的源码依赖 | SFML-ME 310ME-OH 随附 revision | SFML 源码模板中的 OpenGL 加载、图片、音频、Unicode、Vulkan、DirectInput 兼容与 Windows polling 支持 | SFML 与源码头所列 MIT、MIT-0、BSD、Apache 2.0、CC0 1.0、LGPL 2.1 或更高版本，或公有领域备选条款 | `Licenses/NativeDependencies/SFML-THIRD-PARTY.md`、`Licenses/NativeDependencies/Glad-CC0-1.0.txt`、`Licenses/NativeDependencies/Wine-DInput-LGPLv2.1.txt`；对应源码头文件中也保留完整声明 | [SFML-ME 依赖列表](https://github.com/JasonLeon01/SFML-ME/blob/310ME-OH/readme.md#external-libraries-used-by-sfml) |

## 可选工具、编解码器与资产

| 组件或资产 | 版本 | 分发范围 | 条款 | 完整正文或声明 | 官方来源 |
| --- | --- | --- | --- | --- | --- |
| Gradle Wrapper | 启动脚本与 JAR 快照见其来源说明；下载 Gradle 9.5.0 | 编辑器 C++ Source 模板中的 Android 构建工具，位于 `Engine/PlatformHosts/Android` | Apache License 2.0 | 各 C++ Source 模板内的 `Engine/PlatformHosts/Android/gradle/wrapper/LICENSE.txt` 与 `NOTICE.md` | [Gradle](https://github.com/gradle/gradle) |
| FFmpeg | 8.1.2 | 仅限启用 FFmpeg 的模板；Windows/macOS 使用精简动态库，iOS、HarmonyOS 与 Android C++ Source 构建使用静态库，并随附完整源码包、补丁和构建配置 | Ludork 当前配置适用 LGPL 2.1 或更高版本；完整源码包还保留 FFmpeg 的 GPL/LGPL 许可证族，分发静态链接的 iOS、HarmonyOS 或 Android 应用还必须提供许可证要求的重新链接材料 | `Licenses/FFmpeg/README.md`、`Licenses/FFmpeg/UPSTREAM-LICENSE.md`、`Licenses/FFmpeg/COPYING.LGPLv2.1.txt`、`Licenses/FFmpeg/COPYING.LGPLv3.txt`、`Licenses/FFmpeg/COPYING.GPLv2.txt`、`Licenses/FFmpeg/COPYING.GPLv3.txt` | [FFmpeg](https://ffmpeg.org/) |
| GNU Make | 4.4.1 | Windows 编辑器内用于构建随附 FFmpeg 源码的工具 | GPL 3.0 或更高版本 | `Licenses/GNUMake/COPYING.txt`；`tools/gnu-make/COPYING` 会在工具旁另存一份 | [GNU Make](https://www.gnu.org/software/make/) |
| Microsoft Visual C++ Runtime | 打包时从 Visual Studio 2022 redistributable 安装中选取的版本 | Windows 编辑器 UI preview host 中未经修改的 app-local runtime 文件 | Microsoft Visual C++ Runtime 2015–2022 Software 许可证及打包者适用的 Visual Studio 再分发条款 | `Licenses/MicrosoftVisualCppRuntime/Visual-C-Runtime-2015-2022-License.docx`、`Licenses/MicrosoftVisualCppRuntime/README.md` | [Microsoft Runtime 许可证](https://visualstudio.microsoft.com/license-terms/vs2022-cruntime/)、[Visual Studio 2022 再分发](https://learn.microsoft.com/en-us/visualstudio/releases/2022/redistribution) |
| HarmonyOS Sans SC | 字体版权为 Copyright 2021 Huawei Device Co., Ltd. | 编辑器中的 `Assets/HarmonyOS_Sans_SC_Regular.ttf`，以及 Game 和工程模板中的 `HarmonyOS_SansSC_Medium.ttf` | HarmonyOS Sans Fonts License Agreement | `Licenses/HarmonyOSSans/LICENSE.txt`；Game 字体旁保留另一份副本 | [HarmonyOS 设计资源](https://developer.huawei.com/consumer/en/design/resource/) |

## 来源与商标

项目名称与商标属于各自权利人。来源地址与上游归属记录在本声明及对应许可证文件中。Ludork 与上述上游项目不存在附属或背书关系。

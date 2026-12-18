# 许可证正文索引

[English](README.md) | 简体中文

Ludork 使用 [Zlib 许可证](../LICENSE.md)；第三方组件和资产适用各自条款。[THIRD_PARTY_NOTICES_zh_CN.md](https://jasonleon01.github.io/Ludork/notices/?version=1.0&lang=zh_CN) 列出版本、来源、用途及许可证路径。

编辑器包完整携带本权威目录。C++ Source 模板在 `Server/third-party/README.md` 中提供服务端的第三方声明。服务器部署包中的对应文件为 `LudorkServer/third-party/README.md`。模板携带本索引、公共运行时声明，以及启用时的 `FFmpeg` 声明。

| 目录 | 内容 |
|---|---|
| `DotNet`、`DotNetPackages`、`Avalonia`、`EditorPackages` | 编辑器和托管运行时声明 |
| `Toolchain` | 随附的 CPython、Nuitka runtime、OpenSSL、Pillow 及其所含组件声明 |
| `Lua`、`LuaSF`、`SFML`、`LuaGlue`、`lua-cjson`、`zlib`、`IXWebSocket`、`NativeDependencies` | 模板公共运行时声明 |
| `FFmpeg` | 可选视频运行时声明 |
| `GNUMake`、`MicrosoftVisualCppRuntime` | 编辑器及外部再分发条款，不进入模板 |
| `HarmonyOSSans` | 字体许可证，工程模板在字体旁附带副本 |

C++ Source 模板在 `Engine/PlatformHosts/Android/gradle/wrapper` 下随 Android Gradle wrapper 保留完整许可证与中英文来源说明。

MinGW 构建的 Windows 游戏保留 [NativeDependencies/MinGW-RUNTIME-NOTICE.md](NativeDependencies/MinGW-RUNTIME-NOTICE.md) 中列出的编译器运行库许可证及源码分发信息，以及 WebView2 SDK Loader 的许可证与第三方声明。

编辑器依赖的许可证正文均从 NuGet 包标识的源码提交原样复制：

| 依赖包 | 许可证正文 | 来源 |
|---|---|---|
| `Avalonia.Controls.WebView` 12.1.0 | [MIT](EditorPackages/Avalonia.Controls.WebView-LICENSE.txt) | [上游提交](https://github.com/AvaloniaUI/Avalonia.Controls.WebView/blob/b45e042d21d96371bb6d07822a55c85ee5f74d2f/LICENSE) |
| `Avalonia.Labs.Notifications` 12.0.2 | [MIT](EditorPackages/Avalonia.Labs.Notifications-LICENSE.txt) | [上游提交](https://github.com/AvaloniaUI/Avalonia.Labs/blob/fe1fd16ba0f18540afcdc5007b57f4dbb8528712/LICENSE) |
| `Svg.Controls.Avalonia`、`Svg.Model`、`Svg.SceneGraph`、`ShimSkiaSharp` | [Svg.Skia MIT](EditorPackages/Svg.Skia-LICENSE.txt) | 第三方声明 |
| `Svg.Custom` | [Microsoft Public License](EditorPackages/Svg.Custom-LICENSE.txt) | 第三方声明 |
| `ExCSS` | [MIT](EditorPackages/ExCSS-LICENSE.txt) | 第三方声明 |
| `ModelContextProtocol.Core` 2.4.1 | [Apache-2.0, MIT](EditorPackages/ModelContextProtocol.Core-LICENSE.txt) | [上游提交](https://github.com/modelcontextprotocol/csharp-sdk/blob/668a3f817e379f3b74353328ea75b9ac476c56eb/LICENSE) |
| `Microsoft.Extensions.AI.Abstractions` 10.11.0 | [MIT](DotNetPackages/Microsoft.Extensions.AI.Abstractions-LICENSE.txt) | [上游提交](https://github.com/dotnet/extensions/blob/25f07afa51034e37b334210642d7dc5f191c142d/LICENSE) |
| `.NET` 10.0.13 / 10.0.14 | [MIT](DotNetPackages/DotNetRuntimePackages-10-LICENSE.txt), [Notices](DotNetPackages/DotNetRuntimePackages-10-THIRD-PARTY-NOTICES.txt) | [上游提交](https://github.com/dotnet/dotnet/blob/0427b9abbead3fa64c6655eb4290c537397131fa/src/runtime/LICENSE.TXT) |
| `SharpCompress` 0.50.7 | [MIT](EditorPackages/SharpCompress-LICENSE.txt) | [上游提交](https://github.com/adamhathcock/sharpcompress/blob/b4af8afe6683d019d504954a3b4e4f18b06e2cd6/LICENSE.txt) |

法律正文保留原始语言，不作改写。本索引不能替代正文。

原生着色器转换器使用 [glslang](NativeDependencies/glslang-LICENSE.txt)（[提交 b5782e52](https://github.com/KhronosGroup/glslang/tree/b5782e52ee2f7b3e40bb9c80d15b47016e008bc9)）和 [SPIRV-Cross](NativeDependencies/SPIRV-Cross-LICENSE.txt)（[提交 7affe74d](https://github.com/KhronosGroup/SPIRV-Cross/tree/7affe74d77f93a622bb5002789d5332d32e512ee)）。许可证正文从这些源码原样复制。

# Ludork 文档

Ludork 集可视化编辑器、蓝图、Lua 脚本与可扩展的 C++20 运行时于一体，用于开发以地图为核心的 2D 游戏。本手册介绍如何配置项目，制作地图、Actor、数据、动画与用户界面，以及如何运行和打包游戏。

可在 [Ludork 官网](https://jasonleon01.github.io/Ludork/?lang=zh_CN)获取下载包与项目信息；官网页脚同时提供[第三方声明](../THIRD_PARTY_NOTICES_zh_CN.md)的访问入口。

## 选择阅读路线

| 如果你需要…… | 从这里开始 |
|---|---|
| 制作可玩的游戏项目 | [创建第一个项目](<快速入门/创建第一个项目.md>) |
| 编辑地图、资产与项目数据 | [启动页、工作区与快捷键](<编辑器用户指南/启动页、工作区与快捷键.md>) |
| 配置 Actor 的头顶标签、光源、粒子、精灵实例与子 Actor | [Actor 组件](<编辑器用户指南/Actor 组件/概述.md>) |
| 查阅 Palette 中各控件的用途 | [Palette 控件](<编辑器用户指南/Palette 控件.md>) |
| 制作材质效果并设置实例参数覆盖 | [材质](<编辑器用户指南/材质.md>) |
| 为 Actor 和 UI 制作 GPU 粒子效果 | [通用粒子](<编辑器用户指南/通用粒子.md>) |
| 为视频添加定时字幕 | [视频字幕](<编辑器用户指南/视频字幕.md>) |
| 学习 Lua | [Lua 基础语法](<快速入门/Lua 基础语法.md>) |
| 使用 Lua 或蓝图编写玩法 | [Lua 运行时与模块](<Lua 与蓝图脚本/Lua 运行时与模块.md>) |
| 了解内置游戏模板（如魔塔）的专属机制与 API | [游戏模板](<游戏模板/概述.md>) |
| 将 WebGL 游戏接入魔塔广场（h5mota）统计与榜单 | [h5mota API 接入](<编辑器用户指南/h5mota API 接入.md>) |
| 新增或修改原生运行时 API | [构建与模块布局](<C++ 原生开发/构建与模块布局.md>) |
| 部署可选的远程账号存储 | [简易服务器](<简易服务器/部署与编辑器设置.md>) |
| 预览地图与资产，或准备原生预览宿主 | [PreviewHost](<PreviewHost/概述.md>) |
| 安装或编写可信的编辑器扩展 | [安装与管理插件](<插件开发与安装/安装与管理插件.md>) |
| 查找未被引用的项目资源 | [官方插件 Resource Cleanup](<插件开发与安装/官方插件/Resource Cleanup.md>) |

## 支持的平台

### 编辑器

| 平台 | 最低支持版本 |
|---|---|
| Windows | Windows 10，x64 |
| macOS | Apple Silicon，macOS 13.3 |

### 游戏

| 平台 | 最低支持版本 | 说明 |
|---|---|---|
| Windows | Windows 10，x64 | |
| Linux | x86_64，兼容构建发行版的 glibc 与系统 ABI | 通过 Windows x64 上的 WSL2 [打包 AppImage](<编辑器用户指南/运行、调试与打包.md#linux>)；需要 C++ Source 项目。 |
| macOS | Apple Silicon，macOS 13.3 | |
| iOS | iOS 16.3，arm64 | 需要 C++ Source 项目。 |
| HarmonyOS | HarmonyOS 6.0.2 / API 22，arm64-v8a | 支持手机、平板与二合一设备；需要 C++ Source 项目。 |
| Android | Android 7.0 / API 24，arm64-v8a | 需要 C++ Source 项目。 |
| Web | WebGL 2 | 需要 C++ Source 项目。 |

Linux 发行包需在 Windows x64 上通过 WSL2 构建，Android 发行包可在 Windows x64 或 Apple Silicon macOS 上构建，iOS 与 HarmonyOS 打包则需 Apple Silicon macOS。Windows 与 macOS 都能导出 [macOS 和 iOS 的 Xcode 工程](<编辑器用户指南/运行、调试与打包.md#xcode-工程>)，再到 Mac 上编译。Standalone 项目使用编辑器所在平台的预构建运行时。有关平台工具链与签名选项，请参阅[运行、调试与打包](<编辑器用户指南/运行、调试与打包.md>)。

## 文档约定

- 除非页面另有说明，路径均相对于项目根目录。
- 菜单命令、按钮与字段名称与中文编辑器界面保持一致；界面中保留英文的专有名称沿用英文写法。

## 软件与内容许可

Ludork 的软件许可证、第三方声明与 Game 项目资产条款彼此独立。重新分发编辑器包或基于 Game 项目内容制作的游戏前，请逐一审阅上述三项条款。

> **警告**：安装插件会以编辑器进程的权限运行可信代码。引入插件前，请先检查其源代码与来源。

# 云岫剑宗 · 星海远征
应用采用自研OpenXR渲染引擎，支持大体量流畅渲染，需要下载安装包APK。
驾驶远征机甲「玄岳」从地球升空，穿越星门，抵达云岫。与魔道法相交战后，踏上缩小的裂穹重刃，飞越南天门，沿山间御道登临太微殿。

**[下载 PICO 原生体验版 v46](https://github.com/wanchaochaochao/yunxiu-expedition/releases/tag/v0.10.24-expedition)**

在发布页的 Assets 中选择 `yunxiu-expedition.apk`。私有仓库需要有读取权限的 GitHub 账号。游戏资源已包含在安装包内，安装后无需另传地图。

| 项目 | 详情 |
| --- | --- |
| 实测设备 | PICO Space Pro，双手柄 |
| 渲染 | Android NDK · C++17 · OpenXR · Vulkan Multiview |
| 包名与版本 | `dev.yunxiu.vulkan` · `0.10.24-expedition` · 46 |
| 包体 | 1,559,366,017 字节，arm64-v8a，调试签名 |
| SHA-256 | `20c333733a7c48d9d8f7d5929b4cdb5a3417f8a3408d91f6fd0879e990c8d240` |

## 安装与体验

在开发者模式已启用且 USB 调试已授权的头显上，可用 Android Platform Tools 安装并启动。首次运行请为地图解包预留额外存储空间。若已安装同包名且签名不同的应用，覆盖安装会失败，卸载前请注意保护存档。

```sh
adb install -r yunxiu-expedition.apk
adb shell am start -n dev.yunxiu.vulkan/android.app.NativeActivity
```

在主菜单用左摇杆上下选择，按 A 确认。也可用右手柄瞄准后扣扳机。按 B 暂停或继续，暂停菜单支持返回标题和退出。首次启动时可自行决定是否授权眼动和手部追踪。建议优先使用双手柄。

- **开始远征**。按引导用左摇杆行走，右摇杆左右转向。接到任务后走入接驳机，再经升降平台进入机甲。训练时用双手中指按住握把侧键，移动双手控制刀身。舱内按 A 切换视角。
- **探索地图**。从太微殿御刀出发，经花屿、冰湖、双峰、书阁和飞廊返回太微殿。全程约 4.78 公里，自动飞行约 7 分 05 秒。A 切换自动和手动，手动时左摇杆前后沿航线往返，右摇杆左右环顾。

游戏请求 72 Hz 刷新率。实际投影帧率随视野内的几何复杂度和眼动渲染状态变化。

## 从源码构建

`native-xr/` 包含游戏逻辑、Vulkan 渲染器、着色器、音频播放与 Android 打包脚本。`titan_sdk/` 只包含这版使用的动画、骨架、角色和加载代码。构建依赖同一发布页的原版 APK 作为资源包，单独下载源代码压缩包无法完成构建。无需本机的 Blender、WebXR、Spatial 启航台或完整 Titan 工程。

1. 准备 Android SDK Platform 35、Build Tools 35.0.0、NDK 29.0.14206865、JDK 21、Python 3.14，以及 Bash、curl、zip、unzip、shasum。设置 `ANDROID_HOME` 和 `JAVA_HOME`。本机验证使用 macOS。首次构建会从 Maven Central 获取并核验 Khronos OpenXR Loader 1.1.65。
2. 将发布页下载的 APK 放在构建输出目录之外。在仓库根目录执行下列命令，按实际情况修改 APK 路径。

```sh
python3 -m venv .venv
source .venv/bin/activate
python3 -m pip install -r requirements.txt
APK="$HOME/Downloads/yunxiu-expedition.apk"
./build-game.sh "$APK"
```

脚本先校验原版 APK 的 SHA-256，只提取 16 项数据，包括地图、模型、配音、界面图集和座椅遮蔽数据。重建地图时，`fascia-v46.z` 复原打包前的 5,568 个檐口顶点，避免重复应用间距修正。随后重新编译 C++ 与 GLSL，生成 `build/native-xr/yunxiu-expedition.apk`。原包内的游戏动态库和着色器二进制不会作为构建输入。

本地构建使用本机调试签名，仓库不含原签名密钥。默认使用相对路径记录第三方库的断言位置。核对 v46 二进制时，可用下列命令复用原包中的断言路径，逐项检查解包后的内容。工具链、构建路径和签名环境差异都可能影响整包文件哈希。

```sh
MATCH_V46_PATHS=1 ./build-game.sh "$APK"
python3 check_build.py "$APK" build/native-xr/yunxiu-expedition.apk
```

## 资源说明

地球纹理来源与署名见 [Blue Marble](native-xr/launch/credits.txt)。语音合成相关许可见 [MeloTTS](native-xr/game/MeloTTS-LICENSE.txt)。OpenXR Loader 许可随 APK 置于 `assets/licenses/`。cgltf 和 stb_image 的许可保留在 [第三方头文件](titan_sdk/third_party)中。

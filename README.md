# zeroo-client

**智能物联（AIoT）CS 客户端**

提供硬件解码和数据标注采集能力，让设备端图像识别算法得到持续迭代和优化。

![zeroo-client 在整体架构中的位置（客户端层）](docs/assets/zeroo-client.jpeg)

---

## zeroo-client 有什么

登录 zeroo-web-server，浏览组织目录，做多宫格实时预览、云台控制、录像回放。不内嵌媒体服务器：视频由 libmpv 直连 zeroo-media-fusion（ZMS 分发 / ZCS 回放），云端不搬运视频。

媒体引擎用 libmpv（render API + QOpenGLWidget，自带 ffmpeg，可拉 RTSP/RTMP/HTTP-FLV/HLS）；UI 和平台对接自研。

- 1×1 ~ 4×4 / 1+5 宫格，点通道自动占位，重复点击复用已有格
- 云台 8 方向 + 变倍 + 速度，经 zeroo-web-server 透传；非云台通道置灰
- 回放支持 ZCS 云端录像和设备侧 NVR 录像，时间轴拖动

## 编译和构建

仅 Windows x64。依赖：Visual Studio（C++ x64 工具）、Qt 5.14.2 MSVC x64、libmpv SDK（`3rdpart/mpv-sdk`，重编见 [BUILD.md](3rdpart/mpv-sdk/BUILD.md)）。

```bat
build.bat
```

流程：qmake + nmake 构建到 `build\`，exe 拷到 `zclient\`，windeployqt 补 Qt 运行时，再拷 `3rdpart\mpv-sdk\bin\x64\*.dll`。产物 `zclient\zclient.exe`，整个 `zclient\` 目录可以直接拷走运行。

DLL 不入库，先确认 `3rdpart\mpv-sdk\bin\x64\` 下有 `libmpv-2.dll` 等文件。

## 运行

```bat
zclient\zclient.exe                          :: 登录页，填服务器地址(如 http://127.0.0.1:18091)和账号
```


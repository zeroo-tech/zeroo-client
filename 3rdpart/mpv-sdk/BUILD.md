# mpv-sdk（libmpv-2.dll）构建说明与本地补丁

本目录是预编译的 libmpv 运行库（`bin/x64/libmpv-2.dll` 及依赖 DLL）与头文件。
构建基座：

- mpv 0.39.0（`libmpv=true`，裁剪掉不需要的模块）
- ffmpeg 7.1.5（静态链接进 libmpv-2.dll，MinGW-w64 构建）
- 构建脚本：`E:\13_zero\mpvbuild\build_mpv.sh`（meson + ninja）

## 本地补丁：ffmpeg RTSP 时间戳 32 位回绕修正

文件：`patches/ffmpeg-7.1.5-rtsp-pts-wrap.patch`

### 现象

CS 客户端回放录像时，拖动进度条（seek>0）后音频丢失；从头播放（seek=0）一直有声音，
拖回开头又有声音。Web 端不受影响（Web 端本就关闭音频）。

### 根因（在 ffmpeg demux 层，与服务端/插件/录制无关）

ffmpeg 的 `libavformat/rtsp.c` 用 `avpriv_set_pts_info(st, 32, 1, <clock_rate>)` 把
每条 RTP 流标成 `pts_wrap_bits=32`。而 RTP 时间戳其实已由 `libavformat/rtpdec.c`
的 `finalize_packet`（`unwrapped_timestamp`，按 int32 增量累加）展开成 64 位，送进
demux 层时已是正确的全宽时间戳。

随后 `libavformat/demux.c` 的 `update_wrap_reference()` 用“默认流（视频）首帧 dts −
60s”算出一个回绕参考阈值（单位是**视频的 1/90000 时基**），却把这个阈值套到**音频
（1/16000 时基）**上。seek>0 时：

- 视频首帧 dts ≈ 7,924,320 → 阈值 ≈ 2,524,320（视频时基）
- 音频首帧 pts ≈ 1,408,768（音频时基），数值上 `< 2,524,320` → 触发
  `wrap_timestamp()` 的 `+ (1 << 32)` → 音频 PTS 变成 2³²+1,408,768 ≈ 26.8 万秒，
  被判定为非法时间戳丢弃 → 静音。
- 视频首帧 7,924,320 `> 阈值`，不受影响。

seek=0 时视频首帧为 0、阈值为负，不触发，所以“只有开头有声音”。

本质：**不同时基的流共用了按单一（视频）时基算出的回绕阈值**，属于 ffmpeg 通用缺陷，
与具体码流、是否有 B 帧、源端 DTS 是否规范都无关。

### 修复

把 `rtsp.c` 三处 `avpriv_set_pts_info(st, 32, …)` 改为 `64`：声明 RTP 时间戳已是
全宽（rtpdec 已展开），让 demux 层不再对它做 32 位回绕修正。修复后 seek>0 时音频
首帧回到 1,408,768（= 88.048s×16000），与视频同一时间基准，不再 +2³²。

改动见 `patches/ffmpeg-7.1.5-rtsp-pts-wrap.patch`。

### 重新构建

```sh
# 1) 把补丁应用到 ffmpeg 源码（若尚未应用）
cd E:/13_zero/mpvbuild/ffmpeg
patch -p1 < E:/14_zeroo/zclient/3rdpart/mpv-sdk/patches/ffmpeg-7.1.5-rtsp-pts-wrap.patch
make -j4 libavformat/libavformat.a
cp libavformat/libavformat.a E:/13_zero/mpvbuild/ffmpeg-install/lib/

# 2) 重编 libmpv-2.dll
cd E:/13_zero/mpvbuild && bash build_mpv.sh

# 3) 替换本目录 bin/x64/libmpv-2.dll（strip --strip-debug 后约 9.9MB）
```

> 注意：`build_mpv.sh` 需要 MinGW-w64 环境，且 PATH 中不能出现 Git 自带的
> `link.exe`（meson 会误判为 MSVC 链接器）。

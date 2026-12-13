TEMPLATE = app
TARGET = zclient
CONFIG += c++17
CONFIG -= app_bundle

# 注意：本机 Qt 自编时未包含 QtSvg，QSS 里不要引用 .svg（会静默失效），
# 图标资源用 PNG（QtGui 内置 PNG 解码，不依赖插件）。
QT += core gui widgets opengl network sql

msvc {
    QMAKE_CFLAGS += /utf-8
    QMAKE_CXXFLAGS += /utf-8
}

# ---- Media engines ----
# Primary: libmpv (prebuilt SDK, x64). libmpv pulls streams (RTSP/RTMP/FLV/HLS),
# decodes and renders (render API + QOpenGLWidget), so it is the whole playback
# pipeline. The AI/ONNX/QtAV stacks have been removed (slim client build).

# libmpv SDK (default on)
isEmpty(MPV_SDK_DIR): MPV_SDK_DIR = $$clean_path($$PWD/../3rdpart/mpv-sdk)
exists($$MPV_SDK_DIR/mpv-sdk.pri) {
    include($$MPV_SDK_DIR/mpv-sdk.pri)
    DEFINES += ZP_WITH_MPV
} else {
    warning("mpv-sdk not found at $$MPV_SDK_DIR; media engine will be unavailable")
}

INCLUDEPATH += $$PWD
include(app.pri)

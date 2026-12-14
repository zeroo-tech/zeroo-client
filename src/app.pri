SOURCES += \
    main.cpp \
    app/PlayerWindow.cpp \
    app/SessionManager.cpp \
    platform/platform_http_client.cpp \
    platform/web_platform_api.cpp \
    platform/mock_platform_api.cpp \
    platform/security.cpp \
    config/app_config.cpp \
    config/watermark.cpp \
    player/media_factory.cpp \
    player/frame_grabber.cpp \
    player/shaders.cpp \
    player/video_tile.cpp \
    player/video_grid.cpp \
    ui/theme.cpp \
    ui/icons.cpp \
    ui/ui_kit.cpp \
    ui/timeline_slider.cpp \
    ui/toast.cpp \
    ui/icon_field.cpp \
    ui/login_dialog.cpp \
    ui/playback_timeline.cpp \
    ui/device_tree_view.cpp \
    ui/mode_tab_bar.cpp \
    ui/pill_segment.cpp \
    ui/ptz_panel.cpp \
    ui/ptz_joystick.cpp \
    ui/video_settings_page.cpp \
    ui/settings_dialog.cpp

HEADERS += \
    app/PlayerWindow.h \
    app/SessionManager.h \
    platform/platform_api.h \
    platform/platform_http_client.h \
    platform/web_platform_api.h \
    platform/mock_platform_api.h \
    platform/security.h \
    config/app_config.h \
    config/watermark.h \
    platform/api/zws_models.h \
    platform/api/zws_endpoints.h \
    player/media_player.h \
    player/media_factory.h \
    player/frame_grabber.h \
    player/shaders.h \
    player/video_tile.h \
    player/video_grid.h \
    player/channel_drag.h \
    ui/theme.h \
    ui/icons.h \
    ui/ui_kit.h \
    ui/timeline_slider.h \
    ui/toast.h \
    ui/icon_field.h \
    ui/login_dialog.h \
    ui/playback_timeline.h \
    ui/device_tree_view.h \
    ui/mode_tab_bar.h \
    ui/pill_segment.h \
    ui/ptz_panel.h \
    ui/ptz_joystick.h \
    ui/video_settings_page.h \
    ui/settings_dialog.h

# ---- Media engine implementations (guarded by app.pro CONFIG) ----
contains(DEFINES, ZP_WITH_MPV) {
    SOURCES += player/backends/mpv_media_player.cpp
    HEADERS += player/backends/mpv_media_player.h
    # qthelper.hpp is a header-only helper, included by mpv_media_player.cpp.
}

RESOURCES += resources/resources.qrc

#ifndef ZP_SETTINGS_DIALOG_H
#define ZP_SETTINGS_DIALOG_H

#include <QDialog>

#include "player/media_player.h"

QT_BEGIN_NAMESPACE
class QComboBox;
class QListWidget;
class QStackedWidget;
QT_END_NAMESPACE

namespace zp {

class VideoSettingsPage;

// Modal settings window. Categories mirror the sections of zclient.ini
// （视频 / 录制 / 水印 / 网络与安全 / 日志 / 外观 / 关于）: values are read from
// the ini when the dialog opens and written back as they change, so the file
// and this page stay in sync; most items take effect after a restart.
class SettingsDialog : public QDialog {
    Q_OBJECT
public:
    explicit SettingsDialog(const QString &themeName, QWidget *parent = nullptr);

    // Select a category by index (0 = 视频, ..., 最后一页 = 关于).
    void setPage(int index);
    int pageCount() const;

signals:
    void videoSettingsChanged(const zp::VideoSettings &settings);
    void themeChanged(const QString &name);

private:
    QWidget *buildRecordPage();
    QWidget *buildWatermarkPage();
    QWidget *buildNetworkPage();
    QWidget *buildLogPage();
    QWidget *buildAppearancePage(const QString &themeName);
    QWidget *buildAboutPage();

    QListWidget *m_nav = nullptr;
    QStackedWidget *m_stack = nullptr;
    VideoSettingsPage *m_video = nullptr;
};

} // namespace zp

#endif // ZP_SETTINGS_DIALOG_H

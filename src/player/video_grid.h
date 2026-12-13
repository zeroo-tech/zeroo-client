#ifndef ZP_VIDEO_GRID_H
#define ZP_VIDEO_GRID_H

#include <QWidget>
#include <QVector>
#include <QUrl>
#include "platform/platform_api.h"
#include "player/media_player.h"
#include "player/channel_drag.h"

QT_BEGIN_NAMESPACE
class QGridLayout;
class QStackedLayout;
class QDragEnterEvent;
class QDragMoveEvent;
class QDropEvent;
QT_END_NAMESPACE

namespace zp {

class VideoTile;

// Split-screen container. Manages a slot-based grid so irregular security
// layouts (e.g. 1 big + 5 small) are expressible.
class VideoGrid : public QWidget {
    Q_OBJECT
public:
    enum Layout { L1x1, L2x2, L3x3, L4x4, L1p5 };

    explicit VideoGrid(QWidget *parent = nullptr);
    ~VideoGrid() override;

    void setLayoutKind(Layout kind);
    Layout layoutKind() const { return m_kind; }

    // Open (or re-focus) a stream in the grid. livePreview=false marks a fixed-length
    // recording (VOD) playback so the tile won't auto-reconnect when it reaches the end.
    void openStream(const zp::ChannelRef &ch, const QString &name,
                    bool ptzCapable, const QUrl &url, bool livePreview = true);
    void closeStream(const zp::ChannelRef &ch);
    void stopAll();
    // Close every channel tile, emitting streamClosed for each (so the platform
    // stops each Play session). Used by the footer "全部关闭" action.
    void closeAll();

    bool contains(const zp::ChannelRef &ch) const;
    int tileCount() const;

    // Maximize a channel into a 1x1 single view. The other panes keep playing
    // (hidden) so a second call restores the previous split layout.
    void setSingleChannel(const zp::ChannelRef &ch);
    // Leave single view and restore the split layout active before maximizing.
    void restoreSplit();
    bool isSingleView() const { return m_maximized; }

    // Focus an existing channel's tile (no playback changes).
    void focusChannel(const zp::ChannelRef &ch);
    // Show a connecting placeholder for a channel before its stream URL arrives.
    void showLoadingPlaceholder(const zp::ChannelRef &ch, const QString &name);
    // Same, but reserved at a specific pane index (drag-to-pane). Evicts any
    // tile already in that pane.
    void showLoadingPlaceholderAt(const zp::ChannelRef &ch, const QString &name,
                                  bool ptzCapable, int index);
    // Mark a channel's tile failed / back to connecting.
    void markFailed(const zp::ChannelRef &ch, const QString &message);
    void markConnecting(const zp::ChannelRef &ch);

    // Grid-wide default video settings (hwdec / subtitles / filters). Stored so
    // newly created tiles inherit them, and pushed to all live tiles now.
    void setVideoSettings(const VideoSettings &settings);
    VideoSettings videoSettings() const { return m_settings; }

    // Tile lookup for window-level actions.
    VideoTile *tileFor(const zp::ChannelRef &ch) const;
    VideoTile *activeTile() const;
    const QVector<VideoTile *> &tiles() const { return m_tiles; }

signals:
    void activeChannelChanged(const zp::ChannelRef &ch, const QString &name, bool ptzCapable);
    // A dropped channel needs its stream URL: the window starts the platform
    // play session; playback then flows back through openStream().
    void streamDropRequested(const zp::ChannelRef &ch, const QString &name, bool ptzCapable);
    void streamClosed(const zp::ChannelRef &ch);
    void retryRequested(const zp::ChannelRef &ch);
    void maximizeRequested(const zp::ChannelRef &ch);
    void layoutChanged(int index);
    void snapshotTaken(const zp::ChannelRef &ch, const QString &path, bool ok);
    // Transient tile status text (control-bar toggles), shown as a toast.
    void tileStatus(const zp::ChannelRef &ch, const QString &text);
    // A tile started/stopped playing (used to gate the PTZ panel).
    void tilePlaybackStateChanged(const zp::ChannelRef &ch, bool playing);

private:
    struct Slot { int row, col, rowSpan, colSpan; };
    static QVector<Slot> slotsFor(Layout kind);

    void rebuildLayout();
    void addTileAt(VideoTile *tile, int index);
    void selectIndex(int index);
    void emitActive();
    int indexOf(const zp::ChannelRef &ch) const;
    int firstEmptyIndex() const;
    int nextEmptyAfter(int index) const;
    int emptyCount() const;
    void focusFirstEmpty();
    void setEmptySlotActive(int index, bool on);
    int slotIndexAt(const QPoint &pos) const;
    void handleDroppedChannels(const QList<DragChannel> &channels, int targetIndex);
    VideoTile *createTile(const zp::ChannelRef &ch, const QString &name, bool ptz);
    void updateEmptyState();
    QWidget *createEmptySlot(int index);   // 空窗格占位（细边框 + 提示）

protected:
    void dragEnterEvent(QDragEnterEvent *e) override;
    void dragMoveEvent(QDragMoveEvent *e) override;
    void dropEvent(QDropEvent *e) override;

    Layout m_kind = L2x2;
    // Temporary single view: the layout to return to, and which tile is shown.
    bool m_maximized = false;
    Layout m_savedKind = L2x2;
    int m_maximizedIndex = -1;
    int m_activeIndex = -1;
    QVector<VideoTile *> m_tiles;
    VideoSettings m_settings;

    QStackedLayout *m_stack = nullptr;
    QWidget *m_gridHost = nullptr;
    QGridLayout *m_grid = nullptr;
    QWidget *m_empty = nullptr;
    QVector<QWidget *> m_emptySlots;   // 与 m_tiles 对齐的空槽占位
};

} // namespace zp

#endif // ZP_VIDEO_GRID_H

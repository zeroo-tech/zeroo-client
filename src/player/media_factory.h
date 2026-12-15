#ifndef ZP_MEDIA_FACTORY_H
#define ZP_MEDIA_FACTORY_H

#include <QString>

namespace zp {

class IMediaPlayer;

// Which concrete engine to use. Only one place decides; UI never names a
// concrete engine class.
enum class MediaBackend {
    Auto,      // probe availability in preference order
    LibMpv     // libmpv: pull + decode + render in one engine
};

namespace media {

// Create a media player for the given backend (Auto picks the best available).
// logTag 是用于区分实例日志的短标识（通道 key）；留空则只用进程内序号。
IMediaPlayer *createPlayer(MediaBackend backend = MediaBackend::Auto,
                           const QString &logTag = QString());

// Resolve Auto to a concrete available backend name.
QString resolveBackendName(MediaBackend backend);

} // namespace media
} // namespace zp

#endif // ZP_MEDIA_FACTORY_H

#pragma once
#include <QUrl>
#include <QFile>
#include <QString>
#include <QDebug>

constexpr const char* kZoomFactorSettingKey        = "view/zoomFactor";
constexpr const char* kPreloadModeSettingKey       = "view/preloadMode";
constexpr const char* kPixelSwapDetectionSettingKey = "view/pixelSwapDetection";
constexpr const char* kFolderRootSettingKey        = "library/rootFolder";
// true: a dropped EPUB opens in a new window while this one already shows a book.
// Read when the drop happens, so a change applies to every open window.
constexpr const char* kDropOpensNewWindowSettingKey = "library/dropOpensNewWindow";

inline QString loadScript(const char* path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        qWarning("loadScript: cannot open \"%s\"", path);
        return {};
    }
    return QString::fromUtf8(f.readAll());
}

inline QUrl makeEpubUrl(const QString& epubPath, const QString& fragment = {}) {
    QUrl url;
    url.setScheme(QStringLiteral("epub"));
    url.setPath(u'/' + epubPath, QUrl::DecodedMode);
    if (!fragment.isEmpty())
        url.setFragment(fragment, QUrl::DecodedMode);
    return url;
}

#include "droppedfiles.h"
#include <QFileInfo>

QString firstDroppedEpub(const QList<QUrl>& urls) {
    for (const QUrl& url : urls) {
        if (!url.isLocalFile()) continue;
        const QFileInfo info(url.toLocalFile());
        if (info.isFile() && info.suffix().compare(QLatin1String("epub"), Qt::CaseInsensitive) == 0)
            return info.absoluteFilePath();
    }
    return {};
}

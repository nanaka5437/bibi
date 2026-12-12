#pragma once
#include <QList>
#include <QString>
#include <QUrl>

// Returns the local path of the first EPUB file among dropped URLs, or an empty
// string when there is none. Folders, remote URLs and other file types are skipped.
QString firstDroppedEpub(const QList<QUrl>& urls);

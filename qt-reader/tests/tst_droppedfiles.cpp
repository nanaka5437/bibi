#include "droppedfiles.h"
#include <QtTest>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>

class TestDroppedFiles : public QObject {
    Q_OBJECT

private:
    QTemporaryDir m_dir;

    QString touch(const QString& name) {
        const QString path = m_dir.filePath(name);
        QFile f(path);
        if (!f.open(QIODevice::WriteOnly)) return {};
        return QFileInfo(path).absoluteFilePath();
    }

private slots:
    void initTestCase() { QVERIFY(m_dir.isValid()); }

    void picksTheFirstEpub() {
        const QString text  = touch("notes.txt");
        const QString first = touch("first.epub");
        const QString later = touch("later.epub");
        QCOMPARE(firstDroppedEpub({QUrl::fromLocalFile(text), QUrl::fromLocalFile(first),
                                   QUrl::fromLocalFile(later)}),
                 first);
    }

    void matchesTheSuffixInAnyCase() {
        const QString path = touch("UPPER.EPUB");
        QCOMPARE(firstDroppedEpub({QUrl::fromLocalFile(path)}), path);
    }

    void handlesNonAsciiNames() {
        const QString path = touch("日本語の本 1.epub");
        QCOMPARE(firstDroppedEpub({QUrl::fromLocalFile(path)}), path);
    }

    void skipsWhatCannotBeOpened() {
        QVERIFY(QDir(m_dir.path()).mkdir("folder.epub"));
        const QList<QUrl> urls = {
            QUrl::fromLocalFile(m_dir.filePath("folder.epub")),   // a folder
            QUrl::fromLocalFile(m_dir.filePath("missing.epub")),  // no such file
            QUrl("https://example.com/book.epub"),                // not local
            QUrl::fromLocalFile(touch("cover.jpg")),
        };
        QVERIFY(firstDroppedEpub(urls).isEmpty());
        QVERIFY(firstDroppedEpub({}).isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestDroppedFiles)
#include "tst_droppedfiles.moc"

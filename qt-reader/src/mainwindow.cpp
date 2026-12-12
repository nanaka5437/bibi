#include "mainwindow.h"
#include "mainwindow_private.h"
#include "epuburlscheme.h"
#include <QWebEngineView>
#include <QWebEngineProfile>
#include <QEvent>
#include <QResizeEvent>
#include <QWheelEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QProcess>
#include "droppedfiles.h"
#include <QCloseEvent>
#include <QApplication>
#include <QMessageBox>
#include <QSplitter>
#include <QSettings>
#include <QTimer>
#include <QTreeWidget>
#include <QFileInfo>
#include <memory>
#include <QStatusBar>

// ── Constructor / Destructor ──────────────────────────────────────────────

MainWindow::MainWindow(QWidget* parent)
    : QMainWindow(parent)
    , m_reader(new EpubReader(this))
    , m_bookmarkManager(new BookmarkManager(this))
    , m_urlScheme(new EpubUrlScheme(this))
    , m_recentFiles(new RecentFiles(this))
{
    setupUi();
    setupMenuBar();
    setupToolBar();
    setupSearchBar();

    setWindowTitle(tr("Bibi Qt Reader"));
    resize(1200, 800);

    QSettings s;
    setZoomFactor(s.value(kZoomFactorSettingKey, 1.0).toDouble(), false);
    setPreloadMode(preloadModeFromIndex(s.value(kPreloadModeSettingKey, 2).toInt()), false);
    m_pixelSwapDetection = s.value(kPixelSwapDetectionSettingKey, true).toBool();
    restoreGeometry(s.value("geometry").toByteArray());
    restoreState(s.value("windowState").toByteArray());
    if (s.contains("splitter"))
        m_splitter->restoreState(s.value("splitter").toByteArray());
}

MainWindow::~MainWindow() {
    // Worker threads use m_reader, which is destroyed with this window's children.
    // closeEvent() normally did this already; it is cheap to repeat.
    cancelSearchAndWait();
    m_prefetchFuture.waitForFinished();

    // The filters dereference the views below.
    qApp->removeEventFilter(this);
    if (m_viewContainer)
        m_viewContainer->removeEventFilter(this);

    // Children are destroyed in creation order, which would delete the
    // QWebEngineProfile before the pages that use it. Qt requires every page
    // to be gone before its profile, so tear down views, then pages, here;
    // the profile is deleted afterwards with the remaining children.
    QWebEngineProfile* profile = m_pageA ? m_pageA->profile() : nullptr;
    for (QWebEngineView** view : {&m_viewA, &m_viewB, &m_viewC}) {
        delete *view;
        *view = nullptr;
    }
    for (EpubWebPage** page : {&m_pageA, &m_pageB, &m_pageC}) {
        delete *page;
        *page = nullptr;
    }
    m_activeView = nullptr;
    m_activePage = nullptr;
    m_nextBuffer = {};
    m_previousBuffer = {};
    m_swapBuffer = nullptr;

    // m_reader is a child created before the profile, so it is destroyed first;
    // detach the scheme handler so no late request can reach a deleted reader.
    if (m_urlScheme) {
        m_urlScheme->setReader(nullptr);
        if (profile)
            profile->removeUrlSchemeHandler(m_urlScheme);
    }
}

void MainWindow::closeEvent(QCloseEvent* event) {
    saveCurrentReadingPosition();
    cancelSearchAndWait();
    m_prefetchFuture.waitForFinished();
    QSettings s;
    s.setValue("geometry",    saveGeometry());
    s.setValue("windowState", saveState());
    s.setValue("splitter",    m_splitter->saveState());
    event->accept();
}

// ── Event filter ─────────────────────────────────────────────────────────

bool MainWindow::eventFilter(QObject* obj, QEvent* event) {
    if (obj == qApp &&
        (event->type() == QEvent::ApplicationPaletteChange ||
         event->type() == QEvent::PaletteChange)) {
        updatePageBackgroundColor();
    }

    // EPUB files dropped anywhere on the window, the reader views included. The
    // filter sits on qApp, so it sees the drag before QWebEngineView handles it.
    if (event->type() == QEvent::DragEnter || event->type() == QEvent::DragMove ||
        event->type() == QEvent::Drop) {
        auto* widget = qobject_cast<QWidget*>(obj);
        auto* drop = static_cast<QDropEvent*>(event);
        if (widget && widget->window() == this && drop->mimeData()->hasUrls()) {
            const QString path = firstDroppedEpub(drop->mimeData()->urls());
            if (path.isEmpty()) {
                // Files, but no EPUB: show the "not allowed" cursor instead of
                // letting the reader view take them.
                if (event->type() != QEvent::Drop) drop->ignore();
                return true;
            }
            drop->setDropAction(Qt::CopyAction);
            drop->accept();
            if (event->type() == QEvent::Drop) {
                // Open after the drop returns: on Windows the drag source (Explorer)
                // waits until it does, and opening can show a modal error dialog.
                QTimer::singleShot(0, this, [this, path] { openDroppedEpub(path); });
            }
            return true;
        }
    }

    if (event->type() == QEvent::Wheel) {
        auto* we = static_cast<QWheelEvent*>(event);
        if (we->modifiers() & Qt::ControlModifier) {
            QObject* p = obj;
            while (p) {
                if (p == m_viewA || p == m_viewB || p == m_viewC) {
                    applyCtrlWheelZoom(we->angleDelta().y());
                    return true;
                }
                p = p->parent();
            }
        }
    }
    if (obj == m_viewContainer && event->type() == QEvent::Resize) {
        const QSize s = m_viewContainer->size();
        m_viewA->setGeometry(0, 0, s.width(), s.height());
        m_viewB->setGeometry(0, 0, s.width(), s.height());
        m_viewC->setGeometry(0, 0, s.width(), s.height());
    }
    return QMainWindow::eventFilter(obj, event);
}

// ── EPUB Loading ──────────────────────────────────────────────────────────

void MainWindow::openDroppedEpub(const QString& path) {
    const bool newWindow = QSettings().value(kDropOpensNewWindowSettingKey, false).toBool();
    // An empty window takes the book itself, whatever the setting.
    if (!newWindow || !m_reader || !m_reader->isOpen()) {
        activateWindow();
        openEpub(path);
        return;
    }

    // A new window is a new process, as when an .epub is opened from the file
    // manager: each window keeps its own WebEngine profile and book, and the
    // bookmark storage already copes with several instances.
    QString program = QCoreApplication::applicationFilePath();
#ifdef Q_OS_LINUX
    // Inside an AppImage the binary lives in a mount that goes away with this
    // process; start the AppImage itself.
    const QString appImage = qEnvironmentVariable("APPIMAGE");
    if (!appImage.isEmpty()) program = appImage;
#endif
    if (!QProcess::startDetached(program, {path}))
        statusBar()->showMessage(tr("新しいウィンドウを開けませんでした"), 5000);
}

void MainWindow::openEpub(const QString& path) {
    // Bookmarks and reading positions are keyed by this path, so every entry
    // point (command line, dialog, recent files, folder tab) must agree on it.
    const QString filePath = normalizedEpubPath(path);
    saveCurrentReadingPosition();
    // Background workers read m_reader's spine/TOC; open() clears them, so both must be idle.
    cancelSearchAndWait();
    m_prefetchFuture.waitForFinished();
    auto nextReader = std::make_unique<EpubReader>(this);
    if (!nextReader->open(filePath)) {
        QMessageBox::critical(this, tr("エラー"),
            tr("EPUBファイルを開けませんでした:\n%1\n\n原因: %2")
            .arg(filePath, nextReader->lastError()));
        return;
    }
    EpubReader* oldReader = m_reader;
    m_reader = nextReader.release();
    m_urlScheme->setReader(m_reader);
    // Emitted from the IO / prefetch threads too; the receiver context makes it queued.
    connect(m_reader, &EpubReader::entryRejected, this,
            [this](const QString& epubPath, const QString& reason) {
        statusBar()->showMessage(
            tr("「%1」を表示できません: %2").arg(QFileInfo(epubPath).fileName(), reason), 10000);
    });
    if (oldReader) {
        oldReader->close();
        oldReader->deleteLater();
    }
    m_recentFiles->addFile(filePath);
    if (!m_folderRootConfigured)
        setFolderRoot(QFileInfo(filePath).absolutePath());
    QTimer::singleShot(0, this, [this, filePath] {
        selectFolderFile(filePath);
    });

    m_urlScheme->setReader(m_reader);
    m_currentChapter = -1;
    m_activeChapter = -1;
    m_currentScrollPosition = 0.0;
    invalidatePreloads();

    m_hrefIndex.clear();
    for (int i = 0; i < m_reader->chapterCount(); ++i)
        m_hrefIndex.insert(m_reader->chapter(i).href, i);

    // Clear search state so stale results from the previous book are not shown.
    // closeSearchBar() resets all search fields and hides the bar if visible.
    closeSearchBar();

    ++m_bookGeneration;
    ++m_swapGeneration;
    m_isRtl = (m_reader->metadata().pageProgressionDirection == "rtl");

    if (m_isRtl) {
        m_leftAct->setText(tr("◀ 次へ"));
        m_leftAct->setToolTip(tr("次のページ（←）"));
        m_rightAct->setText(tr("前へ ▶"));
        m_rightAct->setToolTip(tr("前のページ（→）"));
    } else {
        m_leftAct->setText(tr("◀ 前へ"));
        m_leftAct->setToolTip(tr("前のページ（←）"));
        m_rightAct->setText(tr("次へ ▶"));
        m_rightAct->setToolTip(tr("次のページ（→）"));
    }

    m_tocTree->clear();
    populateToc(m_reader->toc());
    m_tocTree->expandAll();
    refreshBookmarkList();

    updateWindowTitle();
    updateNavigationActions();

    ReadingPosition pos;
    if (m_reader->chapterCount() > 0 &&
        m_bookmarkManager->readingPositionForEpub(m_reader->filePath(), &pos) &&
        pos.chapterIndex >= 0 && pos.chapterIndex < m_reader->chapterCount()) {
        jumpToReadingPosition(pos);
        statusBar()->showMessage(tr("前回の位置から再開しました"), 1500);
    } else if (m_reader->chapterCount() > 0) {
        goToChapter(0);
    }
}

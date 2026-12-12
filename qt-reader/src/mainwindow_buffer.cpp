#include "mainwindow.h"
#include "mainwindow_private.h"
#include <QtConcurrent/QtConcurrent>
#include <QWebEngineView>
#include <QWebEnginePage>
#include <QImage>
#include <QTimer>
#include <QPointer>
#include <QUrl>
#include <QPalette>
#include <QSettings>
#include <QStatusBar>

void MainWindow::handleLoadFinished(QWebEngineView* view, bool ok, const QUrl& loadedUrl) {
    BufferedView* buf = nullptr;
    if (view == m_nextBuffer.view)          buf = &m_nextBuffer;
    else if (view == m_previousBuffer.view) buf = &m_previousBuffer;

    // Ignore stale/aborted loadFinished notifications from a previous URL or book
    if (buf) {
        if (buf->chapter.chapterIndex < 0 ||
            buf->chapter.bookGeneration != m_bookGeneration) {
            return;
        }
        // Compare the load that finished, not view->url(): when loadBufferedChapter()
        // goes through about:blank to force a reload, the aborted about:blank load
        // reports failure after view->url() already shows the chapter, and must not
        // be taken for a failure of the chapter itself.
        if (!buf->chapter.expectedUrl.isEmpty() &&
            loadedUrl.path(QUrl::FullyDecoded) != buf->chapter.expectedUrl.path(QUrl::FullyDecoded)) {
            return;
        }
    }

    if (!ok) {
        if (buf && buf->chapter.forNavigation) {
            m_swapCheckTimer->stop();
            if (m_swapBuffer == buf)
                m_swapBuffer = nullptr;
            // Restore the chapter index that goToChapter()/goToHref() had already advanced.
            if (m_activeChapter >= 0)
                m_currentChapter = m_activeChapter;
            m_swapFromChapter = -1;
            m_swapToChapter   = -1;
            // The action belonged to the failed navigation; leaving it set would
            // block refreshPreloads() and fire on an unrelated later swap.
            m_postSwapAction = nullptr;
            buf->chapter = {};
            updateNavigationActions();
            updateStatus();
            statusBar()->showMessage(tr("ページの読み込みに失敗しました"), 3000);
            QTimer::singleShot(0, this, &MainWindow::refreshPreloads);
        }
        return;
    }
    setViewLoaded(view, true);

    applyZoomToView(view);

    view->page()->runJavaScript(loadScript(":/scripts/bibi_ellipsis.js"));
    view->page()->runJavaScript(loadScript(":/scripts/bibi_reading_insets.js"));
    auto* epubPage = qobject_cast<EpubWebPage*>(view->page());
    const QString token = epubPage ? epubPage->consoleToken() : QString{};

    view->page()->runJavaScript(loadScript(":/scripts/bibi_position_reporter.js").arg(token));

    const int isRtl                    = m_isRtl ? 1 : 0;
    const int scrollToEnd              = scrollToEndForView(view) ? 1 : 0;
    const int alignImageOnlyInitialRight = alignImageOnlyInitialRightForView(view) ? 1 : 0;
    const int alignImageOnlyInitialLeft  = alignImageOnlyInitialLeftForView(view) ? 1 : 0;
    view->page()->runJavaScript(
        loadScript(":/scripts/bibi_page_ready.js")
            .arg(isRtl).arg(scrollToEnd)
            .arg(alignImageOnlyInitialRight).arg(alignImageOnlyInitialLeft)
            .arg(token));

    const int sign = m_isRtl ? -1 : 1;
    view->page()->runJavaScript(loadScript(":/scripts/bibi_wheel.js").arg(sign).arg(token));

    const int rtl = m_isRtl ? 1 : 0;
    view->page()->runJavaScript(loadScript(":/scripts/bibi_keyboard.js").arg(rtl).arg(token));

    view->page()->runJavaScript(loadScript(":/scripts/bibi_drag.js"));

    // Skip if a prefetch is already running: overwriting the future would orphan it,
    // making waitForFinished() in openEpub() unable to wait for it → data race on m_spine.
    if (!m_prefetchFuture.isRunning()) {
        const int cur      = m_currentChapter;
        EpubReader* reader = m_reader;
        m_prefetchFuture = QtConcurrent::run([reader, cur]() {
            reader->prefetchChapter(cur + 1);
            reader->prefetchChapter(cur - 1);
        });
    }
}

void MainWindow::scheduleSwap() {
    m_swapCheckCount = 0;
    m_swapCheckTimer->start();
}

void MainWindow::trySwap() {
    if (!m_swapBuffer || !m_swapBuffer->view) {
        m_swapCheckTimer->stop();
        return;
    }

    if (!m_pixelSwapDetection) {
        m_swapCheckTimer->stop();
        performSwap();
        return;
    }

    QImage img = m_swapBuffer->view->grab().toImage();

    bool hasContent = false;
    if (!img.isNull() && img.width() > 0 && img.height() > 0) {
        const QRgb ref = img.pixel(0, 0);
        const int  xStep = qMax(1, img.width()  / 12);
        const int  yStep = qMax(1, img.height() / 12);
        for (int y = 0; y < img.height() && !hasContent; y += yStep)
            for (int x = 0; x < img.width() && !hasContent; x += xStep)
                if (img.pixel(x, y) != ref) hasContent = true;
    }

    if (hasContent || ++m_swapCheckCount >= kMaxSwapChecks) {
        m_swapCheckTimer->stop();
        performSwap();
    }
}

void MainWindow::performSwap() {
    if (!m_swapBuffer || !m_swapBuffer->view || !m_swapBuffer->page) return;

    promoteBuffer(*m_swapBuffer);
    m_swapBuffer = nullptr;
    m_swapFromChapter = -1;
    m_swapToChapter = -1;

    if (m_postSwapAction) {
        auto action = std::move(m_postSwapAction);
        m_postSwapAction = nullptr;
        const quint64 swapGen = m_swapGeneration;
        const quint64 bookGen = m_bookGeneration;
        const int expectedChapter = m_activeChapter;
        QPointer<EpubWebPage> expectedPage(m_activePage);
        QTimer::singleShot(0, this, [this, action, swapGen, bookGen, expectedChapter, expectedPage]() {
            if (m_swapGeneration != swapGen || m_bookGeneration != bookGen ||
                m_activeChapter != expectedChapter || !expectedPage || m_activePage != expectedPage) {
                return;
            }
            action();
        });
    }

    QTimer::singleShot(0, this, &MainWindow::refreshPreloads);
}

void MainWindow::loadBufferedChapter(BufferedView& buffer, int index, bool scrollToEnd, bool forNavigation,
                                     bool alignImageOnlyInitialRight, bool alignImageOnlyInitialLeft) {
    if (!m_reader->isOpen()) return;
    if (index < 0 || index >= m_reader->chapterCount()) return;

    m_swapCheckTimer->stop();
    const quint64 gen = ++m_loadGeneration;
    EpubChapter ch = m_reader->chapter(index);
    const QUrl targetUrl = makeEpubUrl(ch.href);

    buffer.chapter.chapterIndex = index;
    buffer.chapter.ready = false;
    buffer.chapter.forNavigation = forNavigation;
    buffer.chapter.scrollToEnd = scrollToEnd;
    buffer.chapter.alignImageOnlyInitialRight = alignImageOnlyInitialRight;
    buffer.chapter.alignImageOnlyInitialLeft = alignImageOnlyInitialLeft;
    buffer.chapter.bookGeneration = m_bookGeneration;
    buffer.chapter.loadGeneration = gen;
    buffer.chapter.expectedUrl = targetUrl;
    if (buffer.page) {
        buffer.page->setProperty("bibiLoadGen", gen);
        buffer.page->setProperty("bibiBookGen", m_bookGeneration);
    }

    setViewLoaded(buffer.view, false);
    if (buffer.view->url().path(QUrl::FullyDecoded) == targetUrl.path(QUrl::FullyDecoded))
        buffer.view->setUrl(QUrl(QStringLiteral("about:blank")));
    buffer.view->setUrl(targetUrl);
}

int MainWindow::nextReadingChapterIndex() const {
    if (!m_reader->isOpen() || m_currentChapter < 0) return -1;
    const int next = m_currentChapter + 1;
    return (next >= 0 && next < m_reader->chapterCount()) ? next : -1;
}

int MainWindow::previousReadingChapterIndex() const {
    if (!m_reader->isOpen() || m_currentChapter < 0) return -1;
    const int previous = m_currentChapter - 1;
    return (previous >= 0 && previous < m_reader->chapterCount()) ? previous : -1;
}

void MainWindow::refreshPreloads() {
    if (m_preloadMode == PreloadMode::None) return;
    if (!m_reader->isOpen() || m_postSwapAction) return;
    if (m_swapBuffer || (m_swapCheckTimer && m_swapCheckTimer->isActive())) return;
    if (m_nextBuffer.chapter.forNavigation || m_previousBuffer.chapter.forNavigation) return;

    const int next = nextReadingChapterIndex();
    if (next >= 0 &&
        !(m_nextBuffer.chapter.chapterIndex == next && !m_nextBuffer.chapter.forNavigation)) {
        loadBufferedChapter(m_nextBuffer, next, false, false, true, false);
    }

    if (m_preloadMode != PreloadMode::NextAndPrevious) return;

    const int previous = previousReadingChapterIndex();
    if (previous >= 0 &&
        !(m_previousBuffer.chapter.chapterIndex == previous && !m_previousBuffer.chapter.forNavigation)) {
        loadBufferedChapter(m_previousBuffer, previous, true, false, false, true);
    }
}

void MainWindow::invalidatePreloads() {
    if (m_swapCheckTimer)
        m_swapCheckTimer->stop();
    // A pending swap is abandoned here, so its follow-up action must go too.
    m_postSwapAction = nullptr;
    m_nextBuffer.chapter = {};
    m_previousBuffer.chapter = {};
    m_swapBuffer = nullptr;
}

bool MainWindow::bufferedChapterMatches(const BufferedView& buffer, int index, bool scrollToEnd) const {
    return buffer.chapter.chapterIndex == index &&
           buffer.chapter.scrollToEnd == scrollToEnd;
}

MainWindow::BufferedView* MainWindow::bufferForPage(EpubWebPage* page) {
    if (m_nextBuffer.page == page) return &m_nextBuffer;
    if (m_previousBuffer.page == page) return &m_previousBuffer;
    return nullptr;
}

const MainWindow::BufferedView* MainWindow::bufferForPage(EpubWebPage* page) const {
    if (m_nextBuffer.page == page) return &m_nextBuffer;
    if (m_previousBuffer.page == page) return &m_previousBuffer;
    return nullptr;
}

bool MainWindow::scrollToEndForView(QWebEngineView* view) const {
    if (view && view->page() == m_nextBuffer.page)
        return m_nextBuffer.chapter.scrollToEnd;
    if (view && view->page() == m_previousBuffer.page)
        return m_previousBuffer.chapter.scrollToEnd;
    return false;
}

bool MainWindow::alignImageOnlyInitialRightForView(QWebEngineView* view) const {
    if (view && view->page() == m_nextBuffer.page)
        return m_nextBuffer.chapter.alignImageOnlyInitialRight;
    if (view && view->page() == m_previousBuffer.page)
        return m_previousBuffer.chapter.alignImageOnlyInitialRight;
    return false;
}

bool MainWindow::alignImageOnlyInitialLeftForView(QWebEngineView* view) const {
    if (view && view->page() == m_nextBuffer.page)
        return m_nextBuffer.chapter.alignImageOnlyInitialLeft;
    if (view && view->page() == m_previousBuffer.page)
        return m_previousBuffer.chapter.alignImageOnlyInitialLeft;
    return false;
}

void MainWindow::promoteBuffer(BufferedView& buffer) {
    QWebEngineView* oldActiveView = m_activeView;
    EpubWebPage* oldActivePage = m_activePage;
    // Only sequential moves keep the old view as a neighbour buffer, labelled with
    // the chapter it actually displays.
    const int oldChapter = m_swapFromChapter >= 0 ? m_activeChapter : -1;
    const int targetChapter = buffer.chapter.chapterIndex;

    buffer.view->raise();
    buffer.view->setFocus();
    m_activeView = buffer.view;
    m_activePage = buffer.page;
    m_activeChapter = targetChapter;

    const bool movedNext = oldChapter >= 0 && targetChapter == oldChapter + 1;
    const bool movedPrevious = oldChapter >= 0 && targetChapter == oldChapter - 1;

    if (&buffer == &m_nextBuffer) {
        QWebEngineView* spareView = m_previousBuffer.view;
        EpubWebPage* sparePage = m_previousBuffer.page;
        if (movedNext) {
            m_previousBuffer.view = oldActiveView;
            m_previousBuffer.page = oldActivePage;
            m_previousBuffer.chapter = {};
            m_nextBuffer.view = spareView;
            m_nextBuffer.page = sparePage;
            m_nextBuffer.chapter = {};
        } else {
            m_nextBuffer.view = oldActiveView;
            m_nextBuffer.page = oldActivePage;
            m_nextBuffer.chapter = {};
            m_previousBuffer.view = spareView;
            m_previousBuffer.page = sparePage;
            m_previousBuffer.chapter = {};
        }
    } else {
        QWebEngineView* spareView = m_nextBuffer.view;
        EpubWebPage* sparePage = m_nextBuffer.page;
        if (movedPrevious) {
            m_nextBuffer.view = oldActiveView;
            m_nextBuffer.page = oldActivePage;
            m_nextBuffer.chapter = {};
            m_previousBuffer.view = spareView;
            m_previousBuffer.page = sparePage;
            m_previousBuffer.chapter = {};
        } else {
            m_previousBuffer.view = oldActiveView;
            m_previousBuffer.page = oldActivePage;
            m_previousBuffer.chapter = {};
            m_nextBuffer.view = spareView;
            m_nextBuffer.page = sparePage;
            m_nextBuffer.chapter = {};
        }
    }
}

void MainWindow::setViewLoaded(QWebEngineView* view, bool loaded) {
    if (!view) return;
    if (loaded)
        m_loadedViews.insert(view);
    else
        m_loadedViews.remove(view);
    updatePageBackgroundColor();
}

void MainWindow::applyZoomToView(QWebEngineView* view) {
    if (!view || !view->page()) return;
    if (qAbs(view->zoomFactor() - 1.0) > 1e-6)
        view->setZoomFactor(1.0);
    const QString js = loadScript(":/scripts/bibi_zoom.js").arg(m_zoomFactor);
    view->page()->runJavaScript(js);
}

void MainWindow::applyZoomToViews() {
    applyZoomToView(m_activeView);
    applyZoomToView(m_nextBuffer.view);
    applyZoomToView(m_previousBuffer.view);
}

void MainWindow::showSidePanel(QWidget* tab) {
    if (!m_sideTabs) return;
    if (m_toggleSidePanelAct)
        m_toggleSidePanelAct->setChecked(true);
    else
        m_sideTabs->setVisible(true);
    if (tab)
        m_sideTabs->setCurrentWidget(tab);
}

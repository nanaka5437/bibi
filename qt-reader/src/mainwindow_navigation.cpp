#include "mainwindow.h"
#include "mainwindow_private.h"
#include <QWebEngineView>
#include <QUrl>
#include <QTimer>

void MainWindow::goToChapter(int index, bool scrollToEnd) {
    if (!m_reader->isOpen()) return;
    if (index < 0 || index >= m_reader->chapterCount()) return;

    // Any follow-up from an earlier navigation targets a different page; callers
    // that need one set it after this returns.
    m_postSwapAction = nullptr;
    ++m_swapGeneration;

    // m_currentChapter may already point at a chapter that is still loading;
    // the swap bookkeeping must be based on what the active view really shows.
    const int fromChapter = m_activeChapter;
    m_currentChapter = index;
    m_currentScrollPosition = scrollToEnd ? 1.0 : 0.0;

    BufferedView* matched = nullptr;
    if (bufferedChapterMatches(m_nextBuffer, index, scrollToEnd))
        matched = &m_nextBuffer;
    else if (bufferedChapterMatches(m_previousBuffer, index, scrollToEnd))
        matched = &m_previousBuffer;

    m_swapFromChapter = fromChapter;
    m_swapToChapter = index;

    if (matched) {
        matched->chapter.forNavigation = true;
        m_swapBuffer = matched;
        if (matched->chapter.ready)
            scheduleSwap();
    } else {
        invalidatePreloads();
        const bool movingPrevious = fromChapter >= 0 && index == fromChapter - 1;
        loadBufferedChapter(m_nextBuffer, index, scrollToEnd, true, !movingPrevious, movingPrevious);
        m_swapBuffer = &m_nextBuffer;
    }
    updateNavigationActions();
    updateStatus();
}

void MainWindow::goToHref(const QString& href) {
    QString path = href.section('#', 0, 0);
    QString frag = href.section('#', 1);

    int idx = hrefToChapterIndex(path);
    if (idx < 0) return;

    EpubChapter ch = m_reader->chapter(idx);
    const QUrl url = makeEpubUrl(ch.href, frag);

    // Same-chapter fragment navigation: scroll immediately in the active view
    // instead of reloading in a background buffer (where Chromium skips loadFinished).
    if (idx == m_activeChapter && m_activeView && m_activePage) {
        m_postSwapAction = nullptr;
        ++m_swapGeneration;
        m_currentChapter = idx;
        if (frag.isEmpty()) {
            m_currentScrollPosition = 0.0;
            m_activePage->runJavaScript(QStringLiteral("window.scrollTo(0, 0);"));
        } else {
            m_activeView->setUrl(url);
        }
        updateNavigationActions();
        updateStatus();
        return;
    }

    m_currentChapter = idx;
    m_currentScrollPosition = 0.0;
    invalidatePreloads();
    ++m_swapGeneration;
    const quint64 gen = ++m_loadGeneration;
    m_swapBuffer = &m_nextBuffer;
    m_swapFromChapter = -1;
    m_swapToChapter = idx;
    m_nextBuffer.chapter.chapterIndex = idx;
    m_nextBuffer.chapter.ready = false;
    m_nextBuffer.chapter.forNavigation = true;
    m_nextBuffer.chapter.scrollToEnd = false;
    m_nextBuffer.chapter.alignImageOnlyInitialRight = true;
    m_nextBuffer.chapter.alignImageOnlyInitialLeft = false;
    m_nextBuffer.chapter.bookGeneration = m_bookGeneration;
    m_nextBuffer.chapter.loadGeneration = gen;
    m_nextBuffer.chapter.expectedUrl = url;
    m_nextBuffer.page->setProperty("bibiLoadGen", gen);
    m_nextBuffer.page->setProperty("bibiBookGen", m_bookGeneration);
    setViewLoaded(m_nextBuffer.view, false);
    // Avoid Chromium skipping loadFinished when the buffer already holds the same document
    if (m_nextBuffer.view->url().path(QUrl::FullyDecoded) == url.path(QUrl::FullyDecoded))
        m_nextBuffer.view->setUrl(QUrl(QStringLiteral("about:blank")));
    m_nextBuffer.view->setUrl(url);

    updateNavigationActions();
    updateStatus();
}

int MainWindow::hrefToChapterIndex(const QString& path) const {
    return m_hrefIndex.value(path, -1);
}

void MainWindow::goToCover() {
    if (!m_reader->isOpen() || m_reader->chapterCount() <= 0) return;
    goToChapter(0, false);
}

void MainWindow::goToBookEnd() {
    if (!m_reader->isOpen() || m_reader->chapterCount() <= 0) return;
    goToChapter(m_reader->chapterCount() - 1, true);
}

void MainWindow::nextChapter(bool scrollToEnd) {
    if (m_currentChapter + 1 < m_reader->chapterCount()) {
        goToChapter(m_currentChapter + 1, scrollToEnd);
    }
}

void MainWindow::prevChapter(bool scrollToEnd) {
    if (m_currentChapter > 0) {
        goToChapter(m_currentChapter - 1, scrollToEnd);
    }
}

void MainWindow::onLeftKey()  { if (m_isRtl) nextChapter(); else prevChapter(); }
void MainWindow::onRightKey() { if (m_isRtl) prevChapter(); else nextChapter(); }

void MainWindow::onNavLeft() {
    if (m_isRtl) nextChapter(false);
    else         prevChapter(true);
}
void MainWindow::onNavRight() {
    if (m_isRtl) prevChapter(true);
    else         nextChapter(false);
}

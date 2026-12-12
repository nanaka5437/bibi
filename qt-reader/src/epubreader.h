#pragma once
#include <QObject>
#include <QByteArray>
#include <QString>
#include <QList>
#include <QMap>
#include <QHash>
#include <QSet>
#include <QMutex>
#include <list>
#include <atomic>

struct NavPoint {
    QString label;
    QString src;   // epub-root-relative path, may include #fragment
    QList<NavPoint> children;
};

struct EpubMetadata {
    QString title;
    QString creator;
    QString language;
    QString identifier;
    QString publisher;
    QString pageProgressionDirection; // ltr, rtl, default
};

struct EpubChapter {
    QString href;       // epub-root-relative path
    QString mediaType;
    bool    linear = true;
};

class EpubReader : public QObject {
    Q_OBJECT
public:
    explicit EpubReader(QObject* parent = nullptr);
    ~EpubReader();

    bool open(const QString& filePath);
    void close();
    bool isOpen() const;

    QString       filePath() const;
    QString       lastError() const;
    EpubMetadata  metadata() const;
    QList<NavPoint> toc() const;
    int           chapterCount() const;
    EpubChapter   chapter(int index) const;

    QByteArray fileData(const QString& epubPath) const;
    QString    mimeTypeForPath(const QString& epubPath) const;

    // 前後チャプターのリソースをバックグラウンドで先読みしキャッシュに格納する
    void prefetchChapter(int index) const;

    struct SearchResult {
        int     chapterIndex;
        int     occurrenceIndex = 0;
        // 一致位置（searchableText() が返すテキスト上の UTF-16 オフセット）
        int     matchStart  = 0;
        int     matchLength = 0;
        QString chapterTitle;
        QString context;
        QString href;
    };
    // cancel が true になると途中で打ち切り、それまでの結果を返す
    QList<SearchResult> search(const QString& query,
                               const std::atomic<bool>* cancel = nullptr) const;

    // 検索対象となるチャプター本文の正規化テキスト。
    // scripts/bibi_search_highlight.js が DOM から同じ規則で同じ文字列を組み立てる。
    static QString searchableText(const QString& html);

    // ZIP 爆弾対策。1エントリの展開後サイズの上限と、展開後に極端に膨らむエントリの判定。
    // 画像や動画はほとんど圧縮が効かないので、圧縮率の判定で正常な本が止まることはまずない。
    static constexpr quint64 kMaxEntrySize        = 256ULL * 1024 * 1024;
    static constexpr quint64 kRatioCheckMinSize   = 32ULL * 1024 * 1024;
    static constexpr quint64 kMaxCompressionRatio = 100;
    // 展開後 uncompressed バイト・ZIP 上の格納 compressed バイトのエントリを拒否する理由（問題なければ空）
    static QString entrySizeRejection(quint64 uncompressed, quint64 compressed);

signals:
    // fileData() が上限を超えたエントリを拒否した。同じパスは本を開き直すまで1回だけ。
    // 先読みのワーカースレッドからも発行される。
    void entryRejected(const QString& epubPath, const QString& reason);

private:
    void reportRejection(const QString& epubPath, const QString& reason) const;

    bool parseContainer();
    bool parseOpf(const QString& opfPath);
    bool parseTocNcx(const QString& ncxPath);
    bool parseNavXhtml(const QString& navPath);

    QList<NavPoint> parseNavList(const class QDomElement& olEl,
                                 const QString& baseDir,
                                 const QString& selfPath = {}) const;

    static QString resolvePath(const QString& baseDir, const QString& rel);

    QString         m_filePath;
    QString         m_lastError;
    EpubMetadata    m_metadata;
    QList<NavPoint> m_toc;
    QList<EpubChapter> m_spine;
    QMap<QString, QString> m_idToHref;   // manifest id -> epub-root-relative href
    QMap<QString, QString> m_mimeTypes;  // epub-root-relative href -> mediaType
    QString         m_opfDir;

    // LRU キャッシュ（100MB上限、超過時は最古エントリから追い出す）
    using LruList = std::list<std::pair<QString, QByteArray>>;
    mutable LruList                            m_lruList;   // front = 最近使用
    mutable QHash<QString, LruList::iterator>  m_lruIndex;  // key → リスト位置
    mutable QMutex                             m_cacheLock;
    mutable qint64                             m_cacheBytes = 0;
    mutable QSet<QString>                      m_rejectedEntries; // m_cacheLock で保護
    mutable QMutex                             m_mimeLock;  // protects m_mimeTypes (IO thread)
    static constexpr qint64                    kCacheLimit  = 100LL * 1024 * 1024;

    struct ZipImpl;
    ZipImpl* m_zip = nullptr;
};

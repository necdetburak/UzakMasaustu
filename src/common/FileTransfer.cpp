#include "FileTransfer.h"
#include "MessageChannel.h"

#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStandardPaths>

namespace {
constexpr qint64 ChunkSize = 64 * 1024;
constexpr qint64 MaxPendingForFiles = 512 * 1024;

QString sanitizeFileName(const QString &name)
{
    QString n = QFileInfo(name).fileName();
    static const QRegularExpression bad(QStringLiteral(R"([<>:"/\\|?*\x00-\x1F])"));
    n.replace(bad, QStringLiteral("_"));
    while (n.endsWith(QLatin1Char('.')) || n.endsWith(QLatin1Char(' ')))
        n.chop(1);
    if (n.isEmpty() || n == QLatin1String(".."))
        n = QStringLiteral("file");
    // Avoid Windows reserved device names (CON, NUL, COM1...).
    static const QRegularExpression reserved(QStringLiteral(R"(^(CON|PRN|AUX|NUL|COM\d|LPT\d)(\..*)?$)"),
                                             QRegularExpression::CaseInsensitiveOption);
    if (reserved.match(n).hasMatch())
        n.prepend(QLatin1Char('_'));
    return n.left(200);
}

QString uniquePath(const QString &dir, const QString &name)
{
    QString path = dir + QLatin1Char('/') + name;
    if (!QFileInfo::exists(path))
        return path;
    const QFileInfo fi(name);
    const QString base = fi.completeBaseName();
    const QString suffix = fi.suffix().isEmpty() ? QString() : QLatin1Char('.') + fi.suffix();
    for (int i = 1;; ++i) {
        path = QStringLiteral("%1/%2 (%3)%4").arg(dir, base).arg(i).arg(suffix);
        if (!QFileInfo::exists(path))
            return path;
    }
}
} // namespace

FileTransfer::FileTransfer(QObject *parent)
    : QObject(parent)
{
    m_notifyTimer.setSingleShot(true);
    m_notifyTimer.setInterval(150);
    connect(&m_notifyTimer, &QTimer::timeout, this, &FileTransfer::itemsChanged);
}

FileTransfer::~FileTransfer()
{
    detach();
}

void FileTransfer::attach(MessageChannel *channel)
{
    QPointer<MessageChannel> guard(channel);
    attach(Link{[guard](proto::Msg t, const QByteArray &p) {
                    if (guard)
                        guard->send(t, p);
                },
                [guard] { return guard ? guard->pendingBytes() : qint64(0); }});
}

void FileTransfer::attach(const Link &link)
{
    detach();
    m_link = link;
    m_attached = true;
    emit availableChanged();
}

void FileTransfer::detach()
{
    const bool had = m_attached;
    m_attached = false;
    m_link = {};
    for (auto &item : m_items) {
        if (item->state == Queued || item->state == Running)
            fail(*item, tr("Connection closed"));
    }
    if (had) {
        emit availableChanged();
        markDirty();
    }
}

QString FileTransfer::downloadFolder() const
{
    return QStandardPaths::writableLocation(QStandardPaths::DownloadLocation) + QStringLiteral("/UzakMasaustu");
}

QVariantList FileTransfer::items() const
{
    QVariantList list;
    for (const auto &it : m_items) {
        list << QVariantMap{{QStringLiteral("name"), it->name},
                            {QStringLiteral("direction"), int(it->direction)},
                            {QStringLiteral("size"), it->size},
                            {QStringLiteral("transferred"), it->transferred},
                            {QStringLiteral("progress"), it->size > 0 ? double(it->transferred) / double(it->size)
                                                                      : (it->state == Done ? 1.0 : 0.0)},
                            {QStringLiteral("state"), int(it->state)},
                            {QStringLiteral("error"), it->error},
                            {QStringLiteral("path"), it->path}};
    }
    return list;
}

void FileTransfer::sendFiles(const QList<QUrl> &urls)
{
    for (const QUrl &url : urls) {
        const QString path = url.isLocalFile() ? url.toLocalFile() : url.toString();
        const QFileInfo fi(path);
        if (!fi.isFile())
            continue;
        auto item = std::make_unique<Item>();
        item->id = m_nextId++;
        item->direction = Outgoing;
        item->name = fi.fileName();
        item->path = fi.absoluteFilePath();
        item->size = fi.size();
        if (!m_attached)
            fail(*item, tr("Not connected"));
        m_items.push_back(std::move(item));
    }
    markDirty();
    pump();
}

void FileTransfer::openDownloadFolder() const
{
    QDir().mkpath(downloadFolder());
    QDesktopServices::openUrl(QUrl::fromLocalFile(downloadFolder()));
}

void FileTransfer::clearFinished()
{
    std::erase_if(m_items, [](const std::unique_ptr<Item> &it) { return it->state == Done || it->state == Failed; });
    emit itemsChanged();
}

FileTransfer::Item *FileTransfer::findIncoming(quint32 remoteId)
{
    for (auto &it : m_items) {
        if (it->direction == Incoming && it->id == remoteId && it->state == Running)
            return it.get();
    }
    return nullptr;
}

FileTransfer::Item *FileTransfer::currentOutgoing()
{
    for (auto &it : m_items) {
        if (it->direction == Outgoing && (it->state == Running || it->state == Queued))
            return it.get();
    }
    return nullptr;
}

void FileTransfer::fail(Item &item, const QString &error)
{
    item.state = Failed;
    item.error = error;
    if (item.file) {
        item.file->close();
        if (item.direction == Incoming)
            item.file->remove();
        item.file.reset();
    }
    markDirty();
}

void FileTransfer::markDirty()
{
    if (!m_notifyTimer.isActive())
        m_notifyTimer.start();
}

void FileTransfer::pump()
{
    while (m_attached && m_link.pendingBytes() < MaxPendingForFiles) {
        Item *item = currentOutgoing();
        if (!item)
            return;
        if (item->state == Queued) {
            item->file = std::make_unique<QFile>(item->path);
            if (!item->file->open(QIODevice::ReadOnly)) {
                fail(*item, item->file->errorString());
                continue;
            }
            item->state = Running;
            m_link.send(proto::Msg::FileBegin, proto::pack(item->id, item->name, item->size));
            markDirty();
        }
        const QByteArray chunk = item->file->read(ChunkSize);
        if (!chunk.isEmpty()) {
            m_link.send(proto::Msg::FileChunk, proto::pack(item->id, chunk));
            item->transferred += chunk.size();
            markDirty();
        }
        if (chunk.size() < ChunkSize || item->file->atEnd()) {
            if (item->file->error() != QFileDevice::NoError) {
                m_link.send(proto::Msg::FileAbort, proto::pack(item->id));
                fail(*item, item->file->errorString());
                continue;
            }
            m_link.send(proto::Msg::FileEnd, proto::pack(item->id));
            item->file.reset();
            item->state = Done;
            markDirty();
        }
    }
}

bool FileTransfer::handleMessage(proto::Msg type, const QByteArray &payload)
{
    QDataStream in(payload);
    proto::prepare(in);
    switch (type) {
    case proto::Msg::FileBegin: {
        quint32 id;
        QString name;
        qint64 size;
        in >> id >> name >> size;
        if (in.status() != QDataStream::Ok)
            return true;
        if (Item *old = findIncoming(id))
            fail(*old, tr("Interrupted"));
        auto item = std::make_unique<Item>();
        item->id = id;
        item->direction = Incoming;
        item->name = sanitizeFileName(name);
        item->size = qMax<qint64>(0, size);
        QDir().mkpath(downloadFolder());
        item->path = uniquePath(downloadFolder(), item->name);
        item->name = QFileInfo(item->path).fileName();
        item->file = std::make_unique<QFile>(item->path);
        item->state = Running;
        if (!item->file->open(QIODevice::WriteOnly)) {
            const QString err = item->file->errorString();
            item->file.reset();
            fail(*item, err);
        }
        m_items.push_back(std::move(item));
        markDirty();
        return true;
    }
    case proto::Msg::FileChunk: {
        quint32 id;
        QByteArray data;
        in >> id >> data;
        if (Item *item = findIncoming(id)) {
            if (item->file->write(data) != data.size())
                fail(*item, item->file->errorString());
            else
                item->transferred += data.size();
            markDirty();
        }
        return true;
    }
    case proto::Msg::FileEnd: {
        quint32 id;
        in >> id;
        if (Item *item = findIncoming(id)) {
            item->file->close();
            item->file.reset();
            item->state = Done;
            markDirty();
        }
        return true;
    }
    case proto::Msg::FileAbort: {
        quint32 id;
        in >> id;
        if (Item *item = findIncoming(id))
            fail(*item, tr("Cancelled by the other side"));
        return true;
    }
    case proto::Msg::FileReject: {
        quint32 id;
        in >> id;
        for (auto &it : m_items) {
            if (it->direction == Outgoing && it->id == id && (it->state == Running || it->state == Queued)) {
                fail(*it, tr("Nobody is signed in on the other computer to receive files"));
                pump();
                break;
            }
        }
        return true;
    }
    default:
        return false;
    }
}

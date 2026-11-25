#include "qml/qmllibrarysourcetree.h"

#include <qalgorithms.h>
#include <qvariant.h>

#include <QAbstractListModel>
#include <QVariant>

#include <QDir>
#include <QHash>
#include <QSet>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QStringList>
#ifdef Q_OS_ANDROID
#include <QJniObject>
#include <QtCore/private/qandroidextras_p.h>
#endif

#include "library/dao/playlistdao.h"
#include "library/dao/trackschema.h"
#include "library/library.h"
#include "library/playlisttablemodel.h"
#include "library/trackcollection.h"
#include "library/trackcollectionmanager.h"
#include "library/trackset/crate/cratetablemodel.h"
#include "library/trackset/crate/crateschema.h"
#include "library/trackset/tracksettablemodel.h"
#include "library/librarytablemodel.h"
#include "moc_qmllibrarysourcetree.cpp"
#include "qml_owned_ptr.h"
#include "qmllibraryproxy.h"
#include "qmllibrarytracklistmodel.h"
#include "qmlsidebarmodelproxy.h"

namespace mixxx {
namespace qml {

QmlLibrarySourceTree::QmlLibrarySourceTree(QQuickItem* parent)
        : QQuickItem(parent),
          m_model(new QmlSidebarModelProxy(this)) {
}
QmlLibrarySourceTree::~QmlLibrarySourceTree() = default;

Q_INVOKABLE QmlLibraryTrackListModel* QmlLibrarySourceTree::allTracks() const {
    return make_qml_owned<QmlLibraryTrackListModel>(
            m_defaultColumns, QmlLibraryProxy::get()->trackTableModel());
};

namespace {
/// A removable storage volume (USB stick, SD card) as Android names it.
struct RemovableVolume {
    QString path; // e.g. /storage/F2FD-7EBF
    QString name; // e.g. "Kingston DataTraveler 3.0"
};

QList<RemovableVolume> removableVolumes(bool* pAnswered = nullptr) {
    QList<RemovableVolume> volumes;
    if (pAnswered) {
        *pAnswered = false;
    }
#ifdef Q_OS_ANDROID
    QJniObject context = QNativeInterface::QAndroidApplication::context();
    QJniObject jVolumes = QJniObject::callStaticObjectMethod("org/mixxx/MixxxStorage",
            "removableVolumes",
            "(Landroid/content/Context;)Ljava/lang/String;",
            context.object<jobject>());
    if (jVolumes.isValid()) {
        if (pAnswered) {
            *pAnswered = true;
        }
        const QStringList lines = jVolumes.toString().split('\n', Qt::SkipEmptyParts);
        for (const QString& line : lines) {
            RemovableVolume volume;
            volume.path = line.section('\t', 0, 0);
            volume.name = line.section('\t', 1).trimmed();
            if (volume.name.isEmpty()) {
                volume.name = QStringLiteral("Memoria USB");
            }
            volumes.append(volume);
        }
    }
#endif
    return volumes;
}

/// The name Android gives to the volume whose root is `dirPath`, or an empty string.
QString volumeNameForRoot(const QString& dirPath) {
    const auto volumes = removableVolumes();
    for (const RemovableVolume& volume : volumes) {
        if (volume.path == dirPath) {
            return volume.name;
        }
    }
    return QString();
}

QString sqlQuote(const QString& text) {
    QString quoted = text;
    quoted.replace('\'', QStringLiteral("''"));
    return QStringLiteral("'") + quoted + QStringLiteral("'");
}

/// SQL condition selecting the tracks stored under `dirPath`
QString underDirectoryCondition(const QString& dirPath) {
    const QString prefix = dirPath + QLatin1Char('/');
    return QStringLiteral("substr(tl.location, 1, %1) = %2 AND l.mixxx_deleted = 0 AND "
                          "tl.fs_deleted = 0")
            .arg(prefix.size())
            .arg(sqlQuote(prefix));
}

/// The tracks of one removable volume
class DeviceTableModel final : public TrackSetTableModel {
  public:
    DeviceTableModel(QObject* pParent, TrackCollectionManager* pTrackCollectionManager)
            : TrackSetTableModel(pParent, pTrackCollectionManager, "mixxx.db.model.qml_picker_device") {
    }

    void selectDirectory(const QString& dirPath) {
        const QString tableName = QStringLiteral("qml_picker_device_%1")
                                          .arg(qHash(dirPath), 0, 16);
        QStringList columns;
        columns << LIBRARYTABLE_ID
                << "'' AS " + LIBRARYTABLE_PREVIEW
                << LIBRARYTABLE_COVERART_DIGEST + " AS " + LIBRARYTABLE_COVERART;
        const QString queryString =
                QStringLiteral("CREATE TEMPORARY VIEW IF NOT EXISTS %1 AS "
                               "SELECT l.id, '' AS %2, l.%3 AS %4 FROM " LIBRARY_TABLE
                               " l INNER JOIN " TRACKLOCATIONS_TABLE
                               " tl ON l.location = tl.id WHERE %5")
                        .arg(tableName,
                                LIBRARYTABLE_PREVIEW,
                                LIBRARYTABLE_COVERART_DIGEST,
                                LIBRARYTABLE_COVERART,
                                underDirectoryCondition(dirPath));
        FwdSqlQuery(m_database, queryString).execPrepared();

        columns[0] = LIBRARYTABLE_ID;
        columns[1] = LIBRARYTABLE_PREVIEW;
        columns[2] = LIBRARYTABLE_COVERART;
        setTable(tableName,
                LIBRARYTABLE_ID,
                columns,
                m_pTrackCollectionManager->internalCollection()->getTrackSource());
        setDefaultSort(fieldIndex(ColumnCache::COLUMN_LIBRARYTABLE_ARTIST), Qt::AscendingOrder);
    }
};
} // namespace

namespace {
QVariantList querySets(const QString& sql) {
    QVariantList result;
    Library* pLibrary = QmlLibraryProxy::get();
    if (!pLibrary) {
        return result;
    }
    QSqlQuery query(pLibrary->trackCollectionManager()->internalCollection()->database());
    if (!query.exec(sql)) {
        return result;
    }
    while (query.next()) {
        QVariantMap entry;
        entry.insert(QStringLiteral("id"), query.value(0));
        entry.insert(QStringLiteral("name"), query.value(1));
        entry.insert(QStringLiteral("count"), query.value(2));
        result.append(entry);
    }
    return result;
}
} // namespace

QVariantList QmlLibrarySourceTree::playlists() const {
    return querySets(QStringLiteral(
            "SELECT p.id, p.name, "
            "(SELECT COUNT(*) FROM " PLAYLIST_TRACKS_TABLE
            " pt WHERE pt.playlist_id = p.id) "
            "FROM " PLAYLIST_TABLE " p WHERE p.hidden = 0 "
            "ORDER BY p.name COLLATE NOCASE"));
}

QVariantList QmlLibrarySourceTree::crates() const {
    return querySets(QStringLiteral(
            "SELECT c.id, c.name, "
            "(SELECT COUNT(*) FROM " CRATE_TRACKS_TABLE
            " ct WHERE ct.crate_id = c.id) "
            "FROM " CRATE_TABLE " c ORDER BY c.name COLLATE NOCASE"));
}

QVariantMap QmlLibrarySourceTree::syncPlaylistsFromFolders() const {
    QVariantMap result;
    int created = 0;
    int updated = 0;
    int added = 0;
    int folders = 0;
    Library* pLibrary = QmlLibraryProxy::get();
    if (pLibrary) {
        TrackCollection* pCollection = pLibrary->trackCollectionManager()->internalCollection();
        PlaylistDAO& playlistDao = pCollection->getPlaylistDAO();

        // directory -> track ids, in file order
        QMap<QString, QList<TrackId>> byFolder;
        QSqlQuery query(pCollection->database());
        if (query.exec(QStringLiteral(
                    "SELECT l.id, tl.directory FROM library l "
                    "JOIN " TRACKLOCATIONS_TABLE
                    " tl ON l.location = tl.id "
                    "WHERE l.mixxx_deleted = 0 AND tl.fs_deleted = 0 "
                    "ORDER BY tl.directory, tl.location"))) {
            while (query.next()) {
                byFolder[query.value(1).toString()].append(TrackId(query.value(0)));
            }
        }

        // Name = folder name; if two folders share a name, prefix the parent folder
        QHash<QString, int> nameUses;
        for (auto it = byFolder.constBegin(); it != byFolder.constEnd(); ++it) {
            nameUses[QDir(it.key()).dirName()]++;
        }
        for (auto it = byFolder.constBegin(); it != byFolder.constEnd(); ++it) {
            const QDir dir(it.key());
            QString name = volumeNameForRoot(it.key());
            if (name.isEmpty()) {
                name = dir.dirName();
            }
            if (name.isEmpty()) {
                continue;
            }
            if (nameUses.value(name) > 1) {
                QDir parent(it.key());
                parent.cdUp();
                QString parentName = volumeNameForRoot(parent.path());
                if (parentName.isEmpty()) {
                    parentName = parent.dirName();
                }
                name = parentName + QStringLiteral(" / ") + name;
            }
            folders++;
            int playlistId = playlistDao.getPlaylistIdFromName(name);
            const bool isNew = playlistId < 0;
            if (isNew) {
                playlistId = playlistDao.createPlaylist(name);
                if (playlistId < 0) {
                    continue;
                }
                created++;
            }
            const QList<TrackId> existing = playlistDao.getTrackIds(playlistId);
            const QSet<TrackId> existingSet(existing.begin(), existing.end());
            QList<TrackId> missing;
            for (const TrackId& id : it.value()) {
                if (id.isValid() && !existingSet.contains(id)) {
                    missing.append(id);
                }
            }
            if (!missing.isEmpty() && playlistDao.appendTracksToPlaylist(missing, playlistId)) {
                added += missing.size();
                if (!isNew) {
                    updated++;
                }
            }
        }
    }
    result.insert(QStringLiteral("created"), created);
    result.insert(QStringLiteral("updated"), updated);
    result.insert(QStringLiteral("added"), added);
    result.insert(QStringLiteral("folders"), folders);
    return result;
}

QVariantList QmlLibrarySourceTree::devices() const {
    QVariantList result;
    Library* pLibrary = QmlLibraryProxy::get();
    if (!pLibrary) {
        return result;
    }
    QSqlQuery query(pLibrary->trackCollectionManager()->internalCollection()->database());
    const auto volumes = removableVolumes();
    for (const RemovableVolume& volume : volumes) {
        int count = 0;
        if (query.exec(QStringLiteral("SELECT COUNT(*) FROM " LIBRARY_TABLE
                                      " l INNER JOIN " TRACKLOCATIONS_TABLE
                                      " tl ON l.location = tl.id WHERE ") +
                    underDirectoryCondition(volume.path)) &&
                query.next()) {
            count = query.value(0).toInt();
        }
        QVariantMap entry;
        entry.insert(QStringLiteral("path"), volume.path);
        entry.insert(QStringLiteral("name"), volume.name);
        entry.insert(QStringLiteral("count"), count);
        result.append(entry);
    }
    return result;
}

QVariantMap QmlLibrarySourceTree::syncDevices() const {
    QVariantMap result;
    int added = 0;
    int hidden = 0;
    Library* pLibrary = QmlLibraryProxy::get();
    bool answered = false;
    const auto volumes = removableVolumes(&answered);
    if (pLibrary && answered) {
        QStringList paths;
        for (const RemovableVolume& volume : volumes) {
            paths.append(volume.path);
        }
        added = pLibrary->syncRemovableVolumes(paths, &hidden);
        if (added > 0 && !pLibrary->trackCollectionManager()->isLibraryScanActive()) {
            pLibrary->trackCollectionManager()->startLibraryAutoScan();
        }
    }
    result.insert(QStringLiteral("added"), added);
    result.insert(QStringLiteral("hidden"), hidden);
    return result;
}

QVariantMap QmlLibrarySourceTree::cleanMissing() const {
    QVariantMap result = syncDevices();
    bool scanning = false;
    Library* pLibrary = QmlLibraryProxy::get();
    if (pLibrary && !pLibrary->trackCollectionManager()->isLibraryScanActive()) {
        pLibrary->trackCollectionManager()->startLibraryAutoScan();
        scanning = true;
    }
    result.insert(QStringLiteral("scanning"), scanning);
    return result;
}

QmlLibraryTrackListModel* QmlLibrarySourceTree::deviceTracks(const QString& path) const {
    Library* pLibrary = QmlLibraryProxy::get();
    if (!pLibrary) {
        return nullptr;
    }
    auto* pSource = new DeviceTableModel(nullptr, pLibrary->trackCollectionManager());
    pSource->selectDirectory(path);
    QmlLibraryTrackListModel* pList =
            make_qml_owned<QmlLibraryTrackListModel>(m_defaultColumns, pSource).get();
    pSource->setParent(pList);
    return pList;
}

QmlLibraryTrackListModel* QmlLibrarySourceTree::playlistTracks(int playlistId) const {
    Library* pLibrary = QmlLibraryProxy::get();
    if (!pLibrary) {
        return nullptr;
    }
    auto* pSource = new PlaylistTableModel(nullptr,
            pLibrary->trackCollectionManager(),
            "mixxx.db.model.qml_picker_playlist");
    pSource->selectPlaylist(playlistId);
    QmlLibraryTrackListModel* pList =
            make_qml_owned<QmlLibraryTrackListModel>(m_defaultColumns, pSource).get();
    pSource->setParent(pList); // freed together with the list model
    return pList;
}

QmlLibraryTrackListModel* QmlLibrarySourceTree::crateTracks(int crateId) const {
    Library* pLibrary = QmlLibraryProxy::get();
    if (!pLibrary) {
        return nullptr;
    }
    auto* pSource = new CrateTableModel(nullptr, pLibrary->trackCollectionManager());
    pSource->selectCrate(CrateId(QVariant(crateId)));
    QmlLibraryTrackListModel* pList =
            make_qml_owned<QmlLibraryTrackListModel>(m_defaultColumns, pSource).get();
    pSource->setParent(pList);
    return pList;
}

void QmlLibrarySourceTree::append_source(
        QQmlListProperty<QmlLibraryAbstractSource>* list, QmlLibraryAbstractSource* source) {
    reinterpret_cast<QList<QmlLibraryAbstractSource*>*>(list->data)->append(source);
    QmlLibrarySourceTree* librarySourceTree = qobject_cast<QmlLibrarySourceTree*>(list->object);
    if (librarySourceTree && librarySourceTree->isComponentComplete()) {
        librarySourceTree->m_model->update(librarySourceTree->m_sources);
    }
}

void QmlLibrarySourceTree::clear_source(QQmlListProperty<QmlLibraryAbstractSource>* p) {
    reinterpret_cast<QList<QmlLibraryAbstractSource*>*>(p->data)->clear();
    QmlLibrarySourceTree* librarySourceTree = qobject_cast<QmlLibrarySourceTree*>(p->object);
    if (librarySourceTree) {
        librarySourceTree->m_model->update(librarySourceTree->m_sources);
    }
}
void QmlLibrarySourceTree::replace_source(QQmlListProperty<QmlLibraryAbstractSource>* p,
        qsizetype idx,
        QmlLibraryAbstractSource* v) {
    return reinterpret_cast<QList<QmlLibraryAbstractSource*>*>(p->data)->replace(idx, v);
    QmlLibrarySourceTree* librarySourceTree = qobject_cast<QmlLibrarySourceTree*>(p->object);
    if (librarySourceTree && librarySourceTree->isComponentComplete()) {
        librarySourceTree->m_model->update(librarySourceTree->m_sources);
    }
}
void QmlLibrarySourceTree::removeLast_source(QQmlListProperty<QmlLibraryAbstractSource>* p) {
    return reinterpret_cast<QList<QmlLibraryAbstractSource*>*>(p->data)->removeLast();
    QmlLibrarySourceTree* librarySourceTree = qobject_cast<QmlLibrarySourceTree*>(p->object);
    if (librarySourceTree && librarySourceTree->isComponentComplete()) {
        librarySourceTree->m_model->update(librarySourceTree->m_sources);
    }
}

QQmlListProperty<QmlLibraryAbstractSource> QmlLibrarySourceTree::sources() {
    return QQmlListProperty<QmlLibraryAbstractSource>(this,
            &m_sources,
            &QmlLibrarySourceTree::append_source,
            &QmlLibrarySourceTree::count_source,
            &QmlLibrarySourceTree::at_source,
            &QmlLibrarySourceTree::clear_source,
            &QmlLibrarySourceTree::replace_source,
            &QmlLibrarySourceTree::removeLast_source);
}

void QmlLibrarySourceTree::componentComplete() {
    m_model->update(m_sources);
}

} // namespace qml
} // namespace mixxx

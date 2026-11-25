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

#include "library/dao/playlistdao.h"
#include "library/dao/trackschema.h"
#include "library/library.h"
#include "library/playlisttablemodel.h"
#include "library/trackcollection.h"
#include "library/trackcollectionmanager.h"
#include "library/trackset/crate/cratetablemodel.h"
#include "library/trackset/crate/crateschema.h"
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
            QString name = dir.dirName();
            if (name.isEmpty()) {
                continue;
            }
            if (nameUses.value(name) > 1) {
                QDir parent(it.key());
                parent.cdUp();
                name = parent.dirName() + QStringLiteral(" / ") + name;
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

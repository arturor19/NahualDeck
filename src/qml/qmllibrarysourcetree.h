#pragma once

#include <QVariantList>
#include <QVariantMap>

#include <QAbstractItemModel>
#include <QObject>
#include <QQmlEngine>
#include <QQmlListProperty>
#include <QQmlParserStatus>
#include <QQuickItem>
#include <QVariant>

#include "qmllibrarytracklistcolumn.h"
#include "qmlsidebarmodelproxy.h"
#include "util/parented_ptr.h"

namespace mixxx {
namespace qml {

class QmlLibrarySourceTree : public QQuickItem {
    Q_OBJECT
    Q_INTERFACES(QQmlParserStatus)
    Q_PROPERTY(QQmlListProperty<mixxx::qml::QmlLibraryAbstractSource> sources READ sources)
    Q_PROPERTY(QQmlListProperty<mixxx::qml::QmlLibraryTrackListColumn> defaultColumns READ
                    defaultColumns CONSTANT)
    Q_CLASSINFO("DefaultProperty", "sources")
    QML_NAMED_ELEMENT(LibrarySourceTree)

  public:
    Q_DISABLE_COPY_MOVE(QmlLibrarySourceTree)
    explicit QmlLibrarySourceTree(QQuickItem* parent = nullptr);
    ~QmlLibrarySourceTree() override;

    void componentComplete() override;

    QQmlListProperty<mixxx::qml::QmlLibraryTrackListColumn> defaultColumns() {
        return {this, &m_defaultColumns};
    }

    QQmlListProperty<mixxx::qml::QmlLibraryAbstractSource> sources();
    Q_INVOKABLE mixxx::qml::QmlSidebarModelProxy* sidebar() const {
        return m_model.get();
    };
    Q_INVOKABLE mixxx::qml::QmlLibraryTrackListModel* allTracks() const;
    /// Playlists as [{id, name, count}], crates as [{id, name, count}]
    Q_INVOKABLE QVariantList playlists() const;
    Q_INVOKABLE QVariantList crates() const;
    /// Creates (or completes) one playlist per folder that has tracks in the
    /// library, named after the folder. Returns {created, updated, added, folders}.
    Q_INVOKABLE QVariantMap syncPlaylistsFromFolders() const;
    /// Mounted removable volumes (USB stick, SD card) as [{path, name, count}], named as Android
    /// names them, and the tracks stored under one of them.
    Q_INVOKABLE QVariantList devices() const;
    /// Adds the removable volumes that were just plugged in to the library (and scans them) and
    /// hides the tracks of the ones that were unplugged. Returns {added, hidden}.
    Q_INVOKABLE QVariantMap syncDevices() const;
    /// syncDevices() plus a library scan, which also flags the files that no longer exist
    /// (they disappear from the library views). Returns {added, hidden, scanning}.
    Q_INVOKABLE QVariantMap cleanMissing() const;
    Q_INVOKABLE mixxx::qml::QmlLibraryTrackListModel* deviceTracks(const QString& path) const;
    Q_INVOKABLE mixxx::qml::QmlLibraryTrackListModel* playlistTracks(int playlistId) const;
    Q_INVOKABLE mixxx::qml::QmlLibraryTrackListModel* crateTracks(int crateId) const;

  private:
    static void append_source(QQmlListProperty<QmlLibraryAbstractSource>* list,
            QmlLibraryAbstractSource* slice);
    static qsizetype count_source(QQmlListProperty<QmlLibraryAbstractSource>* p) {
        return reinterpret_cast<QList<QmlLibraryAbstractSource*>*>(p->data)->size();
    }
    static QmlLibraryAbstractSource* at_source(
            QQmlListProperty<QmlLibraryAbstractSource>* p, qsizetype idx) {
        return reinterpret_cast<QList<QmlLibraryAbstractSource*>*>(p->data)->at(idx);
    }
    static void clear_source(QQmlListProperty<QmlLibraryAbstractSource>* p);
    static void replace_source(QQmlListProperty<QmlLibraryAbstractSource>* p,
            qsizetype idx,
            QmlLibraryAbstractSource* v);
    static void removeLast_source(QQmlListProperty<QmlLibraryAbstractSource>* p);

    QList<QmlLibraryAbstractSource*> m_sources;
    parented_ptr<QmlSidebarModelProxy> m_model;
    QList<QmlLibraryTrackListColumn*> m_defaultColumns;
};

} // namespace qml
} // namespace mixxx

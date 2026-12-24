#ifndef Z7QT_PROPERTY_NAMES_H
#define Z7QT_PROPERTY_NAMES_H

#include <QString>
#include <QtGlobal>

namespace Z7Qt {

/// Returns the English 7-Zip property name corresponding to a kpid* PROPID
/// (matching CPP/7zip/UI/FileManager/PropertyName.cpp and PropertyName.rc).
/// If propId is unknown, returns fallbackName if non-empty, else QString::number(propId).
QString propertyName(quint32 propId, const QString &fallbackName = QString());

/// Overload accepting a C wide string fallback name from COM GetPropertyInfo().
QString propertyName(quint32 propId, const wchar_t *fallbackName);

/// Returns true if propId is formatted as a space-grouped size or item count
/// (matching IsSizeProp in CPP/7zip/UI/FileManager/PanelListNotify.cpp).
bool isSizeProperty(quint32 propId);

/// Returns true if propId represents a timestamp (CTime, ATime, MTime, ChangeTime).
bool isTimeProperty(quint32 propId);

/// Returns true if the column for propId/varType should be right-aligned
/// (matching GetColumnAlign in CPP/7zip/UI/FileManager/PanelItems.cpp).
bool isRightAlignedProperty(quint32 propId, quint16 varType = 0);

/// Returns the default visibility of a column in local filesystem panels
/// (matching GetColumnVisible in CPP/7zip/UI/FileManager/PanelItems.cpp).
bool defaultFsColumnVisible(quint32 propId);

/// Returns the default column width in pixels
/// (160 for kpidName, 100 otherwise — matching GetColumnWidth in PanelItems.cpp).
int defaultColumnWidth(quint32 propId);

} // namespace Z7Qt

#endif // Z7QT_PROPERTY_NAMES_H

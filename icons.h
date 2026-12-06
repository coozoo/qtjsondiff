/* Author: Yuriy Kuzin
 */
#ifndef ICONS_H
#define ICONS_H

#include <QIcon>
#include <QString>

// Icons of the app's menus and dialogs: the system theme's own where it has one, so the
// program looks like the rest of the desktop, otherwise the Tango one that comes with it
// (Windows and macOS have no theme). As in trackrideviz.
namespace Icons
{
// `name` is a freedesktop icon name; `fallback` names the shipped picture when it is not
// the same (images/icons/<fallback>-16/22/32.png).
QIcon named(const QString &name, const QString &fallback = QString());
}

#endif // ICONS_H

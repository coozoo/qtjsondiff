/* Author: Yuriy Kuzin
 */
#include "icons.h"

QIcon Icons::named(const QString &name, const QString &fallback)
{
    QIcon bundled;
    for (const int size : {16, 22, 32})
        {
            bundled.addFile(QString(":/images/icons/%1-%2.png").arg(fallback.isEmpty() ? name : fallback).arg(size),
                            QSize(size, size));
        }
    return QIcon::fromTheme(name, bundled);
}

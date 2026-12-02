#pragma once

#include <QIcon>
#include <QImage>
#include <QPixmap>

#include "export.h"

/** junuobase QtGui layer: image helpers shared by the QML and widget UIs. */
namespace junuo::qt::image
{
JUNUOBASE_API QImage Rounded(const QImage& source, int radius);
JUNUOBASE_API QPixmap Rounded(const QPixmap& source, int radius);

/** Rounded icon, handy for QToolButton / QPushButton. */
JUNUOBASE_API QIcon RoundedIcon(const QPixmap& source, int radius = 4);

/** Avatar style rounding: radius = max(3, width / 8) with a half pixel inset. */
JUNUOBASE_API QImage Avatar(const QImage& source);
}
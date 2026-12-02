#include "junuobase/qt.h"

#include <QIcon>
#include <QImage>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>

namespace junuo::qt::image
{
namespace
{
QImage MakeRounded(const QImage& source, qreal radius, bool inset)
{
	QImage result(source.size(), QImage::Format_ARGB32_Premultiplied);
	result.fill(Qt::transparent);
	const QRectF bounds = inset ? QRectF(0.5, 0.5, source.width() - 1.0, source.height() - 1.0)
	                            : QRectF(0.0, 0.0, static_cast<qreal>(source.width()), static_cast<qreal>(source.height()));
	QPainter painter(&result);
	painter.setRenderHint(QPainter::Antialiasing, true);
	QPainterPath path;
	path.addRoundedRect(bounds, radius, radius);
	painter.setClipPath(path);
	painter.drawImage(0, 0, source);
	return result;
}
}

QImage Rounded(const QImage& source, int radius)
{
	if (source.isNull())
		return QImage();
	return MakeRounded(source, qMax(0, radius), false);
}

QPixmap Rounded(const QPixmap& source, int radius)
{
	if (source.isNull())
		return QPixmap();
	QPixmap result(source.size());
	result.fill(Qt::transparent);
	QPainter painter(&result);
	painter.setRenderHint(QPainter::Antialiasing, true);
	QPainterPath path;
	path.addRoundedRect(QRectF(0.0, 0.0, static_cast<qreal>(source.width()), static_cast<qreal>(source.height())), qMax(0, radius), qMax(0, radius));
	painter.setClipPath(path);
	painter.drawPixmap(0, 0, source);
	painter.end();
	return result;
}

QIcon RoundedIcon(const QPixmap& source, int radius)
{
	return QIcon(Rounded(source, radius));
}

QImage Avatar(const QImage& source)
{
	if (source.isNull())
		return QImage();
	return MakeRounded(source, qMax<qreal>(3.0, source.width() / 8.0), true);
}
}
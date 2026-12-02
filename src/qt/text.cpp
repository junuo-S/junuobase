#include "junuobase/qt.h"

#include <QDateTime>
#include <QVector>

namespace junuo::qt::text
{
QString Truncate(const QString& text, int maxCodePoints)
{
	if (maxCodePoints <= 0 || text.isEmpty())
		return QString();
	const QVector<uint> codePoints = text.toUcs4();
	if (codePoints.size() <= maxCodePoints)
		return text;
	return QString::fromUcs4(reinterpret_cast<const char32_t*>(codePoints.constData()), maxCodePoints) + QStringLiteral("…");
}

QString FormatFileSize(qint64 bytes)
{
	if (bytes < 1024)
		return QStringLiteral("%1 B").arg(bytes);
	const double kb = static_cast<double>(bytes) / 1024.0;
	if (kb < 1024.0)
		return QStringLiteral("%1 KB").arg(kb, 0, 'f', kb < 10.0 ? 1 : 0);
	const double mb = kb / 1024.0;
	if (mb < 1024.0)
		return QStringLiteral("%1 MB").arg(mb, 0, 'f', mb < 10.0 ? 1 : 0);
	const double gb = mb / 1024.0;
	return QStringLiteral("%1 GB").arg(gb, 0, 'f', 1);
}

QString FormatDuration(qint64 milliseconds)
{
	const qint64 totalSeconds = milliseconds <= 0 ? 0 : milliseconds / 1000;
	const qint64 minutes = totalSeconds / 60;
	const qint64 seconds = totalSeconds % 60;
	if (minutes <= 0)
		return QStringLiteral("%1″").arg(seconds);
	return QStringLiteral("%1′%2″").arg(minutes).arg(seconds, 2, 10, QLatin1Char('0'));
}

QString FormatDateTime(const QDateTime& dateTime)
{
	return dateTime.toString(QStringLiteral("yyyy/MM/dd hh:mm:ss"));
}

QString FormatDate(const QDateTime& dateTime)
{
	return dateTime.toString(QStringLiteral("yy/MM/dd"));
}
}
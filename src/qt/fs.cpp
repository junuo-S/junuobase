#include "junuobase/qt.h"

#include "detail/win.h"

#include <QDir>
#include <QFileInfo>
#include <QThread>

namespace junuo::qt::fs
{
namespace
{
constexpr int kOpenAttempts = 4;
constexpr unsigned long kOpenRetryDelayMs = 60;

bool IsTransientOpenError(DWORD error)
{
	return error == ERROR_ACCESS_DENIED || error == ERROR_SHARING_VIOLATION || error == ERROR_LOCK_VIOLATION || error == ERROR_FILE_NOT_FOUND ||
	       error == ERROR_PATH_NOT_FOUND;
}
}

bool OpenOutputFile(QFile& file, const QString& outputPath, QString* errorMessage)
{
	const QString directory = QFileInfo(outputPath).absolutePath();
	QDir().mkpath(directory);
	DWORD error = 0;
	for (int attempt = 0; attempt < kOpenAttempts; ++attempt)
	{
		if (file.open(QIODevice::WriteOnly))
			return true;
		error = GetLastError();
		if (attempt + 1 == kOpenAttempts || !IsTransientOpenError(error))
			break;
		QDir().mkpath(directory);
		QThread::msleep(kOpenRetryDelayMs);
	}
	if (errorMessage != nullptr)
	{
		const QString reason = file.errorString().isEmpty() ? QStringLiteral("unknown") : file.errorString();
		*errorMessage = QStringLiteral("cannot create output file (%1, Windows error %2)").arg(reason).arg(error);
	}
	return false;
}

FileMapper::FileMapper() = default;

FileMapper::~FileMapper()
{
	if (m_data != nullptr)
	{
		m_file.unmap(m_data);
		m_data = nullptr;
	}
}

bool FileMapper::open(const QString& sourcePath, QString* errorMessage)
{
	if (!QFileInfo::exists(sourcePath))
	{
		if (errorMessage != nullptr)
			*errorMessage = QStringLiteral("cannot open source file");
		return false;
	}
	m_file.setFileName(sourcePath);
	if (!m_file.open(QIODevice::ReadOnly))
	{
		if (errorMessage != nullptr)
			*errorMessage = QStringLiteral("cannot open source file");
		return false;
	}
	m_size = m_file.size();
	m_data = m_file.map(0, m_size);
	m_file.close();
	if (m_data == nullptr)
	{
		if (errorMessage != nullptr)
			*errorMessage = QStringLiteral("cannot map source file");
		return false;
	}
	return true;
}

const uchar* FileMapper::data() const
{
	return m_data;
}

qint64 FileMapper::size() const
{
	return m_size;
}
}
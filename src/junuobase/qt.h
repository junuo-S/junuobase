#pragma once

#include <QByteArray>
#include <QFile>
#include <QHash>
#include <QString>
#include <QVector>
#include <QtGlobal>

#include "core.h"

class QDateTime;
class QIcon;
class QImage;
class QPixmap;
struct evp_cipher_ctx_st;

/** junuobase Qt layer: helpers built on QtCore. */
namespace junuo::qt::text
{
/** Truncate to maxCodePoints Unicode code points and append an ellipsis. */
JUNUOBASE_API QString Truncate(const QString& text, int maxCodePoints);

/** "1.5 MB" style byte size. */
JUNUOBASE_API QString FormatFileSize(qint64 bytes);

/** "1′05″" style duration. */
JUNUOBASE_API QString FormatDuration(qint64 milliseconds);

/** "yyyy/MM/dd hh:mm:ss" */
JUNUOBASE_API QString FormatDateTime(const QDateTime& dateTime);

/** "yy/MM/dd" */
JUNUOBASE_API QString FormatDate(const QDateTime& dateTime);
}

namespace junuo::qt::fs
{
/**
 * Creates the parent directory and opens the file for writing.
 *
 * Windows occasionally keeps a handle alive after a file was deleted, so
 * transient sharing / access errors are retried a few times before failing.
 */
JUNUOBASE_API bool OpenOutputFile(QFile& file, const QString& outputPath, QString* errorMessage = nullptr);

/** Read-only memory mapping of a whole file. */
class JUNUOBASE_API FileMapper
{
public:
	FileMapper();
	~FileMapper();

	FileMapper(const FileMapper&) = delete;
	FileMapper& operator=(const FileMapper&) = delete;

	bool open(const QString& sourcePath, QString* errorMessage = nullptr);
	const uchar* data() const;
	qint64 size() const;

private:
	QFile m_file;
	uchar* m_data = nullptr;
	qint64 m_size = 0;
};
}

namespace junuo::qt::crypto
{
/** One-shot AES-256-CBC decryption without padding removal. */
JUNUOBASE_API QByteArray Aes256CbcDecrypt(const QByteArray& key, const QByteArray& iv, const QByteArray& cipherText);

/** Reusable AES-256-CBC decryptor for per-block IVs (e.g. SQLCipher pages). */
class JUNUOBASE_API Aes256CbcDecryptor
{
public:
	Aes256CbcDecryptor();
	~Aes256CbcDecryptor();

	Aes256CbcDecryptor(const Aes256CbcDecryptor&) = delete;
	Aes256CbcDecryptor& operator=(const Aes256CbcDecryptor&) = delete;

	bool setKey(const QByteArray& key);
	bool decrypt(const uchar* iv, const uchar* cipherText, int length, uchar* plainText);

private:
	evp_cipher_ctx_st* m_context = nullptr;
};
}

/**
 * Compression and serialization codecs used by message payloads.
 * All decoders enforce a 64 MiB output ceiling so a corrupt or hostile payload
 * cannot exhaust memory.
 */
namespace junuo::qt::codec
{
JUNUOBASE_API bool IsZstdFrame(const QByteArray& data);
JUNUOBASE_API bool DecodeZstd(const QByteArray& data, QByteArray* output, QString* errorMessage = nullptr);

JUNUOBASE_API bool DecodeLz4(const QByteArray& data, QByteArray* output, QString* errorMessage = nullptr);

/** One protobuf wire field found by ScanProtoFields. */
struct ProtoField
{
	int field = 0;
	int wire = 0;
	quint64 varint = 0;
	QByteArray bytes;
};

/** Dependency free protobuf wire scanner (no schema required). */
JUNUOBASE_API QVector<ProtoField> ScanProtoFields(const QByteArray& data);

/** Field accessor over a serialized protobuf message. */
class JUNUOBASE_API ProtoBytes
{
public:
	void parse(const QByteArray& data);
	QString value(int field) const;
	quint64 varint(int field) const;
	bool isEmpty() const;

private:
	QHash<int, QString> m_values;
	QHash<int, quint64> m_varints;
};
}

/** Image helpers shared by the QML and widget UIs (QtGui types, forward declared). */
namespace junuo::qt::image
{
JUNUOBASE_API QImage Rounded(const QImage& source, int radius);
JUNUOBASE_API QPixmap Rounded(const QPixmap& source, int radius);

/** Rounded icon, handy for QToolButton / QPushButton. */
JUNUOBASE_API QIcon RoundedIcon(const QPixmap& source, int radius = 4);

/** Avatar style rounding: radius = max(3, width / 8) with a half pixel inset. */
JUNUOBASE_API QImage Avatar(const QImage& source);
}
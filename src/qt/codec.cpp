#include "junuobase/qt.h"

#include <lz4.h>
#include <zstd.h>

#include <cstddef>
#include <vector>

namespace junuo::qt::codec
{
namespace
{
constexpr std::size_t kMaxDecodedBytes = 64U * 1024U * 1024U;
constexpr std::size_t kLz4InitialCapacity = 64U * 1024U;

bool ReadVarint(const QByteArray& data, int* offset, quint64* value)
{
	if (offset == nullptr || value == nullptr)
		return false;
	int position = *offset;
	quint64 result = 0;
	int shift = 0;
	while (position < data.size() && shift < 64)
	{
		const auto byte = static_cast<unsigned char>(data.at(position));
		result |= static_cast<quint64>(byte & 0x7F) << shift;
		++position;
		if ((byte & 0x80) == 0)
		{
			*offset = position;
			*value = result;
			return true;
		}
		shift += 7;
	}
	return false;
}
}

bool IsZstdFrame(const QByteArray& data)
{
	if (data.size() < 4)
		return false;
	const auto* bytes = reinterpret_cast<const unsigned char*>(data.constData());
	return bytes[0] == 0x28 && bytes[1] == 0xB5 && bytes[2] == 0x2F && bytes[3] == 0xFD;
}

bool DecodeZstd(const QByteArray& data, QByteArray* output, QString* errorMessage)
{
	if (output == nullptr)
		return false;
	output->clear();
	if (!IsZstdFrame(data))
	{
		if (errorMessage != nullptr)
			*errorMessage = QStringLiteral("不是有效的 zstd 数据");
		return false;
	}
	ZSTD_DStream* stream = ZSTD_createDStream();
	if (stream == nullptr)
	{
		if (errorMessage != nullptr)
			*errorMessage = QStringLiteral("无法创建 zstd 解压上下文");
		return false;
	}
	if (ZSTD_isError(ZSTD_initDStream(stream)))
	{
		ZSTD_freeDStream(stream);
		if (errorMessage != nullptr)
			*errorMessage = QStringLiteral("zstd 解压初始化失败");
		return false;
	}
	ZSTD_inBuffer input = {data.constData(), static_cast<std::size_t>(data.size()), 0};
	const std::size_t chunkSize = 256U * 1024U;
	std::vector<char> chunk(chunkSize);
	bool finished = false;
	while (input.pos < input.size)
	{
		ZSTD_outBuffer buffer = {chunk.data(), chunk.size(), 0};
		const std::size_t result = ZSTD_decompressStream(stream, &buffer, &input);
		if (ZSTD_isError(result))
		{
			ZSTD_freeDStream(stream);
			output->clear();
			if (errorMessage != nullptr)
				*errorMessage = QStringLiteral("zstd 解压失败");
			return false;
		}
		if (buffer.pos > 0)
		{
			if (static_cast<std::size_t>(output->size()) + buffer.pos > kMaxDecodedBytes)
			{
				ZSTD_freeDStream(stream);
				output->clear();
				if (errorMessage != nullptr)
					*errorMessage = QStringLiteral("消息内容解压后超过大小上限");
				return false;
			}
			output->append(chunk.data(), static_cast<int>(buffer.pos));
		}
		if (result == 0)
		{
			finished = true;
			break;
		}
	}
	ZSTD_freeDStream(stream);
	if (!finished && input.pos >= input.size)
		finished = true;
	if (!finished)
	{
		output->clear();
		if (errorMessage != nullptr)
			*errorMessage = QStringLiteral("zstd 数据不完整");
		return false;
	}
	return true;
}

bool DecodeLz4(const QByteArray& data, QByteArray* output, QString* errorMessage)
{
	if (output == nullptr)
		return false;
	output->clear();
	if (data.isEmpty())
	{
		if (errorMessage != nullptr)
			*errorMessage = QStringLiteral("压缩内容为空");
		return false;
	}
	std::size_t capacity = kLz4InitialCapacity;
	while (capacity <= kMaxDecodedBytes)
	{
		QByteArray buffer(static_cast<int>(capacity), Qt::Uninitialized);
		const int decoded = LZ4_decompress_safe(data.constData(), buffer.data(), data.size(), static_cast<int>(capacity));
		if (decoded >= 0)
		{
			buffer.resize(decoded);
			*output = buffer;
			return true;
		}
		capacity *= 2;
	}
	if (errorMessage != nullptr)
		*errorMessage = QStringLiteral("LZ4 解压失败或解压后超过大小上限");
	return false;
}

QVector<ProtoField> ScanProtoFields(const QByteArray& data)
{
	QVector<ProtoField> fields;
	int offset = 0;
	while (offset < data.size())
	{
		quint64 key = 0;
		if (!ReadVarint(data, &offset, &key))
			break;
		const int fieldNumber = static_cast<int>(key >> 3);
		const int wireType = static_cast<int>(key & 0x07);
		if (fieldNumber <= 0)
			break;
		ProtoField field;
		field.field = fieldNumber;
		field.wire = wireType;
		if (wireType == 0)
		{
			if (!ReadVarint(data, &offset, &field.varint))
				break;
			fields.push_back(field);
		}
		else if (wireType == 1)
		{
			if (offset + 8 > data.size())
				break;
			field.bytes = data.mid(offset, 8);
			offset += 8;
			fields.push_back(field);
		}
		else if (wireType == 2)
		{
			quint64 length = 0;
			if (!ReadVarint(data, &offset, &length))
				break;
			if (length > static_cast<quint64>(data.size() - offset))
				break;
			field.bytes = data.mid(offset, static_cast<int>(length));
			offset += static_cast<int>(length);
			fields.push_back(field);
		}
		else if (wireType == 5)
		{
			if (offset + 4 > data.size())
				break;
			field.bytes = data.mid(offset, 4);
			offset += 4;
			fields.push_back(field);
		}
		else
		{
			break;
		}
	}
	return fields;
}

void ProtoBytes::parse(const QByteArray& data)
{
	m_values.clear();
	m_varints.clear();
	for (const ProtoField& field : ScanProtoFields(data))
	{
		if (field.wire == 2)
			m_values.insert(field.field, QString::fromUtf8(field.bytes));
		else if (field.wire == 0)
			m_varints.insert(field.field, field.varint);
	}
}

QString ProtoBytes::value(int field) const
{
	return m_values.value(field);
}

quint64 ProtoBytes::varint(int field) const
{
	return m_varints.value(field);
}

bool ProtoBytes::isEmpty() const
{
	return m_values.isEmpty() && m_varints.isEmpty();
}
}
#include "junuobase/qt.h"

#include <openssl/evp.h>

namespace junuo::qt::crypto
{
namespace
{
constexpr int kKeySize = 32;
constexpr int kIvSize = 16;
}

Aes256CbcDecryptor::Aes256CbcDecryptor() : m_context(EVP_CIPHER_CTX_new())
{
}

Aes256CbcDecryptor::~Aes256CbcDecryptor()
{
	if (m_context != nullptr)
		EVP_CIPHER_CTX_free(m_context);
}

bool Aes256CbcDecryptor::setKey(const QByteArray& key)
{
	if (m_context == nullptr || key.size() != kKeySize)
		return false;
	if (EVP_DecryptInit_ex(m_context, EVP_aes_256_cbc(), nullptr, reinterpret_cast<const unsigned char*>(key.constData()), nullptr) != 1)
		return false;
	return EVP_CIPHER_CTX_set_padding(m_context, 0) == 1;
}

bool Aes256CbcDecryptor::decrypt(const uchar* iv, const uchar* cipherText, int length, uchar* plainText)
{
	if (m_context == nullptr || iv == nullptr || cipherText == nullptr || plainText == nullptr || length <= 0)
		return false;
	if (EVP_DecryptInit_ex(m_context, nullptr, nullptr, nullptr, iv) != 1)
		return false;
	int written = 0;
	if (EVP_DecryptUpdate(m_context, plainText, &written, cipherText, length) != 1)
		return false;
	int finalWritten = 0;
	if (EVP_DecryptFinal_ex(m_context, plainText + written, &finalWritten) != 1)
		return false;
	return written + finalWritten == length;
}

QByteArray Aes256CbcDecrypt(const QByteArray& key, const QByteArray& iv, const QByteArray& cipherText)
{
	if (cipherText.isEmpty() || key.size() != kKeySize || iv.size() != kIvSize)
		return QByteArray();
	Aes256CbcDecryptor decryptor;
	if (!decryptor.setKey(key))
		return QByteArray();
	QByteArray plainBytes(cipherText.length() + 16, 0);
	if (!decryptor.decrypt(reinterpret_cast<const uchar*>(iv.constData()), reinterpret_cast<const uchar*>(cipherText.constData()), cipherText.size(),
	                       reinterpret_cast<uchar*>(plainBytes.data())))
		return QByteArray();
	plainBytes.resize(cipherText.length());
	return plainBytes;
}
}
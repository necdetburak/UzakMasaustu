#include "Identity.h"

#include <QBuffer>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <QSslSocket>
#include <QStandardPaths>
#include <QStringList>
#include <QSysInfo>
#include <QUuid>

#include <windows.h>
#include <wincrypt.h>
#include <ncrypt.h>
#include <dpapi.h>

namespace {

// Only protects the PFX container format; the real protection is DPAPI.
constexpr wchar_t kPfxPassword[] = L"UzakMasaustu";

QString identityPath()
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    return dir + QStringLiteral("/identity.bin");
}

QString winError(const char *what, DWORD code = GetLastError())
{
    return QStringLiteral("%1 failed (0x%2)").arg(QLatin1StringView(what)).arg(code, 8, 16, QLatin1Char('0'));
}

QByteArray dpapi(const QByteArray &in, bool protect)
{
    DATA_BLOB src{DWORD(in.size()), reinterpret_cast<BYTE *>(const_cast<char *>(in.constData()))};
    DATA_BLOB dst{};
    const BOOL ok = protect
        ? CryptProtectData(&src, L"UzakMasaustu identity", nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &dst)
        : CryptUnprotectData(&src, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &dst);
    if (!ok)
        return {};
    QByteArray out(reinterpret_cast<const char *>(dst.pbData), int(dst.cbData));
    SecureZeroMemory(dst.pbData, dst.cbData);
    LocalFree(dst.pbData);
    return out;
}

// Creates a self-signed RSA-2048 certificate and returns it as a PFX blob.
QByteArray createSelfSignedPfx(QString *error)
{
    QByteArray result;
    NCRYPT_PROV_HANDLE prov = 0;
    NCRYPT_KEY_HANDLE key = 0;
    PCCERT_CONTEXT cert = nullptr;
    HCERTSTORE store = nullptr;
    const std::wstring keyName = L"UzakMasaustu-" + QUuid::createUuid().toString(QUuid::WithoutBraces).toStdWString();

    auto cleanup = [&] {
        if (store)
            CertCloseStore(store, 0);
        if (cert)
            CertFreeCertificateContext(cert);
        if (key)
            NCryptDeleteKey(key, 0); // the PFX carries its own copy; drop the persisted one
        if (prov)
            NCryptFreeObject(prov);
    };

    SECURITY_STATUS st = NCryptOpenStorageProvider(&prov, MS_KEY_STORAGE_PROVIDER, 0);
    if (st != ERROR_SUCCESS) {
        *error = winError("NCryptOpenStorageProvider", DWORD(st));
        cleanup();
        return {};
    }
    st = NCryptCreatePersistedKey(prov, &key, BCRYPT_RSA_ALGORITHM, keyName.c_str(), 0, NCRYPT_OVERWRITE_KEY_FLAG);
    if (st == ERROR_SUCCESS) {
        DWORD length = 2048;
        NCryptSetProperty(key, NCRYPT_LENGTH_PROPERTY, reinterpret_cast<PBYTE>(&length), sizeof length, 0);
        DWORD exportPolicy = NCRYPT_ALLOW_EXPORT_FLAG | NCRYPT_ALLOW_PLAINTEXT_EXPORT_FLAG;
        NCryptSetProperty(key, NCRYPT_EXPORT_POLICY_PROPERTY, reinterpret_cast<PBYTE>(&exportPolicy),
                          sizeof exportPolicy, 0);
        st = NCryptFinalizeKey(key, 0);
    }
    if (st != ERROR_SUCCESS) {
        *error = winError("NCryptCreatePersistedKey", DWORD(st));
        cleanup();
        return {};
    }

    const std::wstring subject = L"CN=UzakMasaustu " + QSysInfo::machineHostName().toStdWString();
    DWORD nameSize = 0;
    CertStrToNameW(X509_ASN_ENCODING, subject.c_str(), CERT_X500_NAME_STR | CERT_NAME_STR_NO_QUOTING_FLAG, nullptr,
                   nullptr, &nameSize, nullptr);
    QByteArray nameBuf(int(nameSize), Qt::Uninitialized);
    if (!nameSize
        || !CertStrToNameW(X509_ASN_ENCODING, subject.c_str(), CERT_X500_NAME_STR | CERT_NAME_STR_NO_QUOTING_FLAG,
                           nullptr, reinterpret_cast<BYTE *>(nameBuf.data()), &nameSize, nullptr)) {
        *error = winError("CertStrToName");
        cleanup();
        return {};
    }
    CERT_NAME_BLOB name{nameSize, reinterpret_cast<BYTE *>(nameBuf.data())};

    CRYPT_KEY_PROV_INFO provInfo{};
    provInfo.pwszContainerName = const_cast<LPWSTR>(keyName.c_str());
    provInfo.pwszProvName = const_cast<LPWSTR>(MS_KEY_STORAGE_PROVIDER);
    provInfo.dwProvType = 0;
    provInfo.dwKeySpec = 0;

    CRYPT_ALGORITHM_IDENTIFIER alg{};
    alg.pszObjId = const_cast<LPSTR>(szOID_RSA_SHA256RSA);

    SYSTEMTIME start{}, end{};
    GetSystemTime(&start);
    start.wYear -= 1;
    end = start;
    end.wYear += 21;
    if (end.wMonth == 2 && end.wDay == 29)
        end.wDay = 28;

    cert = CertCreateSelfSignCertificate(key, &name, 0, &provInfo, &alg, &start, &end, nullptr);
    if (!cert) {
        *error = winError("CertCreateSelfSignCertificate");
        cleanup();
        return {};
    }

    store = CertOpenStore(CERT_STORE_PROV_MEMORY, 0, 0, 0, nullptr);
    if (!store || !CertAddCertificateContextToStore(store, cert, CERT_STORE_ADD_ALWAYS, nullptr)) {
        *error = winError("CertAddCertificateContextToStore");
        cleanup();
        return {};
    }

    CRYPT_DATA_BLOB pfx{};
    const DWORD flags = EXPORT_PRIVATE_KEYS | REPORT_NO_PRIVATE_KEY | REPORT_NOT_ABLE_TO_EXPORT_PRIVATE_KEY;
    if (!PFXExportCertStoreEx(store, &pfx, kPfxPassword, nullptr, flags)) {
        *error = winError("PFXExportCertStoreEx");
        cleanup();
        return {};
    }
    result.resize(int(pfx.cbData));
    pfx.pbData = reinterpret_cast<BYTE *>(result.data());
    if (!PFXExportCertStoreEx(store, &pfx, kPfxPassword, nullptr, flags)) {
        *error = winError("PFXExportCertStoreEx");
        result.clear();
    }
    cleanup();
    return result;
}

bool importPfx(const QByteArray &pfx, QSslCertificate *cert, QSslKey *key)
{
    QBuffer buf;
    buf.setData(pfx);
    buf.open(QIODevice::ReadOnly);
    return QSslCertificate::importPkcs12(&buf, key, cert, nullptr, QString::fromWCharArray(kPfxPassword).toUtf8())
        && !cert->isNull();
}

} // namespace

bool Identity::load(QSslCertificate *cert, QSslKey *key, QString *error)
{
    const QString path = identityPath();
    QFile f(path);
    if (f.open(QIODevice::ReadOnly)) {
        const QByteArray pfx = dpapi(f.readAll(), false);
        f.close();
        if (!pfx.isEmpty() && importPfx(pfx, cert, key))
            return true;
        // Unreadable or corrupt: fall through and regenerate.
    }

    QString err;
    const QByteArray pfx = createSelfSignedPfx(&err);
    if (pfx.isEmpty()) {
        *error = err;
        return false;
    }
    if (!importPfx(pfx, cert, key)) {
        *error = QStringLiteral("Importing the generated certificate failed (TLS backend: %1).")
                     .arg(QSslSocket::activeBackend());
        return false;
    }
    QSaveFile out(path);
    if (out.open(QIODevice::WriteOnly)) {
        out.write(dpapi(pfx, true));
        out.commit();
    }
    return true;
}

QByteArray Identity::fingerprint(const QSslCertificate &cert)
{
    return QCryptographicHash::hash(cert.toDer(), QCryptographicHash::Sha256);
}

QString Identity::fingerprintText(const QSslCertificate &cert)
{
    const QString hex = QString::fromLatin1(fingerprint(cert).toHex().toUpper()).left(16);
    QStringList parts;
    for (int i = 0; i < hex.size(); i += 4)
        parts << hex.mid(i, 4);
    return parts.join(QLatin1Char('-'));
}

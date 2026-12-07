#include "Auth.h"
#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QUrl>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QNetworkProxy>
#include <QEventLoop>
#include <QTimer>
#include <QMutex>
#include <QMutexLocker>
#include <openssl/evp.h>
#include <openssl/rsa.h>
#include <openssl/bn.h>
#include <memory>

namespace msa {
namespace {
QByteArray decode(const QByteArray& text) {
    return QByteArray::fromBase64(text, QByteArray::Base64UrlEncoding | QByteArray::AbortOnBase64DecodingErrors);
}
QJsonObject object(const QByteArray& bytes) {
    return QJsonDocument::fromJson(bytes).object();
}
QMutex mutex;
QJsonArray keys;
qint64 cachedAt = 0;
QJsonArray refresh() {
    QNetworkAccessManager network;
    network.setProxy(QNetworkProxy::NoProxy);
    QNetworkRequest req{QUrl(qEnvironmentVariable("JWT_JWKS_URL"))};
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    auto* reply = network.get(req);
    QEventLoop loop;
    QTimer timer;
    timer.setSingleShot(true);
    QObject::connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    timer.start(3000);
    if (!reply->isFinished()) loop.exec();
    if (!reply->isFinished()) { reply->abort(); return {}; }
    if (reply->error() != QNetworkReply::NoError ||
        reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() != 200) return {};
    return object(reply->readAll()).value("keys").toArray();
}
QJsonObject keyFor(const QString& kid) {
    QMutexLocker lock(&mutex);
    const auto now = QDateTime::currentSecsSinceEpoch();
    const auto find = [&]() {
        for (const auto& value : keys) {
            const auto key = value.toObject();
            if (key.value("kid").toString() == kid && key.value("kty").toString() == "RSA" &&
                key.value("alg").toString() == "RS256" &&
                key.value("use").toString() == "sig") return key;
        }
        return QJsonObject{};
    };
    if (now - cachedAt < 60) {
        auto key = find();
        if (!key.isEmpty()) return key;
        if (now - cachedAt < 5) return {};
    }
    keys = refresh();
    cachedAt = now;
    return find();
}
bool verify(const QByteArray& input, const QByteArray& sig, const QJsonObject& key) {
    const auto n = decode(key.value("n").toString().toLatin1());
    const auto e = decode(key.value("e").toString().toLatin1());
    if (n.size() < 256 || e.isEmpty() || sig.isEmpty()) return false;
    auto* bn = BN_bin2bn(reinterpret_cast<const unsigned char*>(n.constData()), n.size(), nullptr);
    auto* be = BN_bin2bn(reinterpret_cast<const unsigned char*>(e.constData()), e.size(), nullptr);
    auto* rsa = RSA_new();
    if (!bn || !be || !rsa || RSA_set0_key(rsa, bn, be, nullptr) != 1) {
        BN_free(bn); BN_free(be); RSA_free(rsa); return false;
    }
    std::unique_ptr<EVP_PKEY, decltype(&EVP_PKEY_free)> pk(EVP_PKEY_new(), EVP_PKEY_free);
    if (!pk || EVP_PKEY_assign_RSA(pk.get(), rsa) != 1) { RSA_free(rsa); return false; }
    std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)> ctx(EVP_MD_CTX_new(), EVP_MD_CTX_free);
    return ctx && EVP_DigestVerifyInit(ctx.get(), nullptr, EVP_sha256(), nullptr, pk.get()) == 1 &&
           EVP_DigestVerify(ctx.get(), reinterpret_cast<const unsigned char*>(sig.constData()), sig.size(),
                            reinterpret_cast<const unsigned char*>(input.constData()), input.size()) == 1;
}
}
Auth authenticate(const QByteArray& authorization) {
    if (!authorization.startsWith("Bearer ") || authorization.size() > 16384) return {};
    const auto parts = authorization.mid(7).split('.');
    if (parts.size() != 3) return {};
    static const QRegularExpression base64url("^[A-Za-z0-9_-]+$");
    for (const auto& p : parts)
        if (!base64url.match(QString::fromLatin1(p)).hasMatch()) return {};
    const auto header = object(decode(parts[0]));
    const auto claims = object(decode(parts[1]));
    if (header.value("alg").toString() != "RS256" || header.value("kid").toString().isEmpty()) return {};
    const auto key = keyFor(header.value("kid").toString());
    if (key.isEmpty() || !verify(parts[0] + "." + parts[1], decode(parts[2]), key)) return {};
    const auto now = QDateTime::currentSecsSinceEpoch();
    const auto issuer = qEnvironmentVariable("JWT_ISSUER");
    const auto audience = qEnvironmentVariable("JWT_AUDIENCE");
    if (issuer.isEmpty() || audience.isEmpty() || claims.value("iss").toString() != issuer ||
        !claims.value("exp").isDouble() || claims.value("exp").toDouble() <= now ||
        (claims.contains("nbf") && (!claims.value("nbf").isDouble() || claims.value("nbf").toDouble() > now)) ||
        claims.value("typ").toString() != "Bearer") return {};
    const auto aud = claims.value("aud");
    if (aud.toString() != audience && !aud.toArray().contains(QJsonValue(audience))) return {};
    const auto subject = claims.value("sub").toString();
    static const QRegularExpression uuid("^[0-9a-fA-F]{8}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{12}$");
    if (!uuid.match(subject).hasMatch()) return {};
    const auto roles = claims.value("realm_access").toObject().value("roles").toArray();
    if (roles.contains(QJsonValue("admin"))) return {200, subject, true};
    if (roles.contains(QJsonValue("user"))) return {200, subject, false};
    return {403, {}, false};
}
}

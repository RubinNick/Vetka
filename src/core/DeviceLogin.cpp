#include "DeviceLogin.h"

#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUrlQuery>

namespace vetka {

namespace {

QString tr(const char *text)
{
    return QCoreApplication::translate("DeviceLogin", text);
}

// Vetka's registration at github.com (an "OAuth App" with device flow switched on).
const char GitHubClientId[] = "Ov23litofKMhXnttQhbR";

// What the token may do: read and write repositories, and push workflow files.
const char Scopes[] = "repo workflow";

QString describe(const QJsonObject &answer)
{
    const QString description = answer.value(QLatin1String("error_description")).toString();
    return description.isEmpty() ? answer.value(QLatin1String("error")).toString() : description;
}

} // namespace

namespace devicelogin {

QString clientId(const QString &host)
{
    const QString own = qEnvironmentVariable("VETKA_GITHUB_CLIENT_ID").trimmed();
    if (!own.isEmpty())
        return own;
    return QUrl(host).host().compare(QLatin1String("github.com"), Qt::CaseInsensitive) == 0
        ? QString::fromLatin1(GitHubClientId) : QString();
}

QUrl codeUrl(const QString &host)
{
    return QUrl(host + QStringLiteral("/login/device/code"));
}

QUrl tokenUrl(const QString &host)
{
    return QUrl(host + QStringLiteral("/login/oauth/access_token"));
}

QByteArray codeBody(const QString &clientId)
{
    QUrlQuery form;
    form.addQueryItem(QStringLiteral("client_id"), clientId);
    form.addQueryItem(QStringLiteral("scope"), QString::fromLatin1(Scopes));
    return form.toString(QUrl::FullyEncoded).toUtf8();
}

QByteArray tokenBody(const QString &clientId, const QString &deviceCode)
{
    QUrlQuery form;
    form.addQueryItem(QStringLiteral("client_id"), clientId);
    form.addQueryItem(QStringLiteral("device_code"), deviceCode);
    form.addQueryItem(QStringLiteral("grant_type"), QStringLiteral("urn:ietf:params:oauth:grant-type:device_code"));
    return form.toString(QUrl::FullyEncoded).toUtf8();
}

DeviceCode parseCode(const QByteArray &json)
{
    const QJsonObject answer = QJsonDocument::fromJson(json).object();
    DeviceCode code;
    code.deviceCode = answer.value(QLatin1String("device_code")).toString();
    code.userCode = answer.value(QLatin1String("user_code")).toString();
    code.verificationUrl = answer.value(QLatin1String("verification_uri")).toString();
    code.expiresInSeconds = answer.value(QLatin1String("expires_in")).toInt(900);
    code.intervalSeconds = qMax(1, answer.value(QLatin1String("interval")).toInt(5));
    if (!code.valid()) {
        code.error = describe(answer);
        if (code.error.isEmpty())
            code.error = tr("The host's answer was not understood.");
    }
    return code;
}

DeviceTokenAnswer parseToken(const QByteArray &json)
{
    using State = DeviceTokenAnswer::State;
    const QJsonObject answer = QJsonDocument::fromJson(json).object();
    DeviceTokenAnswer result;
    result.token = answer.value(QLatin1String("access_token")).toString();
    if (!result.token.isEmpty()) {
        result.state = State::Granted;
        return result;
    }
    const QString error = answer.value(QLatin1String("error")).toString();
    if (error == QLatin1String("authorization_pending")) {
        result.state = State::Pending;
    } else if (error == QLatin1String("slow_down")) {
        result.state = State::SlowDown;
        result.intervalSeconds = answer.value(QLatin1String("interval")).toInt();
    } else if (error == QLatin1String("access_denied")) {
        result.state = State::Denied;
        result.message = tr("The sign-in was cancelled in the browser.");
    } else if (error == QLatin1String("expired_token")) {
        result.state = State::Expired;
        result.message = tr("The code was not used in time. Start again to get a new one.");
    } else {
        result.state = State::Failed;
        result.message = describe(answer);
        if (result.message.isEmpty())
            result.message = tr("The host's answer was not understood.");
    }
    return result;
}

} // namespace devicelogin

} // namespace vetka

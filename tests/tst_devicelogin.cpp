#include "core/DeviceLogin.h"

#include <QtTest>

using namespace vetka;

namespace {

// The samples are JSON written with ' instead of ", to keep them readable in C++.
QByteArray js(const char *text)
{
    return QByteArray(text).replace('\'', '"');
}

} // namespace

class DeviceLoginTest : public QObject {
    Q_OBJECT

private slots:
    void knowsWhereItIsRegistered()
    {
        qunsetenv("VETKA_GITHUB_CLIENT_ID");
        QVERIFY(!devicelogin::clientId(QStringLiteral("https://github.com")).isEmpty());
        QVERIFY(devicelogin::clientId(QStringLiteral("https://git.example.com")).isEmpty());
        QVERIFY(devicelogin::clientId(QStringLiteral("https://gitlab.com")).isEmpty());
        qputenv("VETKA_GITHUB_CLIENT_ID", "own-id");
        QCOMPARE(devicelogin::clientId(QStringLiteral("https://git.example.com")), QStringLiteral("own-id"));
        qunsetenv("VETKA_GITHUB_CLIENT_ID");
    }

    void buildsRequests()
    {
        QCOMPARE(devicelogin::codeUrl(QStringLiteral("https://github.com")).toString(),
                 QStringLiteral("https://github.com/login/device/code"));
        QCOMPARE(devicelogin::tokenUrl(QStringLiteral("https://github.com")).toString(),
                 QStringLiteral("https://github.com/login/oauth/access_token"));
        QCOMPARE(devicelogin::codeBody(QStringLiteral("abc")), QByteArray("client_id=abc&scope=repo%20workflow"));
        const QByteArray body = devicelogin::tokenBody(QStringLiteral("abc"), QStringLiteral("dev1"));
        QVERIFY(body.startsWith("client_id=abc&device_code=dev1&grant_type="));
        QVERIFY(body.contains("device_code"));
    }

    void readsTheCode()
    {
        const DeviceCode code = devicelogin::parseCode(js(
            "{'device_code': '3584d83530557fdd1f46af8289938c8ef79f9dc5', 'user_code': 'WDJB-MJHT', "
            "'verification_uri': 'https://github.com/login/device', 'expires_in': 900, 'interval': 5}"));
        QVERIFY(code.valid());
        QCOMPARE(code.userCode, QStringLiteral("WDJB-MJHT"));
        QCOMPARE(code.verificationUrl, QStringLiteral("https://github.com/login/device"));
        QCOMPARE(code.intervalSeconds, 5);
        QCOMPARE(code.expiresInSeconds, 900);

        const DeviceCode refused = devicelogin::parseCode(js(
            "{'error': 'device_flow_disabled', 'error_description': 'Device Flow must be explicitly enabled for this App'}"));
        QVERIFY(!refused.valid());
        QCOMPARE(refused.error, QStringLiteral("Device Flow must be explicitly enabled for this App"));
        QVERIFY(!devicelogin::parseCode("<html>").error.isEmpty());
    }

    void readsTheTokenAnswers()
    {
        using State = DeviceTokenAnswer::State;
        QCOMPARE(devicelogin::parseToken(js("{'error': 'authorization_pending'}")).state, State::Pending);
        const DeviceTokenAnswer slow = devicelogin::parseToken(js("{'error': 'slow_down', 'interval': 10}"));
        QCOMPARE(slow.state, State::SlowDown);
        QCOMPARE(slow.intervalSeconds, 10);
        QCOMPARE(devicelogin::parseToken(js("{'error': 'access_denied'}")).state, State::Denied);
        QCOMPARE(devicelogin::parseToken(js("{'error': 'expired_token'}")).state, State::Expired);
        const DeviceTokenAnswer other = devicelogin::parseToken(
            js("{'error': 'incorrect_client_credentials', 'error_description': 'The client_id is not valid.'}"));
        QCOMPARE(other.state, State::Failed);
        QCOMPARE(other.message, QStringLiteral("The client_id is not valid."));
        QCOMPARE(devicelogin::parseToken("nonsense").state, State::Failed);

        const DeviceTokenAnswer granted = devicelogin::parseToken(
            js("{'access_token': 'gho_16C7e42F292c6912E7710c838347Ae178B4a', 'token_type': 'bearer', 'scope': 'repo,workflow'}"));
        QCOMPARE(granted.state, State::Granted);
        QCOMPARE(granted.token, QStringLiteral("gho_16C7e42F292c6912E7710c838347Ae178B4a"));
    }
};

QTEST_GUILESS_MAIN(DeviceLoginTest)
#include "tst_devicelogin.moc"

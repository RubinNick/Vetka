#pragma once

#include <QByteArray>
#include <QString>
#include <QUrl>

// Signing in through the browser, the way GitHub calls "device flow":
//   1. Vetka asks the host for a short code and shows it.
//   2. The user opens a page of the host in the browser, types the code and approves.
//   3. Meanwhile Vetka asks the host every few seconds "approved yet?" and at the end
//      receives a token, which is stored exactly like a token typed by hand.
// Here is the part that needs no network and no window: addresses, what to send, and how to
// read the answers.
namespace vetka {

// The answer to step 1.
struct DeviceCode
{
    QString deviceCode;      // secret; Vetka sends it back when asking for the token
    QString userCode;        // what the user types in the browser, for example "WDJB-MJHT"
    QString verificationUrl; // the page to open
    int expiresInSeconds = 900;
    int intervalSeconds = 5; // how long to wait between two questions
    QString error;           // set when the host refused

    bool valid() const { return !deviceCode.isEmpty() && !userCode.isEmpty() && !verificationUrl.isEmpty(); }
};

// One answer to the question "approved yet?".
struct DeviceTokenAnswer
{
    enum class State {
        Pending,  // not approved yet, ask again
        SlowDown, // asked too often; wait longer (see intervalSeconds) and ask again
        Granted,  // done, "token" is set
        Denied,   // the user pressed Cancel in the browser
        Expired,  // the code was not used in time
        Failed,   // anything else; "message" explains
    };
    State state = State::Failed;
    QString token;
    QString message;
    int intervalSeconds = 0; // only with SlowDown, when the host names a new waiting time
};

namespace devicelogin {

// The id under which Vetka is registered at the host; empty when browser sign-in is not
// available there. The id is public, not a secret. It belongs to github.com only; for another
// GitHub server set the environment variable VETKA_GITHUB_CLIENT_ID to an id registered there.
QString clientId(const QString &host);

QUrl codeUrl(const QString &host);
QUrl tokenUrl(const QString &host);
// What to send (as a web form) to the two addresses.
QByteArray codeBody(const QString &clientId);
QByteArray tokenBody(const QString &clientId, const QString &deviceCode);

DeviceCode parseCode(const QByteArray &json);
DeviceTokenAnswer parseToken(const QByteArray &json);

} // namespace devicelogin

} // namespace vetka

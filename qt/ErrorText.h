#ifndef DIGIASSET_QT_ERRORTEXT_H
#define DIGIASSET_QT_ERRORTEXT_H

#include "DigiByteCore.h"
#include <QRegularExpression>
#include <QString>

/**
 * What to show the user for anything thrown while talking to the daemon.  Besides the errors the
 * daemon reports(DigiByteException), jsoncpp throws when a reply is not the shape we expect.  Nothing
 * may escape a Qt slot or the whole app closes, so the tabs catch std::exception and use this.
 */
inline QString errorText(const std::exception& e) {
    const DigiByteException* reported = dynamic_cast<const DigiByteException*>(&e);
    if (reported != nullptr) {
        //connection errors quote the address, which has the rpc username and password in it
        static const QRegularExpression login("://[^@/\\s]*@");
        return QString::fromStdString(reported->getMessage()).replace(login, "://");
    }
    return QString("the daemon sent a reply this app does not understand (%1)").arg(e.what());
}

/**
 * True if the daemon itself refused the command, or it was never reached.  After a timeout or an
 * unreadable reply we can not tell: the daemon may have carried the command out.
 */
inline bool certainlyFailed(const std::exception& e) {
    const DigiByteException* reported = dynamic_cast<const DigiByteException*>(&e);
    if (reported == nullptr) return false;
    if (reported->getCode() == Errors::ERROR_CLIENT_INVALID_RESPONSE) return false;
    if (reported->getCode() == Errors::ERROR_CLIENT_CONNECTOR) {
        return reported->getMessage().find("Could not connect") != std::string::npos;
    }
    return true;
}

/**
 * Same as errorText, for commands that write to the blockchain.  Calling it a failure when it may
 * have worked would invite the user to do it twice.
 */
inline QString writeErrorText(const QString& action, const std::exception& e) {
    if (certainlyFailed(e)) return action + " failed: " + errorText(e);
    return action + " may have gone through.  Check the History tab before trying again.  (" + errorText(e) + ")";
}

#endif //DIGIASSET_QT_ERRORTEXT_H

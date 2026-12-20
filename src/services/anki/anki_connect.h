// SPDX-License-Identifier: GPL-3.0-or-later
//
// Every request is one POST of a JSON object:
//   {"action": <action>, "version": 6, "params": <params>?, "key": <api key>?}
// "params" is omitted when the caller passes nothing and "key" when the API
// key is empty. The Content-Type is application/json and the transfer times
// out after config.timeout_ms.
//
// The response is read regardless of the HTTP status. A JSON object with a
// string "error" fails with that text. Any other JSON object, including one
// with "error": null, succeeds with its "result" member, or with null when the
// member is missing. A response that is not a JSON object counts as an empty
// object and succeeds with null. Bytes that are not JSON fail with the
// parser's message.
//
// Only a string "error" member is an AnkiConnect error; every other failure
// sets AnkiConnectResult::unreachable.
//
// Only transport failures (no HTTP response: refused connection, timeout,
// malformed URL) fail without parsing the body. The malformed URL message is
// "Invalid URL specified"; transport and parser messages come from Qt and are
// not translated.

#pragma once

#include <QJsonObject>
#include <QJsonValue>
#include <QNetworkAccessManager>
#include <QObject>

#include <functional>
#include <optional>
#include <string>

namespace niratan::anki {

struct AnkiConnectConfig {
    std::string url = "http://127.0.0.1:8765";
    // The stored config's timeout field is not used for requests.
    int timeout_ms = 10000;
    // Omitted from the request body when empty.
    std::optional<std::string> api_key;
};

struct AnkiConnectResult {
    bool ok = false;
    // The "result" member of a successful response. Undefined when the
    // member is absent and Null when it is JSON null.
    QJsonValue result;
    // Empty on success; the AnkiConnect error text, the transport message or
    // the parser message on failure.
    std::string error;
    // A failure that is not an AnkiConnect error: no HTTP response, a
    // malformed URL or a body that is not JSON. False on success and for a
    // string "error" member.
    bool unreachable = false;

    bool operator==(const AnkiConnectResult&) const = default;
};

class AnkiConnectClient : public QObject {
    Q_OBJECT

   public:
    using Callback = std::function<void(AnkiConnectResult)>;

    explicit AnkiConnectClient(AnkiConnectConfig config, QObject* parent = nullptr);
    ~AnkiConnectClient() override;

    // The callback runs once on the client's thread. The client must outlive
    // the request; a pending callback is dropped with it.
    void request(std::string action, std::optional<QJsonObject> params, Callback callback);

   private:
    AnkiConnectConfig config_;
    QNetworkAccessManager network_;
};

}  // namespace niratan::anki

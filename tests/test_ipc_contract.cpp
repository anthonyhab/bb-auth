#include "../src/common/Constants.hpp"
#include "../src/core/agent/MessageRouter.hpp"
#include "../src/core/ipc/IpcServer.hpp"

#include <QtTest/QtTest>

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QFile>
#include <QTemporaryDir>
#include <QThread>

#include <atomic>
#include <barrier>
#include <memory>

namespace bb {

    namespace {

#define REQUIRE_LOCAL_SOCKET_LISTENING(fixture)                                                                                                                  \
    do {                                                                                                                                                        \
        if (!(fixture).start()) {                                                                                                                               \
            QSKIP(qPrintable(QStringLiteral("Skipping local-socket-dependent test: %1").arg((fixture).errorString())));                                        \
        }                                                                                                                                                       \
    } while (false)

        class IpcContractFixture {
          public:
            bool start() {
                if (!m_tempDir.isValid()) {
                    m_error = "failed to create temporary directory";
                    return false;
                }

                m_socketPath = m_tempDir.path() + "/ipc-contract.sock";
                QLocalServer::removeServer(m_socketPath);

                QLocalServer probe;
                if (!probe.listen(m_socketPath)) {
                    m_error = probe.errorString();
                    return false;
                }
                probe.close();
                QLocalServer::removeServer(m_socketPath);

                m_server.setMessageHandler([this](QLocalSocket* socket, const QString& type, const QJsonObject& msg) {
                    if (!m_router.dispatch(socket, type, msg)) {
                        m_server.sendJson(socket, QJsonObject{{"type", "error"}, {"message", "Unknown type"}});
                    }
                });
                m_router.registerHandler("ping", [this](QLocalSocket* socket, const QJsonObject&) { m_server.sendJson(socket, QJsonObject{{"type", "pong"}}); });

                if (!m_server.start(m_socketPath)) {
                    m_error = "failed to start ipc server";
                    return false;
                }

                m_client.connectToServer(m_socketPath);
                if (!m_client.waitForConnected(1000)) {
                    m_error = m_client.errorString();
                    return false;
                }

                return true;
            }

            QString errorString() const {
                return m_error;
            }

            QLocalSocket& client() {
                return m_client;
            }

            QString socketPath() const {
                return m_socketPath;
            }

            bb::IpcServer& server() {
                return m_server;
            }

            QJsonObject readJsonLine(int timeoutMs = 1000) {
                QByteArray   line;
                QElapsedTimer timer;
                timer.start();

                while (timer.elapsed() < timeoutMs) {
                    line.append(m_client.readAll());
                    if (line.contains('\n')) {
                        break;
                    }

                    QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
                    m_client.waitForReadyRead(20);
                }

                if (!line.contains('\n')) {
                    return QJsonObject{};
                }

                const qsizetype newline = line.indexOf('\n');
                const auto      json    = QJsonDocument::fromJson(line.left(newline).trimmed());
                return json.isObject() ? json.object() : QJsonObject{};
            }

          private:
            bb::IpcServer         m_server;
            bb::agent::MessageRouter m_router;
            QTemporaryDir         m_tempDir;
            QString               m_socketPath;
            QString               m_error;
            QLocalSocket          m_client;
        };

    } // namespace

    class IpcContractTest : public QObject {
        Q_OBJECT

      private slots:
        void invalidJson_returnsError();
        void missingType_returnsError();
        void unknownType_returnsError();
        void oversizedBufferedInput_disconnectsClient();
        void incompleteFrame_disconnectsAfterTimeout();
        void secondStart_onLiveSocket_failsAndKeepsOriginal();
        void start_onStaleSocketFile_succeeds();
        void start_preservesUnrelatedFiles();
        void concurrentStart_onlyOneListener();
        void restart_afterStop_succeeds();
    };

    void IpcContractTest::invalidJson_returnsError() {
        IpcContractFixture fixture;
        REQUIRE_LOCAL_SOCKET_LISTENING(fixture);

        auto& socket = fixture.client();
        QVERIFY(socket.write("{\"type\":\n") > 0);
        QVERIFY(socket.waitForBytesWritten(1000));

        const auto reply = fixture.readJsonLine();
        QVERIFY(!reply.isEmpty());
        QCOMPARE(reply.value("type").toString(), QString("error"));
        QCOMPARE(reply.value("message").toString(), QString("Invalid JSON"));
    }

    void IpcContractTest::missingType_returnsError() {
        IpcContractFixture fixture;
        REQUIRE_LOCAL_SOCKET_LISTENING(fixture);

        auto& socket = fixture.client();
        QVERIFY(socket.write("{\"hello\":\"world\"}\n") > 0);
        QVERIFY(socket.waitForBytesWritten(1000));

        const auto reply = fixture.readJsonLine();
        QVERIFY(!reply.isEmpty());
        QCOMPARE(reply.value("type").toString(), QString("error"));
        QCOMPARE(reply.value("message").toString(), QString("Missing type field"));
    }

    void IpcContractTest::unknownType_returnsError() {
        IpcContractFixture fixture;
        REQUIRE_LOCAL_SOCKET_LISTENING(fixture);

        auto& socket = fixture.client();
        QVERIFY(socket.write("{\"type\":\"unknown.event\"}\n") > 0);
        QVERIFY(socket.waitForBytesWritten(1000));

        const auto reply = fixture.readJsonLine();
        QVERIFY(!reply.isEmpty());
        QCOMPARE(reply.value("type").toString(), QString("error"));
        QCOMPARE(reply.value("message").toString(), QString("Unknown type"));
    }

    void IpcContractTest::oversizedBufferedInput_disconnectsClient() {
        IpcContractFixture fixture;
        REQUIRE_LOCAL_SOCKET_LISTENING(fixture);

        auto&      socket    = fixture.client();
        QByteArray oversized(static_cast<qsizetype>(MAX_MESSAGE_SIZE + 1), 'x');
        QVERIFY(socket.write(oversized) == oversized.size());
        QVERIFY(socket.waitForBytesWritten(1000));

        QTRY_COMPARE(socket.state(), QLocalSocket::UnconnectedState);
    }

    void IpcContractTest::incompleteFrame_disconnectsAfterTimeout() {
        IpcContractFixture fixture;
        REQUIRE_LOCAL_SOCKET_LISTENING(fixture);

        fixture.server().setIncompleteFrameTimeoutMs(60);

        // A frame with no terminating newline that the peer never completes: the slow-drip
        // attack the timeout defends against (F6).
        auto& socket = fixture.client();
        QVERIFY(socket.write("{\"type\":\"ping\"") > 0);
        QVERIFY(socket.waitForBytesWritten(1000));

        // The server drops the connection once the incomplete frame ages past the timeout.
        QTRY_COMPARE_WITH_TIMEOUT(socket.state(), QLocalSocket::UnconnectedState, 2000);
    }

    // @lat: [[tests#Daemon lifecycle#Live socket never hijacked]]
    void IpcContractTest::secondStart_onLiveSocket_failsAndKeepsOriginal() {
        IpcContractFixture fixture;
        REQUIRE_LOCAL_SOCKET_LISTENING(fixture);

        // A second daemon racing onto the same path must fail closed — never
        // unlink the live socket and hijack the path from the running agent.
        IpcServer usurper;
        QVERIFY(!usurper.start(fixture.socketPath()));

        // The original server is untouched and still serving.
        auto& socket = fixture.client();
        QVERIFY(socket.write("{\"type\":\"ping\"}\n") > 0);
        QVERIFY(socket.waitForBytesWritten(1000));
        const auto reply = fixture.readJsonLine();
        QCOMPARE(reply.value("type").toString(), QString("pong"));
    }

    // @lat: [[tests#Daemon lifecycle#Stale socket reclaimed]]
    void IpcContractTest::start_onStaleSocketFile_succeeds() {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());
        const QString socketPath = tempDir.path() + "/stale.sock";

        // A dead daemon leaves the socket node behind — the next start must
        // reclaim it rather than refuse forever.
        QLocalServer stale;
        const QString original = tempDir.path() + "/original.sock";
        QVERIFY(stale.listen(original));
        QVERIFY(QFile::rename(original, socketPath));
        stale.close();

        IpcServer server;
        QVERIFY(server.start(socketPath));
        server.stop();
    }

    // @lat: [[tests#Daemon lifecycle#Unrelated files preserved]]
    void IpcContractTest::start_preservesUnrelatedFiles() {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());
        const QString socketPath = tempDir.path() + "/occupied.sock";
        QFile file(socketPath);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write("keep"), 4);
        file.close();

        IpcServer server;
        QVERIFY(!server.start(socketPath));
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), QByteArray("keep"));
    }

    // @lat: [[tests#Daemon lifecycle#Concurrent starts have one winner]]
    void IpcContractTest::concurrentStart_onlyOneListener() {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());
        const QString socketPath = tempDir.path() + "/race.sock";

        for (int i = 0; i < 16; ++i) {
            std::barrier gate(2);
            std::atomic_int winners = 0;
            auto contender = [&] {
                IpcServer server;
                gate.arrive_and_wait();
                if (server.start(socketPath))
                    ++winners;
                // Both attempts must finish before the winner stops listening.
                gate.arrive_and_wait();
            };
            std::unique_ptr<QThread> other(QThread::create(contender));
            other->start();
            contender();
            other->wait();
            QCOMPARE(winners.load(), 1);
        }
    }

    void IpcContractTest::restart_afterStop_succeeds() {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());
        const QString socketPath = tempDir.path() + "/restart.sock";

        IpcServer first;
        QVERIFY(first.start(socketPath));
        first.stop();

        // Shutdown→startup race: the replacement daemon must bind cleanly.
        IpcServer second;
        QVERIFY(second.start(socketPath));
        second.stop();
    }

} // namespace bb

int runIpcContractTests(int argc, char** argv) {
    bb::IpcContractTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "test_ipc_contract.moc"

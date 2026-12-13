// A hub's AI set in the window (#329): AI… beside the hub, the form as the hub
// says it stands, a yes asked with the books that wait before hosted work is
// allowed, the key kept on the hub and gone from the form only once the change
// is made, and a Test the hub runs. Below it, the model the hub sees a phone's
// photos with (#457), set and tested the same way.
//
// The hub is in this process, in temporary folders (hubhere.h), its keys in a
// place of the test's own.

#include <QJsonObject>
#include <QQuickStyle>
#include <QtTest>
#include <memory>

#include "desk.h"
#include "hubai.h"
#include "hubdesk.h"
#include "hubhere.h"
#include "hubsecrets.h"
#include "secretstore.h"

using namespace Qt::StringLiterals;
using HubTests::HubHere;

namespace {

constexpr int slow = 30000;
const QString secret = u"sk-window-secret-0815"_s;

} // namespace

class HubAiPanelTests : public QObject {
    Q_OBJECT

    static QQuickItem *onScreen(const Desk &desk, const QString &name) {
        QList<QQuickItem *> items{desk.window->contentItem()};
        while (!items.isEmpty()) {
            QQuickItem *item = items.takeFirst();
            if (!item->isVisible())
                continue;
            if (item->objectName() == name && item->width() > 0 && item->height() > 0)
                return item;
            items << item->childItems();
        }
        return nullptr;
    }
    static QVariant value(const Desk &desk, const QString &name, const char *property) {
        QObject *found = desk.find(name);
        return found ? found->property(property) : QVariant();
    }
    static bool idle(const Desk &desk) {
        return QTest::qWaitFor([&] { return desk.hubsDesk->doing().isEmpty(); }, slow);
    }
    static void press(const Desk &desk, const QString &name) {
        QTRY_VERIFY_WITH_TIMEOUT(onScreen(desk, name) != nullptr, 5000);
        QVERIFY(onScreen(desk, name)->isEnabled());
        QVERIFY(QMetaObject::invokeMethod(onScreen(desk, name), "clicked"));
    }
    static void put(const Desk &desk, const QString &name, const char *property, const QVariant &given) {
        QObject *found = desk.find(name);
        QVERIFY2(found, qPrintable(name));
        QVERIFY(found->setProperty(property, given));
    }

    // A hub in this process whose AI is set from the window, its keys in `secrets`.
    struct AiHub {
        SessionSecrets keyring;
        std::unique_ptr<HubSecrets> secrets;
        std::unique_ptr<HubAi> ai;
        QString state;

        AiHub() = default;
        AiHub(const AiHub &) = delete;
        AiHub &operator=(const AiHub &) = delete;
        AiHub(AiHub &&) = delete;
        AiHub &operator=(AiHub &&) = delete;
        ~AiHub() { Secrets::useInstead(nullptr); }
    };

    // The Hubs panel open on the AI page of a hub of `set`'s.
    static void openAi(Desk &desk, AiHub &set) {
        auto made = std::make_unique<HubHere>();
        HubHere *hub = made.get();
        const QString why = hub->start();
        QVERIFY2(why.isEmpty(), qPrintable(why));
        set.state = hub->dir.filePath(u"ai-state"_s);
        QVERIFY(QDir().mkpath(set.state));
        set.secrets = std::make_unique<HubSecrets>(HubPlace({.state = set.state, .runtime = set.state, .credentials = {}}), set.keyring);
        Secrets::useInstead(set.secrets.get());
        set.ai =
            std::make_unique<HubAi>(HubAi::Parts{.settings = set.state + u"/config.json"_s,
                                                 .state = set.state,
                                                 .secrets = *set.secrets,
                                                 .waiting = [] { return HubAi::Waiting{.books = 7, .requests = 21, .characters = 90000}; },
                                                 .changing = [] {},
                                                 .changed = [] {}});
        set.ai->addTo(hub->requests);
        desk.hubsDesk.emplace(std::move(made));
        QVERIFY2(desk.show(), qPrintable(desk.warnings.join('\n')));
        desk.hubsDesk->link("hub", "laptop");
        QVERIFY(idle(desk));
        desk.call("showHubs");
        QVERIFY(desk.waitForPopup());
        QVERIFY(idle(desk));
        QTRY_VERIFY(onScreen(desk, "hubShowAi") != nullptr);
        QTest::keyClick(desk.window, Qt::Key_I);
        QTRY_VERIFY(onScreen(desk, "hubAiProvider") != nullptr);
    }

private slots:
    void initTestCase() { QQuickStyle::setStyle("Material"); }

    void theAiIsSetAfterAYesToHostedWork() {
        Desk desk("en", {}, false);
        AiHub set;
        openAi(desk, set);
        if (QTest::currentTestFailed())
            return;
        HubSecrets *secrets = set.secrets.get();
        // A fresh hub: Ollama on the hub itself.
        QCOMPARE(value(desk, "hubAiProvider", "currentText").toString(), u"Ollama"_s);
        put(desk, "hubAiProvider", "currentIndex", 3);
        put(desk, "hubAiAddress", "text", u"https://ai.example.invalid/v1"_s);
        put(desk, "hubAiKey", "text", secret);
        put(desk, "hubAiHosted", "checked", true);
        press(desk, "hubAiSave");
        QVERIFY(idle(desk));
        QTRY_VERIFY(onScreen(desk, "hubAiConfirm") != nullptr);
        const QString asked = onScreen(desk, "hubAiConfirm")->property("text").toString();
        QVERIFY2(asked.contains(u"7 books wait"_s) && asked.contains(u"90,000"_s) && asked.contains(u"ai.example.invalid"_s),
                 qPrintable(asked));
        // The form is as it was, key and all, and nothing is kept on the hub yet.
        QCOMPARE(value(desk, "hubAiProvider", "currentIndex").toInt(), 3);
        QCOMPARE(value(desk, "hubAiKey", "text").toString(), secret);
        QVERIFY(secrets->get(u"ai-server:https://ai.example.invalid/v1"_s).isEmpty());
        press(desk, "hubAiAllow");
        QVERIFY(idle(desk));
        QVERIFY2(!desk.hubsDesk->failed(), qPrintable(desk.hubsDesk->status()));
        QTRY_COMPARE(value(desk, "hubAiKey", "text").toString(), QString());
        QCOMPARE(secrets->get(u"ai-server:https://ai.example.invalid/v1"_s), secret);
        QCOMPARE(value(desk, "hubAiProvider", "currentIndex").toInt(), 3);
        QTRY_VERIFY(onScreen(desk, "hubAiChanged") != nullptr);
        QVERIFY(onScreen(desk, "hubAiChanged")->property("text").toString().contains(u"laptop"_s));
        // Hosted work taken back, then tested: the hub refuses to send there without a yes to the one test.
        put(desk, "hubAiHosted", "checked", false);
        press(desk, "hubAiSave");
        QVERIFY(idle(desk));
        press(desk, "hubAiTest");
        QVERIFY(idle(desk));
        QTRY_VERIFY(onScreen(desk, "hubAiTestOnce") != nullptr);
        QVERIFY(onScreen(desk, "hubAiTested")->property("text").toString().contains(u"someone else's computer"_s));
        QVERIFY2(desk.warnings.isEmpty(), qPrintable(desk.warnings.join('\n')));
    }

    void theModelThatSeesPicturesIsSetBelowIt() {
        Desk desk("en", {}, false);
        AiHub set;
        openAi(desk, set);
        if (QTest::currentTestFailed())
            return;
        QTRY_VERIFY(onScreen(desk, "hubPicturesProvider") != nullptr);
        // A fresh hub: its AI server sees them.
        QCOMPARE(value(desk, "hubPicturesProvider", "currentText").toString(), u"The hub's AI server"_s);
        QVERIFY(onScreen(desk, "hubPicturesKey") == nullptr);
        put(desk, "hubPicturesProvider", "currentIndex", 1);
        put(desk, "hubPicturesAddress", "text", u"http://gpu.home.arpa:11434"_s);
        put(desk, "hubPicturesModel", "text", u"qwen2.5vl"_s);
        put(desk, "hubPicturesKey", "text", secret);
        press(desk, "hubPicturesSave");
        QVERIFY(idle(desk));
        QVERIFY2(!desk.hubsDesk->failed(), qPrintable(desk.hubsDesk->status()));
        // Saved at once, with no count of books asked; the key kept on the hub and gone from the form.
        QVERIFY(onScreen(desk, "hubAiConfirm") == nullptr);
        QTRY_COMPARE(value(desk, "hubPicturesKey", "text").toString(), QString());
        QCOMPARE(set.secrets->get(u"ai-server:http://gpu.home.arpa:11434/v1"_s), secret);
        QCOMPARE(set.ai->status().value("pictures"_L1).toObject().value("model"_L1).toString(), u"qwen2.5vl"_s);
        // The quick model is as it was.
        QCOMPARE(value(desk, "hubAiProvider", "currentText").toString(), u"Ollama"_s);
        QVERIFY2(desk.warnings.isEmpty(), qPrintable(desk.warnings.join('\n')));
    }
};

QTEST_MAIN(HubAiPanelTests)
#include "hubaipanel_tests.moc"

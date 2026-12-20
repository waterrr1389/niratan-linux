// SPDX-License-Identifier: GPL-3.0-or-later

#include "models/sasayaki/sasayaki_settings.h"

#include <QTest>

#include <optional>
#include <string>

using niratan::sasayaki::sasayaki_color_hex;

class SasayakiSettingsTest : public QObject {
    Q_OBJECT

   private slots:
    void colorHex_data();
    void colorHex();
};

void SasayakiSettingsTest::colorHex_data() {
    QTest::addColumn<QString>("input");
    QTest::addColumn<QString>("expected");
    QTest::addColumn<bool>("decodes");

    QTest::newRow("six digits") << "#87CFFA"
                                << "#87CFFA" << true;
    QTest::newRow("six digits lower case") << "#87cffa"
                                           << "#87CFFA" << true;
    QTest::newRow("six digits without hash") << "87CFFA"
                                             << "#87CFFA" << true;
    QTest::newRow("eight digits keep alpha") << "#87CFFA66"
                                             << "#87CFFA66" << true;
    QTest::newRow("opaque alpha is omitted") << "#112233FF"
                                             << "#112233" << true;
    QTest::newRow("lower case opaque alpha is omitted") << "#112233ff" << "#112233" << true;
    QTest::newRow("zero alpha is kept") << "#00000000"
                                        << "#00000000" << true;
    QTest::newRow("three digits expand") << "#ABC"
                                         << "#AABBCC" << true;
    QTest::newRow("four digits expand") << "#a1b2"
                                        << "#AA11BB22" << true;
    QTest::newRow("whitespace is trimmed") << "  #AbCdEf\n\t"
                                           << "#ABCDEF" << true;
    QTest::newRow("eight digits without hash") << "11223344"
                                               << "#11223344" << true;
    QTest::newRow("empty") << ""
                           << "" << false;
    QTest::newRow("hash only") << "#"
                               << "" << false;
    QTest::newRow("spaces only") << "   "
                                 << "" << false;
    QTest::newRow("non-hex digit") << "#12G456"
                                   << "" << false;
    QTest::newRow("five digits") << "#12345"
                                 << "" << false;
    QTest::newRow("seven digits") << "#1234567"
                                  << "" << false;
    QTest::newRow("nine digits") << "#123456789"
                                 << "" << false;
    QTest::newRow("two hashes") << "##123456"
                                << "" << false;
    QTest::newRow("word") << "red"
                          << "" << false;
    QTest::newRow("full width digits") << "#１２３"
                                       << "" << false;
}

void SasayakiSettingsTest::colorHex() {
    QFETCH(QString, input);
    QFETCH(QString, expected);
    QFETCH(bool, decodes);

    const std::optional<std::string> normalized = sasayaki_color_hex(input.toStdString());
    if (!decodes) {
        QVERIFY(!normalized.has_value());
        return;
    }
    QVERIFY(normalized.has_value());
    QCOMPARE(QString::fromStdString(*normalized), expected);
}

QTEST_APPLESS_MAIN(SasayakiSettingsTest)
#include "tst_sasayaki_settings.moc"

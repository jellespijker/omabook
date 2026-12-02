#pragma once

// An EAN-13 barcode drawn for the tests (#382), bar by bar from the standard's
// tables and with no barcode library, so that what reads it is checked by
// something written apart from it. The thirteen digits are drawn as given,
// the last one too: a wrong check digit is drawn wrong.

#include <QImage>
#include <QPainter>
#include <QString>
#include <array>

namespace Ean13 {

// The 95 modules of the thirteen digits, '1' for a dark one.
inline QString modules(const QString &digits) {
    // A digit on the left with odd parity; with even parity it is the right
    // one's modules read backwards, and on the right these with dark and light swapped.
    static constexpr std::array<const char *, 10> odd{"0001101", "0011001", "0010011", "0111101", "0100011",
                                                      "0110001", "0101111", "0111011", "0110111", "0001011"};
    // Which of the six digits on the left are even, by the first digit, which has no bars of its own.
    static constexpr std::array<const char *, 10> parities{"LLLLLL", "LLGLGG", "LLGGLG", "LLGGGL", "LGLLGG",
                                                           "LGGLLG", "LGGGLL", "LGLGLG", "LGLGGL", "LGGLGL"};
    const auto right = [](int digit) {
        QString swapped;
        for (const QChar module : QString::fromLatin1(odd.at(digit)))
            swapped += module == '1' ? '0' : '1';
        return swapped;
    };
    const auto even = [&right](int digit) {
        QString backwards = right(digit);
        std::ranges::reverse(backwards);
        return backwards;
    };
    const QString parity = QString::fromLatin1(parities.at(digits.at(0).digitValue()));
    QString drawn = "101";
    for (int place = 1; place <= 6; ++place) {
        const int digit = digits.at(place).digitValue();
        drawn += parity.at(place - 1) == 'L' ? QString::fromLatin1(odd.at(digit)) : even(digit);
    }
    drawn += "01010";
    for (int place = 7; place <= 12; ++place)
        drawn += right(digits.at(place).digitValue());
    return drawn + "101";
}

// The barcode as a picture: dark bars on white, `module` pixels to a module,
// with the light margins a reader looks for beside it and a little above and below.
inline QImage picture(const QString &digits, int module = 3, int height = 120) {
    const QString drawn = modules(digits);
    constexpr int before = 11;
    constexpr int after = 7;
    QImage image((before + drawn.size() + after) * module, height + 4 * module, QImage::Format_RGB32);
    image.fill(Qt::white);
    QPainter painter(&image);
    for (int at = 0; at < drawn.size(); ++at)
        if (drawn.at(at) == '1')
            painter.fillRect((before + at) * module, 2 * module, module, height, Qt::black);
    return image;
}

} // namespace Ean13

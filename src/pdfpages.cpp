#include "pdfpages.h"

#include <algorithm>
#include <cmath>

#include "formatreaders.h"

PdfPages::Opened PdfPages::open(const QString &path) {
    return openPdfPages(path).transform([](std::unique_ptr<Document> pdf) { return std::shared_ptr<const Document>(std::move(pdf)); });
}

QList<QSizeF> PdfPages::sizes(const Document &pdf) {
    QList<QSizeF> sizes;
    sizes.reserve(pdf.count());
    for (int page = 0; page < pdf.count(); ++page)
        sizes.append(pdf.pageSize(page));
    return sizes;
}

int PdfPages::width(QSizeF size, double wanted) {
    constexpr double narrowest = 64;
    double most = widest;
    if (!size.isEmpty())
        most = std::min(most, std::floor(std::sqrt(static_cast<double>(mostPixels) * size.width() / size.height())));
    return static_cast<int>(std::lround(std::clamp(wanted, narrowest, std::max(narrowest, most))));
}

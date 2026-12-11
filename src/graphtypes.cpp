#include <QQmlEngine>
#include <QUrl>

#include "annotationfinder.h"
#include "annotationlayerview.h"
#include "chronologycanvas.h"
#include "chronologyhistorydesk.h"
#include "chronologymodel.h"
#include "chronologyproposals.h"
#include "dictationkeys.h"
#include "graphkinds.h"
#include "graphmodel.h"
#include "graphtenants.h"
#include "heldkeys.h"
#include "inksurface.h"
#include "loansview.h"
#include "marginnotes.h"
#include "meaningfinder.h"
#include "modelhelp.h"
#include "modelsearch.h"
#include "pdfpageitem.h"
#include "qrview.h"
#include "readingstatsview.h"
#include "referencechoicedesk.h"
#include "scancamera.h"
#include "shelfkit/quick/graphcanvas.h"

void registerGraphTypes() {
    // Once, however many backends are made; a static's first use is the
    // one that runs it, whichever thread gets there.
    [[maybe_unused]] static const bool registered = [] {
        qmlRegisterType<GraphBrowser>("Omabook", 1, 0, "GraphBrowser");
        qmlRegisterType<shelfkit::GraphCanvas>("Omabook", 1, 0, "GraphCanvas");
        qmlRegisterType<GraphMark>("Omabook", 1, 0, "GraphMark");
        qmlRegisterType<GraphTenants>("Omabook", 1, 0, "GraphTenants");
        qmlRegisterType<ChronologyBrowser>("Omabook", 1, 0, "ChronologyBrowser");
        qmlRegisterType<ChronologyCanvas>("Omabook", 1, 0, "ChronologyCanvas");
        // The branches the AI proposed, to take or not (#171).
        qmlRegisterType<ChronologyProposals>("Omabook", 1, 0, "ChronologyProposals");
        // An event's date looked up in Wikidata, and the word on it (#321).
        qmlRegisterType<ChronologyHistory>("Omabook", 1, 0, "ChronologyHistory");
        // A thing's pages of a reference work to choose among, and the word on them (#451).
        qmlRegisterType<ReferenceChoice>("Omabook", 1, 0, "ReferenceChoice");
        // The ink surface, for the window and for plugins' panels (#78).
        registerInkTypes();
        // A page of a PDF, for plugins' views and panels (#304).
        qmlRegisterType<PdfPageItem>("Omabook", 1, 0, "PdfPage");
        // The open book's margin notes, for the reading view (#82).
        qmlRegisterType<MarginNotes>("Omabook", 1, 0, "MarginNotes");
        // What was written in the open book, found by its words, for the reader's Find (#115).
        qmlRegisterType<AnnotationFinder>("Omabook", 1, 0, "AnnotationFinder");
        // The open book found by what it means, for the reader's Find (#72).
        qmlRegisterType<MeaningFinder>("Omabook", 1, 0, "MeaningFinder");
        // A capability's model found on its server, or downloaded onto it (#172).
        qmlRegisterType<ModelHelp>("Omabook", 1, 0, "ModelHelp");
        // Models found on Ollama's library and Hugging Face, installed and chosen (#175).
        qmlRegisterType<ModelSearch>("Omabook", 1, 0, "ModelSearch");
        // The reading statistics and the year's goal (#68).
        qmlRegisterType<ReadingStatsView>("Omabook", 1, 0, "ReadingStats");
        // Every loan of the library, for the Loans view (#378).
        qmlRegisterType<LoansView>("Omabook", 1, 0, "LoansView");
        // Others' annotations on it, as a layer beside one's own (#85).
        qmlRegisterType<AnnotationLayerView>("Omabook", 1, 0, "AnnotationLayerView");
        // Dictating into a field (#148): the window's note fields, and plugins' views.
        qmlRegisterType<DictationKeys>("Omabook", 1, 0, "DictationKeys");
        qmlRegisterType(QUrl(QStringLiteral("qrc:/DictationButton.qml")), "Omabook", 1, 0, "DictationButton");
        // A key held while a command is said (#150).
        qmlRegisterType<HeldKeys>("Omabook", 1, 0, "HeldKeys");
        // An address as a QR code, for a phone's camera (#177).
        qmlRegisterType<QrView>("Omabook", 1, 0, "QrView");
        // Books held up to the computer's camera, for their barcodes (#388).
        qmlRegisterType<ScanCamera>("Omabook", 1, 0, "ScanCamera");
        return true;
    }();
}

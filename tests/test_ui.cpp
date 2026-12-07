// qBinEdit - module-level tests for the GUI layer (offscreen)
//
// Each test group covers one module from docs/MODULES.md. Run all groups, or pass
// module names to run only those, e.g.:  qbe_ui_tests compare inspector
//
// Modules: textutil, dialogs, find, inspector, checksumdlg, compare, settings, mainwindow
#include "appsettings.h"
#include "checksumdialog.h"
#include "datainspector.h"
#include "dialogs.h"
#include "document.h"
#include "finddialog.h"
#include "hexview.h"
#include "mainwindow.h"
#include "tabpages.h"

#include <QAction>
#include <QCheckBox>
#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QKeyEvent>
#include <QLineEdit>
#include <QRadioButton>
#include <QTabWidget>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <QTreeWidget>
#include <QUndoStack>
#include <cstdio>
#include <functional>

#ifndef QBE_SAMPLES_DIR
#define QBE_SAMPLES_DIR "tests/samples"
#endif

static int g_fail = 0;
#define CHECK(cond, msg) do { if (!(cond)) { std::printf("FAIL: %s  (%s:%d)\n", msg, __FILE__, __LINE__); ++g_fail; } else { std::printf("ok   %s\n", msg); } } while (0)

// Environment variable QBE_SAMPLES_DIR overrides the build-time path (for running the
// cross-compiled tests on another machine).
static QString samplesDir()
{
    const QString env = qEnvironmentVariable("QBE_SAMPLES_DIR");
    return env.isEmpty() ? QStringLiteral(QBE_SAMPLES_DIR) : env;
}

static QString sample(const char *name)
{
    return QDir(samplesDir()).filePath(QString::fromLatin1(name));
}

static void spin(int ms)
{
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms)
        QApplication::processEvents(QEventLoop::AllEvents, 10);
}

static bool waitFor(const std::function<bool()> &cond, int timeoutMs = 10000)
{
    QElapsedTimer t;
    t.start();
    while (!cond()) {
        if (t.elapsed() > timeoutMs)
            return false;
        QApplication::processEvents(QEventLoop::AllEvents, 10);
    }
    return true;
}

static QString tableValue(QTableWidget *t, const QString &name)
{
    for (int r = 0; r < t->rowCount(); ++r)
        if (t->item(r, 0) && t->item(r, 0)->text() == name)
            return t->item(r, 1) ? t->item(r, 1)->text() : QString();
    return QString();
}

// ---- M04 textutil: number / hex-byte parsing (dialogs.cpp free functions) ------
static void testTextUtil()
{
    quint64 v = 0;
    CHECK(parseNumber(QStringLiteral("1F"), true, &v) && v == 0x1F, "parseNumber hex default");
    CHECK(parseNumber(QStringLiteral("31"), false, &v) && v == 31, "parseNumber decimal default");
    CHECK(parseNumber(QStringLiteral("0x08000000"), false, &v) && v == 0x08000000, "parseNumber 0x prefix");
    CHECK(parseNumber(QStringLiteral("FFh"), false, &v) && v == 0xFF, "parseNumber h suffix");
    CHECK(parseNumber(QStringLiteral("0b1010"), false, &v) && v == 10, "parseNumber 0b prefix");
    CHECK(parseNumber(QStringLiteral("0o17"), false, &v) && v == 15, "parseNumber 0o prefix");
    CHECK(!parseNumber(QStringLiteral("xyz"), true, &v), "parseNumber rejects garbage");
    CHECK(!parseNumber(QString(), true, &v), "parseNumber rejects empty");

    QByteArray b;
    CHECK(parseHexBytes(QStringLiteral("DE AD be ef"), &b) && b == QByteArray::fromHex("DEADBEEF"), "parseHexBytes spaced");
    CHECK(parseHexBytes(QStringLiteral("0xDE,0xAD"), &b) && b == QByteArray::fromHex("DEAD"), "parseHexBytes 0x list");
    CHECK(parseHexBytes(QStringLiteral("DEADBEEF"), &b) && b.size() == 4, "parseHexBytes compact");
    CHECK(!parseHexBytes(QStringLiteral("ABC"), &b), "parseHexBytes rejects odd digit count");
    CHECK(!parseHexBytes(QStringLiteral("GG"), &b), "parseHexBytes rejects non-hex");
}

// ---- M11 dialogs: Go To (offset / address / relative) -------------------------
static void testGotoDialog()
{
    auto offsetFor = [](quint64 base, qint64 size, qint64 cur, const QString &text, bool address) {
        GotoDialog d(base, size, cur);
        // regression (1.0.1): Hexadecimal must be selected when the dialog opens
        CHECK(d.findChildren<QRadioButton *>().value(0) && d.findChildren<QRadioButton *>().value(0)->isChecked(),
              "goto: Hexadecimal selected by default");
        const auto radios = d.findChildren<QRadioButton *>();
        for (QRadioButton *r : radios) {
            if (address && r->text().startsWith(QLatin1String("Address")))
                r->setChecked(true);
            if (!address && r->text() == QLatin1String("File offset"))
                r->setChecked(true);
        }
        d.findChild<QLineEdit *>()->setText(text);
        return d.offset();
    };
    CHECK(offsetFor(0, 0x1000, 0, QStringLiteral("804"), false) == 0x804, "goto: hex offset");
    CHECK(offsetFor(0x08000000, 0x1000, 0, QStringLiteral("08000804"), true) == 0x804, "goto: address minus base");
    CHECK(offsetFor(0x08000000, 0x1000, 0, QStringLiteral("07FFFFFF"), true) == -1, "goto: address below base rejected");
    CHECK(offsetFor(0, 0x1000, 0x100, QStringLiteral("+10"), false) == 0x110, "goto: relative +");
    CHECK(offsetFor(0, 0x1000, 0x100, QStringLiteral("-200"), false) == -1, "goto: relative before start rejected");
    CHECK(offsetFor(0, 0x1000, 0, QStringLiteral("1000"), false) == -1, "goto: past end rejected");
}

// ---- M10 find: pattern encoding (hex / ASCII / UTF-16LE) -----------------------
static void testFindDialog()
{
    FindDialog f;
    QByteArray out;
    QString err;
    f.setFindText(QStringLiteral("DE AD"), FindDialog::HexBytes);
    CHECK(f.findPattern(&out, &err) && out == QByteArray::fromHex("DEAD"), "find: hex pattern");
    CHECK(f.caseSensitive(), "find: hex mode is always case-sensitive");
    f.setFindText(QStringLiteral("D E A"), FindDialog::HexBytes);
    CHECK(!f.findPattern(&out, &err) && !err.isEmpty(), "find: bad hex reports an error");
    f.setFindText(QStringLiteral("HY17"), FindDialog::AsciiText);
    CHECK(f.findPattern(&out, &err) && out == QByteArray("HY17"), "find: ASCII pattern");
    f.setFindText(QStringLiteral("Ab"), FindDialog::Utf16Text);
    CHECK(f.findPattern(&out, &err) && out == QByteArray("A\0b\0", 4), "find: UTF-16LE pattern");
    f.setFindText(QString(), FindDialog::AsciiText);
    CHECK(!f.findPattern(&out, &err), "find: empty pattern rejected");
    QByteArray rep("x");
    CHECK(f.replacePattern(&rep, &err) && rep.isEmpty(), "find: empty replacement means delete");
}

// ---- M08 inspector: interpretations at the cursor ------------------------------
static void testDataInspector()
{
    Document doc;
    doc.setContent(QByteArray::fromHex("34120000FF"), 0x1000, QStringLiteral("t"));
    DataInspector di;
    di.setSource(&doc, 0);
    auto *t = di.findChild<QTableWidget *>();
    CHECK(tableValue(t, QStringLiteral("uint8")) == QLatin1String("52"), "inspector: uint8");
    CHECK(tableValue(t, QStringLiteral("uint16")) == QLatin1String("4660"), "inspector: uint16 LE");
    CHECK(tableValue(t, QStringLiteral("uint32")) == QLatin1String("4660"), "inspector: uint32 LE");
    di.setSource(&doc, 4);
    CHECK(tableValue(t, QStringLiteral("int8")) == QLatin1String("-1"), "inspector: int8 signed");
    CHECK(tableValue(t, QStringLiteral("uint16")) == QStringLiteral("—"), "inspector: not enough bytes shows dash");
    di.setSource(&doc, 0);
    di.findChild<QCheckBox *>()->setChecked(true);
    CHECK(tableValue(t, QStringLiteral("uint16")) == QLatin1String("13330"), "inspector: uint16 BE");
    di.setSource(nullptr, 0);
    CHECK(tableValue(t, QStringLiteral("uint8")) == QStringLiteral("—"), "inspector: no document");
}

// ---- M09 checksumdlg: background calculation reaches the table -----------------
static void testChecksumDialog()
{
    Document doc;
    QString err;
    CHECK(doc.load(sample("demo_fw.bin"), -1, &err, nullptr), "checksumdlg: load demo_fw.bin");
    ChecksumDialog dlg(&doc, 0, 0);
    auto *t = dlg.findChild<QTableWidget *>();
    const bool done = waitFor([t]() { return t->rowCount() > 0; });
    CHECK(done, "checksumdlg: background job finishes");
    CHECK(tableValue(t, QStringLiteral("Sum-8")) == QLatin1String("0x33"), "checksumdlg: Sum-8 = 0x33 (TESTING E-6)");
    CHECK(tableValue(t, QStringLiteral("CRC-16/IBM-3740 (CCITT-FALSE)")) == QLatin1String("0x003A"),
          "checksumdlg: CRC-16/CCITT-FALSE = 0x003A (TESTING E-6)");

    // closing while a job runs must not crash (job is cancelled and cleans up itself)
    {
        Document big;
        big.setContent(QByteArray(64 * 1024 * 1024, '\x5A'), 0, QStringLiteral("big"));
        auto *d2 = new ChecksumDialog(&big, 0, 0);
        spin(20);
        delete d2;
        spin(300);
        CHECK(true, "checksumdlg: closing during calculation is safe");
    }
}

// ---- M07 compare: diff blocks between two files --------------------------------
static void testComparePage()
{
    auto *l = new Document;
    auto *r = new Document;
    l->setContent(QByteArray::fromHex("00112233445566778899"), 0, QStringLiteral("l"));
    r->setContent(QByteArray::fromHex("00FF2233440066778899AABB"), 0, QStringLiteral("r"));
    ComparePage page(l, r);
    auto *list = page.findChild<QTreeWidget *>();
    CHECK(list && list->topLevelItemCount() == 3, "compare: 2 changed blocks + 1 tail block");
    CHECK(page.differenceCount() == 4, "compare: differing byte count includes tail");

    auto *a = new Document;
    auto *b = new Document;
    QString err;
    a->load(sample("demo_fw.bin"), -1, &err, nullptr);
    b->load(sample("demo_fw_v2.bin"), -1, &err, nullptr);
    ComparePage demo(a, b);
    CHECK(demo.findChild<QTreeWidget *>()->topLevelItemCount() == 4, "compare: demo_fw vs v2 = 4 blocks (TESTING E-5)");
}

// ---- M13 settings: AppSettings round trip (isolated organisation name) ---------
static void testSettings()
{
    QSettings &s = AppSettings::settings();
    s.setValue(QStringLiteral("test/key"), 42);
    CHECK(AppSettings::settings().value(QStringLiteral("test/key")).toInt() == 42, "settings: value round trip");
    CHECK(!AppSettings::isPortable(), "settings: no INI next to the test exe = registry / native mode");
    s.remove(QStringLiteral("test"));
}

// ---- M12 mainwindow: end-to-end flows through public API and actions -----------
static QAction *actionFor(QWidget *w, const QKeySequence &ks)
{
    for (QAction *a : w->findChildren<QAction *>())
        if (a->shortcuts().contains(ks))
            return a;
    return nullptr;
}

static void testMainWindow()
{
    MainWindow w;
    w.resize(1200, 800);
    w.show();
    auto *tabs = w.findChild<QTabWidget *>();

    CHECK(w.openFile(sample("demo_fw.bin")), "mainwindow: open demo_fw.bin");
    CHECK(tabs->count() == 1, "mainwindow: one tab");
    auto *ep = qobject_cast<EditorPage *>(tabs->currentWidget());
    HexView *v = ep ? ep->currentView() : nullptr;
    CHECK(v && ep->document()->isReadOnly(), "mainwindow: opens read-only (TESTING E-1)");
    CHECK(v && v->radix() == 16 && v->unitSize() == 1, "mainwindow: default hex 8-bit");

    // same file through a different path -> no second tab (TESTING E-14)
    const QString alias = QDir(samplesDir()).filePath(QStringLiteral("../samples/demo_fw.bin"));
    CHECK(w.openFile(alias) && tabs->count() == 1, "mainwindow: same file via other path reuses tab");

    // view switching (TESTING E-2 / E-3)
    actionFor(&w, QKeySequence(Qt::CTRL | Qt::Key_1))->trigger();
    CHECK(v->radix() == 2 && v->bytesPerRow() == 8, "mainwindow: Ctrl+1 binary, 8 bytes per row");
    actionFor(&w, QKeySequence(Qt::CTRL | Qt::Key_3))->trigger();
    CHECK(v->radix() == 16 && v->bytesPerRow() == 16, "mainwindow: Ctrl+3 back to hex restores row width");
    actionFor(&w, QKeySequence(Qt::ALT | Qt::Key_2))->trigger();
    CHECK(v->unitSize() == 2, "mainwindow: Alt+2 16-bit");
    actionFor(&w, QKeySequence(Qt::ALT | Qt::Key_1))->trigger();

    // find ASCII text (TESTING E-8)
    actionFor(&w, QKeySequence::Find)->trigger();
    auto *fd = w.findChild<FindDialog *>();
    CHECK(fd != nullptr, "mainwindow: Ctrl+F opens find dialog");
    if (fd) {
        fd->setFindText(QStringLiteral("HY17P3030"), FindDialog::AsciiText);
        emit fd->findNext();
        CHECK(v->selectionStart() == 0x804 && v->selectionLength() == 9, "mainwindow: find HY17P3030 at 0x804");
        fd->hide();
    }

    // edit mode + typing + undo (TESTING E-7)
    Document *d = ep->document();
    const QByteArray orig = d->data();
    actionFor(&w, QKeySequence(Qt::CTRL | Qt::Key_E))->trigger();
    CHECK(!d->isReadOnly(), "mainwindow: Ctrl+E enables editing");
    v->setCursorPosition(0x10);
    v->setFocus();
    QKeyEvent ka(QEvent::KeyPress, Qt::Key_A, Qt::NoModifier, QStringLiteral("A"));
    QKeyEvent kb(QEvent::KeyPress, Qt::Key_B, Qt::NoModifier, QStringLiteral("B"));
    QApplication::sendEvent(v, &ka);
    QApplication::sendEvent(v, &kb);
    CHECK(d->byteAt(0x10) == 0xAB && d->isModified() && d->isChangedByte(0x10), "mainwindow: typed AB, highlighted, modified");
    CHECK(w.windowTitle().contains(QLatin1Char('*')), "mainwindow: title shows *");
    actionFor(&w, QKeySequence::Undo)->trigger();
    CHECK(d->data() == orig && !d->isModified(), "mainwindow: Ctrl+Z restores");

    // replace all, same size (TESTING E-12, size-preserving variant: no confirmation box)
    actionFor(&w, QKeySequence(Qt::CTRL | Qt::Key_H))->trigger();
    if (fd) {
        fd->setFindText(QStringLiteral("HY17P3030"), FindDialog::AsciiText);
        auto edits = fd->findChildren<QLineEdit *>();
        if (edits.size() >= 2)
            edits.at(1)->setText(QStringLiteral("XY17P3030"));
        const int before = d->undoStack()->index();
        emit fd->replaceAll();
        CHECK(d->bytes(0x804, 2) == QByteArray("XY") && d->undoStack()->index() == before + 1,
              "mainwindow: replace all = one undo step");
        actionFor(&w, QKeySequence::Undo)->trigger();
        CHECK(d->data() == orig, "mainwindow: one undo reverts replace all");
        fd->hide();
    }
    actionFor(&w, QKeySequence(Qt::CTRL | Qt::Key_E))->trigger();

    // Intel HEX with base address and gap (TESTING E-4)
    CHECK(w.openFile(sample("demo_fw.hex")) && tabs->count() == 2, "mainwindow: open demo_fw.hex in second tab");
    auto *hp = qobject_cast<EditorPage *>(tabs->currentWidget());
    CHECK(hp && hp->document()->baseAddress() == 0x08000000, "mainwindow: HEX base address 0x08000000");
    CHECK(hp && hp->document()->isGap(0x200) && hp->document()->isGap(0x7FF) && !hp->document()->isGap(0x1FF),
          "mainwindow: HEX gap 0x08000200-0x080007FF");

    // compare (TESTING E-5)
    CHECK(w.compareFiles(sample("demo_fw.bin"), sample("demo_fw_v2.bin")) && tabs->count() == 3,
          "mainwindow: compare opens a third tab");
    auto *cp = qobject_cast<ComparePage *>(tabs->currentWidget());
    CHECK(cp && cp->differenceCount() > 0, "mainwindow: compare page finds differences");
    if (cp) {
        HexView *lv = cp->currentView();
        actionFor(&w, QKeySequence(Qt::Key_F8))->trigger();
        const qint64 p1 = lv->cursorPosition();
        actionFor(&w, QKeySequence(Qt::Key_F8))->trigger();
        CHECK(cp->currentView()->cursorPosition() > p1, "mainwindow: F8 moves to the next difference");
    }

    // nothing modified -> closing all tabs needs no prompt
    while (tabs->count())
        delete tabs->widget(0);
}

// A modal box during a test would hang the run: close it and count a failure.
static void installModalWatchdog()
{
    auto *timer = new QTimer(qApp);
    QObject::connect(timer, &QTimer::timeout, []() {
        if (QWidget *m = QApplication::activeModalWidget()) {
            std::printf("FAIL: unexpected modal dialog \"%s\"\n", qPrintable(m->windowTitle()));
            ++g_fail;
            m->close();
        }
    });
    timer->start(200);
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    // keep test settings away from the real application's registry key / INI
    QCoreApplication::setOrganizationName(QStringLiteral("qBinEditTests"));
    QCoreApplication::setApplicationName(QStringLiteral("qBinEditTests"));
    installModalWatchdog();

    const struct { const char *name; void (*fn)(); } groups[] = {
        { "textutil", testTextUtil },
        { "dialogs", testGotoDialog },
        { "find", testFindDialog },
        { "inspector", testDataInspector },
        { "checksumdlg", testChecksumDialog },
        { "compare", testComparePage },
        { "settings", testSettings },
        { "mainwindow", testMainWindow },
    };
    QStringList only;
    for (int i = 1; i < argc; ++i)
        only << QString::fromLocal8Bit(argv[i]);
    for (const auto &g : groups) {
        if (!only.isEmpty() && !only.contains(QLatin1String(g.name)))
            continue;
        std::printf("--- %s\n", g.name);
        g.fn();
    }
    AppSettings::settings().clear();
    std::printf("\n%s (%d failure%s)\n", g_fail ? "FAILED" : "ALL PASSED", g_fail, g_fail == 1 ? "" : "s");
    return g_fail ? 1 : 0;
}

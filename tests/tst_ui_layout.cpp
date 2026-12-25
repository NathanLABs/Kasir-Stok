#include "app/mainwindow.h"
#include "app/receipt/receiptpainter.h"
#include "app/ui/rail.h"
#include "app/ui/table.h"
#include "scenes.h"

#include <QAbstractButton>
#include <QAccessible>
#include <QCheckBox>
#include <QComboBox>
#include <QHeaderView>
#include <QRegularExpression>
#include <QScrollArea>
#include <QStyleOption>
#include <QXmlStreamReader>

using namespace ks;
using namespace Qt::StringLiterals;

namespace {

QString describe(const QWidget *w)
{
    QString text;
    if (const auto *label = qobject_cast<const QLabel *>(w))
        text = label->text();
    else if (const auto *button = qobject_cast<const Button *>(w))
        text = button->label();
    else if (const auto *other = qobject_cast<const QAbstractButton *>(w))
        text = other->text();
    return u"%1 %2 \"%3\" (%4 x %5)"_s.arg(QString::fromLatin1(w->metaObject()->className()), w->objectName(), text.left(70)).arg(w->width()).arg(w->height());
}

// Teks yang terpotong, atau isi yang keluar dari tempatnya.
QStringList problems(QWidget *root)
{
    QStringList list;
    const auto complain = [&](const QWidget *w, const QString &why) { list << why + u": "_s + describe(w); };
    for (auto *w : root->findChildren<QWidget *>()) {
        if (!w->isVisibleTo(root) || w->window() != root->window() || w->objectName() == u"toast"_s)
            continue;
        if (const auto *fit = qobject_cast<const FitLabel *>(w)) {
            if (fit->fittedPixels() < 20)
                complain(w, u"angka terlalu kecil"_s);
        } else if (const auto *label = qobject_cast<const QLabel *>(w); label && !label->text().isEmpty()) {
            const auto metrics = label->fontMetrics();
            const int room = label->contentsRect().width();
            if (label->wordWrap()) {
                if (label->heightForWidth(label->width()) > label->height() + 1)
                    complain(w, u"kurang tinggi"_s);
                for (const auto &word : label->text().split(QRegularExpression(u"[\\s\u200b]"_s))) {
                    if (metrics.horizontalAdvance(word) > room + 1)
                        complain(w, u"kata terpotong"_s);
                }
            } else {
                for (const auto &line : label->text().split(u'\n')) {
                    if (metrics.horizontalAdvance(line) > room + 1)
                        complain(w, u"teks terpotong"_s);
                }
            }
        } else if (const auto *button = qobject_cast<const Button *>(w)) {
            if (button->isElided() && button->toolTip().isEmpty()) // nama bikinan pengguna boleh disingkat, asal bisa dilihat utuh
                complain(w, u"tombol terpotong"_s);
        } else if (const auto *check = qobject_cast<const QCheckBox *>(w)) {
            if (check->sizeHint().width() > check->width() + 1)
                complain(w, u"centang terpotong"_s);
        } else if (const auto *combo = qobject_cast<const QComboBox *>(w)) {
            if (combo->fontMetrics().horizontalAdvance(combo->currentText()) > combo->width() - 48 && combo->toolTip().isEmpty())
                complain(w, u"pilihan terpotong"_s);
        } else if (const auto *edit = qobject_cast<const QLineEdit *>(w); edit && !edit->parentWidget()->inherits("QComboBox")) {
            if (edit->text().isEmpty() && edit->fontMetrics().horizontalAdvance(edit->placeholderText()) > edit->contentsRect().width() - (edit->property("bare").toBool() ? 4 : 24))
                complain(w, u"contoh isian terpotong"_s);
            if (qobject_cast<const MoneyEdit *>(edit)) { // harga yang kehilangan digit depannya terbaca sebagai harga lain
                QStyleOptionFrame option;
                option.initFrom(edit);
                const auto room = edit->style()->subElementRect(QStyle::SE_LineEditContents, &option, edit).width() - 4;
                if (edit->fontMetrics().horizontalAdvance(edit->text()) > room)
                    complain(w, u"angka di isian terpotong: %1"_s.arg(edit->text()));
            }
        } else if (const auto *header = qobject_cast<const QHeaderView *>(w); header && header->orientation() == Qt::Horizontal) {
            const QFontMetrics metrics(theme::font(14, 600));
            for (int i = 0; i < header->count(); ++i) {
                const auto title = header->model()->headerData(i, Qt::Horizontal).toString();
                if (!header->isSectionHidden(i) && metrics.horizontalAdvance(title) + 20 > header->sectionSize(i) + 1)
                    list << u"judul kolom terpotong: "_s + title;
            }
        } else if (const auto *table = qobject_cast<const DataTable *>(w)) {
            // Nama barang boleh dipersingkat, tetapi angka dan lencana harus terbaca utuh.
            for (int column = 0; column < table->model()->columnCount(); ++column) {
                const auto align = table->model()->headerData(column, Qt::Horizontal, Qt::TextAlignmentRole).value<Qt::Alignment>();
                for (int row = 0; row < qMin(60, table->rowCount()) && (align & Qt::AlignRight) && !table->isColumnHidden(column); ++row) {
                    if (QFontMetrics(theme::numberFont(15, 700)).horizontalAdvance(table->textAt(row, column)) + 20 > table->columnWidth(column))
                        list << u"angka di tabel terpotong: "_s + table->textAt(row, column);
                }
            }
        } else if (const auto *item = qobject_cast<const QAbstractButton *>(w); item && qobject_cast<Rail *>(w->parentWidget())) {
            if (QFontMetrics(theme::font(13, 600)).horizontalAdvance(item->text()) > w->width() - 6)
                complain(w, u"menu terpotong"_s);
        }
        // Di dalam daftar yang bisa digulir, isi yang lebih panjang memang boleh.
        const auto *parent = w->parentWidget();
        const bool scrolled = qobject_cast<QAbstractScrollArea *>(parent ? parent->parentWidget() : nullptr);
        if (parent && parent != root->window() && !scrolled && !w->isWindow() && !w->size().isEmpty()
            && !parent->rect().adjusted(-1, -1, 1, 1).contains(w->geometry()))
            complain(w, u"keluar dari tempatnya"_s);
    }
    // Isi yang digulir ke bawah tidak boleh lebih lebar dari tempatnya: tidak ada penggulung ke samping.
    for (const auto *area : root->findChildren<QScrollArea *>()) {
        if (area->isVisibleTo(root) && area->widget() && area->widget()->width() > area->viewport()->width() + 1)
            complain(area->widget(), u"lebih lebar dari layarnya"_s);
    }
    return list;
}

// Teks Indonesia di kode yang terjemahannya berbeda, sebagai pola yang mencocokkan seluruh teksnya.
QList<std::pair<QRegularExpression, QString>> indonesianTexts()
{
    QFile file(QStringLiteral(KS_SOURCE_DIR "/i18n/kasirstok_en.ts"));
    if (!file.open(QIODevice::ReadOnly))
        qFatal("Berkas terjemahan tidak bisa dibaca");
    QList<std::pair<QRegularExpression, QString>> list;
    QXmlStreamReader xml(&file);
    QString source;
    while (!xml.atEnd()) {
        xml.readNext();
        if (!xml.isStartElement())
            continue;
        if (xml.name() == "source"_L1) {
            source = xml.readElementText();
        } else if (xml.name() == "translation"_L1 && xml.readElementText(QXmlStreamReader::IncludeChildElements) != source) {
            static const QRegularExpression marker(u"%([0-9]|n)"_s);
            const auto letters = QString(source).remove(marker).remove(QRegularExpression(u"[^A-Za-z]"_s));
            if (letters.size() < 3)
                continue;
            QStringList parts;
            for (const auto &part : source.split(marker))
                parts << QRegularExpression::escape(part);
            list << std::pair(QRegularExpression(u"^"_s + parts.join(u".+"_s) + u"$"_s), source);
        }
    }
    return list;
}

QSet<QString> shopWords(const UiShop &shop)
{
    QSet<QString> words;
    for (const auto &category : shop.context->catalog().categories())
        words << category.name;
    for (const auto &item : shop.context->catalog().list(ItemFilter::All, {})) {
        words << item.name;
        for (const auto &unit : item.units)
            words << unit.name;
    }
    // Yang ditulis pengguna sendiri tidak diterjemahkan.
    for (const auto &customer : shop.context->customers().list()) {
        words << customer.name;
        for (const auto &entry : shop.context->customers().entries(customer.id))
            words << entry.note;
    }
    return words;
}

QString g_language;
QString g_scale;

} // namespace

class TstUiLayout : public QObject
{
    Q_OBJECT
private slots:
    // Pemeriksanya sendiri harus bisa menemukan yang salah, supaya hasil "bersih" di bawah bisa dipercaya.
    void pemeriksa_menemukanYangSalah()
    {
        QWidget window;
        window.resize(400, 400);
        const auto place = [&](QWidget *w, const QRect &where) {
            w->setParent(&window);
            w->setGeometry(where);
            w->show();
            return w;
        };
        auto *good = place(makeLabel(u"Muat"_s), {10, 10, 200, 30});
        window.show();
        QVERIFY(problems(&window).isEmpty());
        auto *cut = place(makeLabel(u"Kalimat yang terlalu panjang untuk tempatnya"_s), {10, 50, 60, 30});
        QVERIFY(problems(&window).join(u' ').contains(u"teks terpotong"_s));
        delete cut;
        auto *tall = makeLabel(u"Kalimat panjang yang dibungkus menjadi beberapa baris"_s);
        tall->setWordWrap(true);
        place(tall, {10, 50, 110, 20});
        QVERIFY(problems(&window).join(u' ').contains(u"kurang tinggi"_s));
        delete tall;
        auto *button = place(new Button(u"Simpan barang masuk"_s), {10, 50, 60, 42});
        QVERIFY(problems(&window).join(u' ').contains(u"tombol terpotong"_s));
        delete button;
        auto *holder = place(new QWidget, {10, 50, 100, 40});
        auto *inside = makeLabel(u"Isi"_s, nullptr, holder);
        inside->setGeometry(50, 10, 90, 20);
        inside->show();
        QVERIFY(problems(&window).join(u' ').contains(u"keluar dari tempatnya"_s));
        delete holder;
        DataTable table;
        table.setColumns({{u"Modal rata-rata"_s, 60}, {u"Nama"_s}});
        table.resize(300, 200);
        table.show();
        QCoreApplication::processEvents();
        QVERIFY(problems(&table).join(u' ').contains(u"judul kolom terpotong"_s));
        const auto patterns = indonesianTexts();
        const auto caught = [&](const QString &text) {
            return std::any_of(patterns.begin(), patterns.end(), [&](const auto &p) { return p.first.match(text).hasMatch(); });
        };
        QVERIFY(caught(u"Simpan barang"_s));
        QVERIFY(caught(u"Stok sekarang 96 pcs"_s));
        QVERIFY(!caught(u"Save item"_s));
        QVERIFY(good->isVisible());
    }

    void tidakAdaTeksTerpotong_data()
    {
        QTest::addColumn<QString>("scene");
        QTest::addColumn<QSize>("size");
        for (const auto &size : {QSize(1280, 640), QSize(1366, 688), QSize(1536, 880)}) {
            for (const auto &scene : sceneNames()) {
                if (scene != u"galeri"_s) // kumpulan contoh kontrol, bukan layar aplikasi
                    QTest::addRow("%s-%d", qPrintable(scene), size.width()) << scene << size;
            }
        }
    }
    void tidakAdaTeksTerpotong()
    {
        QFETCH(QString, scene);
        QFETCH(QSize, size);
        LanguageManager language;
        language.set(g_language);
        const auto indonesian = g_language == u"en"_s ? indonesianTexts() : QList<std::pair<QRegularExpression, QString>>();
        QStringList found;
        SceneOptions options;
        options.size = size;
        if (size.width() == 1366 && g_scale == u"1.5"_s) {
            options.folder = QStringLiteral(KS_SCREENS "/") + g_language;
            QDir().mkpath(options.folder);
        }
        options.look = [&](const QString &name, QWidget &window, const QList<QWidget *> &above, const UiShop &shop) {
            QStringList here;
            for (auto *root : QList<QWidget *>{&window} + above) {
                here << problems(root);
                if (indonesian.isEmpty())
                    continue;
                const auto data = shopWords(shop);
                for (const auto &text : visibleTexts(root)) {
                    if (data.contains(text))
                        continue;
                    for (const auto &[pattern, source] : indonesian) {
                        if (pattern.match(text).hasMatch())
                            here << u"masih Indonesia: \"%1\""_s.arg(text);
                    }
                }
            }
            here.removeDuplicates();
            for (const auto &problem : here)
                found << name + u": "_s + problem;
        };
        runScene(scene, options);
        found.removeDuplicates();
        QVERIFY2(found.isEmpty(), qPrintable(u'\n' + found.join(u'\n')));
    }

    void strukIkutBahasa()
    {
        LanguageManager language;
        language.set(g_language);
        auto receipt = sampleReceipt();
        receipt.copy = true;
        const auto lines = ReceiptPainter(receipt, 58).lines();
        const bool english = g_language == u"en"_s;
        QVERIFY(lines.contains(english ? u"Change"_s : u"Kembalian"_s));
        QVERIFY(lines.contains(english ? u"Copy"_s : u"Salinan"_s));
        QVERIFY(lines.contains(english ? u"Cashier: Rina"_s : u"Kasir: Rina"_s));
        QVERIFY(lines.contains(u"Rp105.000"_s)); // angka tetap ditulis cara Indonesia
        QVERIFY(lines.contains(u"3 kg \u00d7 15.000"_s));
    }

    // Tab mengunjungi setiap kontrol yang aktif, dan semuanya punya nama untuk pembaca layar.
    void keyboard_menjangkauSemua_data()
    {
        QTest::addColumn<int>("page");
        for (const auto page : {Page::Cashier, Page::History, Page::Items, Page::Stock, Page::Settings})
            QTest::addRow("%d", int(page)) << int(page);
    }
    void keyboard_menjangkauSemua()
    {
        QFETCH(int, page);
        LanguageManager language;
        language.set(g_language);
        UiShop shop;
        Cart cart = Cart::fresh();
        cart.lines << CartLine{shop.id("mi"), shop.item("mi").base().id, 1000};
        QVERIFY(shop.context->sales().finalize(cart, {PayMethod::Cash, 3500}, {3500}, shop.context->actor()).ok());
        MainWindow window(*shop.context);
        window.resize(1366, 688);
        window.show();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        window.enter(shop.owner());
        window.go(Page(page));
        QCoreApplication::processEvents();

        QSet<QWidget *> visited;
        for (int i = 0; i < 300 && QApplication::focusWidget() && !visited.contains(QApplication::focusWidget()); ++i) {
            visited << QApplication::focusWidget();
            QTest::keyClick(QApplication::focusWidget(), Qt::Key_Tab);
        }
        QVERIFY(visited.size() > 5);
        for (auto *w : window.findChildren<QWidget *>()) {
            if (!w->isVisible() || !w->isEnabled() || !(w->focusPolicy() & Qt::TabFocus) || w->focusProxy())
                continue;
            if (qobject_cast<QScrollArea *>(w)) // digulir lewat isinya
                continue;
            QVERIFY2(visited.contains(w), qPrintable(u"tidak terjangkau: "_s + describe(w)));
        }
        for (auto *w : visited)
            QVERIFY2(!w->accessibleName().isEmpty() || !QAccessible::queryAccessibleInterface(w)->text(QAccessible::Name).isEmpty(),
                     qPrintable(u"tanpa nama: "_s + describe(w)));
    }
};

// Argumen "en:1.5" berarti bahasa Inggris dengan perbesaran layar 150%.
int main(int argc, char *argv[])
{
    const auto choice = QString::fromLocal8Bit(argc > 1 ? argv[1] : "id:1").split(u':');
    g_language = choice.value(0);
    g_scale = choice.value(1);
    qputenv("QT_SCALE_FACTOR", g_scale.toLatin1());
    QApplication app(argc, argv);
    theme::apply(app);
    QApplication::setDoubleClickInterval(0);
    TstUiLayout test;
    QStringList rest{QString::fromLocal8Bit(argv[0])};
    for (int i = 2; i < argc; ++i)
        rest << QString::fromLocal8Bit(argv[i]);
    return QTest::qExec(&test, rest);
}
#include "tst_ui_layout.moc"

#include "app/dialogs/category.h"

#include "app/ui/dialog.h"
#include "app/ui/theme.h"

#include <QCoreApplication>
#include <QHBoxLayout>
#include <QMenu>
#include <QPainter>
#include <QScrollArea>
#include <QVBoxLayout>

using namespace Qt::StringLiterals;

namespace ks {

namespace {

constexpr int kColors = 8;

QPixmap swatch(int color, int size, qreal ratio)
{
    QPixmap picture(QSizeF(size * ratio, size * ratio).toSize());
    picture.setDevicePixelRatio(ratio);
    picture.fill(Qt::transparent);
    QPainter p(&picture);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(theme::color(theme::Token::Border), 1));
    p.setBrush(theme::categoryColor(color));
    p.drawRoundedRect(QRectF(0.5, 0.5, size - 1, size - 1), 8, 8);
    return picture;
}

class CategoryDialog : public Dialog
{
    Q_DECLARE_TR_FUNCTIONS(CategoryDialog)
public:
    CategoryDialog(QWidget *parent, AppContext &context)
        : Dialog(parent, tr("Kategori")), m_context(context), m_items(context.catalog().categories()), m_scroll(makeScroll())
    {
        m_saved = m_items;
        addWidget(m_scroll);
        auto *add = new Button(tr("Tambah kategori"), nullptr, Button::Kind::Link);
        add->setObjectName(u"category.add"_s);
        connect(add, &QPushButton::clicked, this, [this] {
            Category fresh;
            fresh.sort = m_items.isEmpty() ? 0 : m_items.last().sort + 1;
            fresh.color = int(m_items.size()) % kColors;
            m_items << fresh;
            rebuild();
            m_names.last()->setFocus();
        });
        addWidget(add);
        addAction(tr("Simpan kategori"));
        rebuild();
    }

    bool changed = false;

protected:
    void submit() override
    {
        for (int i = 0; i < m_items.size(); ++i) {
            auto &item = m_items[i];
            const auto before = std::find_if(m_saved.begin(), m_saved.end(), [&](const Category &c) { return c.id == item.id; });
            if (item.id != 0 && before != m_saved.end() && before->name == item.name && before->color == item.color)
                continue;
            const auto saved = m_context.catalog().saveCategory(item, m_context.actor());
            if (!saved.ok()) {
                setError(errorText(saved.error()));
                m_names[i]->setFocus();
                m_names[i]->selectAll();
                return;
            }
            item.id = saved.value();
            changed = true;
            m_saved = m_context.catalog().categories();
        }
        accept();
    }

private:
    void rebuild()
    {
        m_names.clear();
        auto *list = new QWidget;
        auto *rows = new QVBoxLayout(list);
        rows->setContentsMargins(0, 0, 6, 0);
        rows->setSpacing(8);
        for (int i = 0; i < m_items.size(); ++i) {
            auto *color = new QPushButton(list);
            color->setObjectName(u"category.color.%1"_s.arg(i));
            color->setAccessibleName(tr("Warna"));
            color->setFixedSize(42, 42);
            color->setFlat(true);
            color->setCursor(Qt::PointingHandCursor);
            color->setIconSize({34, 34});
            color->setIcon(swatch(m_items[i].color, 34, devicePixelRatioF()));
            connect(color, &QPushButton::clicked, this, [this, i, color] { pickColor(i, color); });
            auto *name = new QLineEdit(m_items[i].name, list);
            name->setObjectName(u"category.name.%1"_s.arg(i));
            name->setAccessibleName(tr("Nama kategori"));
            name->setMaxLength(30);
            connect(name, &QLineEdit::textEdited, this, [this, i](const QString &text) {
                m_items[i].name = text;
                setError({});
            });
            m_names << name;
            auto *remove = new Button(tr("Hapus"), list, Button::Kind::Danger);
            remove->setObjectName(u"category.remove.%1"_s.arg(i));
            connect(remove, &QPushButton::clicked, this, [this, i] { this->remove(i); });
            auto *row = new QHBoxLayout;
            row->setSpacing(8);
            row->addWidget(color);
            row->addWidget(name, 1);
            row->addWidget(remove);
            rows->addLayout(row);
        }
        rows->addStretch();
        setScrollContent(m_scroll, list);
        m_scroll->setFixedHeight(qBound(50, list->sizeHint().height() + 2, 350));
        QMetaObject::invokeMethod(this, [this] { m_scroll->ensureWidgetVisible(focusWidget() ? focusWidget() : m_scroll); }, Qt::QueuedConnection);
    }

    void remove(int index)
    {
        setError({});
        if (m_items[index].id != 0) {
            const auto removed = m_context.catalog().removeCategory(m_items[index].id, m_context.actor());
            if (!removed.ok()) {
                setError(errorText(removed.error()));
                return;
            }
            changed = true;
        }
        m_items.removeAt(index);
        rebuild();
        if (!m_names.isEmpty()) // bukan ke tombol Hapus di baris berikutnya
            m_names[qMin(index, int(m_names.size()) - 1)]->setFocus();
    }

    void pickColor(int index, QPushButton *button)
    {
        const QStringList names{tr("Kuning"), tr("Biru"), tr("Merah muda"), tr("Hijau"), tr("Ungu"), tr("Mawar"), tr("Toska"), tr("Krem")};
        QMenu menu(this);
        for (int c = 0; c < kColors; ++c)
            menu.addAction(swatch(c, 22, devicePixelRatioF()), names[c])->setData(c);
        const auto *chosen = menu.exec(button->mapToGlobal(QPoint(0, button->height())));
        if (!chosen)
            return;
        m_items[index].color = chosen->data().toInt();
        button->setIcon(swatch(m_items[index].color, 34, devicePixelRatioF()));
    }

    AppContext &m_context;
    QList<Category> m_items;
    QList<Category> m_saved;
    QScrollArea *m_scroll;
    QList<QLineEdit *> m_names;
};

} // namespace

bool editCategories(QWidget *parent, AppContext &context)
{
    CategoryDialog dialog(parent, context);
    dialog.exec();
    return dialog.changed;
}

} // namespace ks

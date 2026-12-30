#include "BrowserPanel.h"
#include "MixerWindow.h"
#include "application/Session.h"
#include "ui/theme/Icons.h"

#include <QDir>
#include <QFileDialog>
#include <QFileSystemModel>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QSettings>
#include <QSortFilterProxyModel>
#include <QStackedWidget>
#include <QStandardItemModel>
#include <QTabBar>
#include <QToolButton>
#include <QTreeView>
#include <QVBoxLayout>

namespace am {
namespace {
constexpr int ChannelRole = Qt::UserRole, PatternRole = Qt::UserRole + 1;

class SampleFiles final : public QFileSystemModel {
public:
    explicit SampleFiles(QObject *parent) : QFileSystemModel(parent)
    {
        setReadOnly(true);
        setOption(DontUseCustomDirectoryIcons);
        setFilter(QDir::AllDirs | QDir::Files | QDir::NoDotAndDotDot);
        setNameFilterDisables(false);
        setNameFilters({"*.wav", "*.ogg", "*.mp3"});
    }

    QVariant data(const QModelIndex &index, int role) const override
    {
        if (role == Qt::DecorationRole && index.column() == 0)
            return isDir(index) ? folder : sample;
        return QFileSystemModel::data(index, role);
    }

    Qt::ItemFlags flags(const QModelIndex &index) const override
    {
        auto flags = QFileSystemModel::flags(index);
        if (isDir(index))
            flags.setFlag(Qt::ItemIsDragEnabled, false);
        return flags;
    }

private:
    const QIcon folder = icon(Icon::Folder, theme::amber), sample = icon(Icon::Wave, theme::green);
};

class SampleFilter final : public QSortFilterProxyModel {
public:
    explicit SampleFilter(SampleFiles *files) : QSortFilterProxyModel(files), files(files)
    {
        setSourceModel(files);
        setFilterCaseSensitivity(Qt::CaseInsensitive);
    }

private:
    SampleFiles *files;
    bool filterAcceptsRow(int row, const QModelIndex &parent) const override
    {
        return files->isDir(files->index(row, 0, parent))
            || QSortFilterProxyModel::filterAcceptsRow(row, parent);
    }
};

QTreeView *tree(QStackedWidget *pages, QAbstractItemModel *model)
{
    auto *view = new QTreeView(pages);
    view->setModel(model);
    view->setHeaderHidden(true);
    view->setFont(theme::font(12));
    view->setIconSize({16, 16});
    view->setIndentation(14);
    view->setUniformRowHeights(true);
    view->setEditTriggers(QAbstractItemView::NoEditTriggers);
    view->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    view->setTextElideMode(Qt::ElideMiddle);
    view->setStyleSheet("QTreeView::item { height: 23px; padding-right: 3px; }"
                        "QTreeView::item:hover { background: #343B42; }"
                        "QTreeView::item:selected { background: #415469; }");
    pages->addWidget(view);
    return view;
}

QTreeView *library(QStackedWidget *pages, QStandardItemModel *model, QLineEdit *search)
{
    auto *filter = new QSortFilterProxyModel(model);
    filter->setSourceModel(model);
    filter->setFilterCaseSensitivity(Qt::CaseInsensitive);
    filter->setRecursiveFilteringEnabled(true);
    filter->setAutoAcceptChildRows(true);
    auto *view = tree(pages, filter);
    view->expandAll();
    QObject::connect(search, &QLineEdit::textChanged, view, [filter, view](const QString &query) {
        filter->setFilterFixedString(query.trimmed());
        view->expandAll();
    });
    return view;
}
}

BrowserPanel::BrowserPanel(Session &session, QWidget *parent) : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(3);
    auto *tabs = new QTabBar(this);
    tabs->setFont(theme::font(10, true));
    tabs->setDrawBase(false);
    tabs->setUsesScrollButtons(false);
    tabs->setElideMode(Qt::ElideRight);
    tabs->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    tabs->setStyleSheet("QTabBar::tab { padding: 4px 3px; }");
    tabs->addTab(text("All", "Все"));
    tabs->addTab(text("Current Project", "Текущий проект"));
    tabs->addTab(text("Plugin Database", "База плагинов"));
    tabs->setTabToolTip(0, text("All samples", "Все сэмплы"));
    tabs->setTabToolTip(1, tabs->tabText(1));
    tabs->setTabToolTip(2, tabs->tabText(2));
    layout->addWidget(tabs);

    auto *search = new QLineEdit(this);
    search->setFont(theme::font(10));
    search->setClearButtonEnabled(true);
    search->addAction(icon(Icon::Search, theme::muted), QLineEdit::LeadingPosition);
    search->setPlaceholderText(text("Search…", "Поиск…"));
    auto *tools = new QHBoxLayout;
    tools->setContentsMargins(4, 0, 4, 0);
    tools->setSpacing(3);
    tools->addWidget(search, 1);
    layout->addLayout(tools);

    auto *pages = new QStackedWidget(this);
    layout->addWidget(pages, 1);
    auto *files = new SampleFiles(this);
    auto *filter = new SampleFilter(files);
    auto *samples = tree(pages, filter);
    for (int i = 1; i < files->columnCount(); ++i)
        samples->hideColumn(i);
    samples->setDragDropMode(QAbstractItemView::DragOnly);
    samples->setDefaultDropAction(Qt::CopyAction);
    samples->setStatusTip(text("Click to preview, right-click to use as an instrument or drag to the playlist.",
                               "Щелчок для прослушивания, ПКМ для назначения инструмента. Сэмпл можно перетащить в плейлист."));
    connect(search, &QLineEdit::textChanged, filter, &QSortFilterProxyModel::setFilterFixedString);
    connect(samples, &QTreeView::clicked, this, [files, filter, &session](const QModelIndex &index) {
        const auto source = filter->mapToSource(index);
        if (!files->isDir(source))
            session.previewFile(files->filePath(source));
    });
    samples->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(samples, &QTreeView::customContextMenuRequested, this, [samples, files, filter, &session](QPoint pos) {
        const auto source = filter->mapToSource(samples->indexAt(pos));
        if (!source.isValid() || files->isDir(source))
            return;
        const auto path = files->filePath(source).toStdString();
        const int channel = session.currentChannel();
        auto *menu = new QMenu(samples);
        menu->setAttribute(Qt::WA_DeleteOnClose);
        auto *assign = menu->addAction(icon(Icon::Music, theme::amber),
                                       text("Use as instrument for %1", "Использовать как инструмент: %1")
                                           .arg(channelLabel(channel)));
        connect(assign, &QAction::triggered, samples, [path, channel, &session] {
            session.edit(text("Set sample instrument", "Назначить сэмпл инструментом"), [=](Project &p) {
                p.channels[channel].samplePath = path;
            });
        });
        menu->popup(samples->viewport()->mapToGlobal(pos));
    });

    auto *up = tool(Icon::Back, text("Parent folder", "Родительская папка"), this, 22);
    auto *browse = tool(Icon::Open, text("Choose sample folder", "Выбрать папку сэмплов"), this, 22);
    tools->addWidget(up);
    tools->addWidget(browse);
    auto *location = new QLabel(this);
    location->setFont(theme::font(10, true));
    location->setTextFormat(Qt::PlainText);
    location->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    location->setStyleSheet("color: #8F98A3; padding: 2px 6px;");
    layout->addWidget(location);
    const auto setRoot = [files, filter, samples, location, up](const QString &path) {
        samples->setRootIndex(filter->mapFromSource(files->setRootPath(path)));
        const QDir folder(path);
        up->setEnabled(!folder.isRoot());
        location->setText(folder.isRoot() ? path : folder.dirName());
        location->setToolTip(path);
        QSettings().setValue("browser/root", path);
    };
    const QString root = QSettings().value("browser/root", QDir::homePath()).toString();
    setRoot(QDir(root).exists() ? root : QDir::homePath());
    connect(up, &QToolButton::clicked, this, [files, setRoot] {
        auto folder = files->rootDirectory();
        if (folder.cdUp())
            setRoot(folder.absolutePath());
    });
    connect(browse, &QToolButton::clicked, this, [this, files, setRoot] {
        const auto path = QFileDialog::getExistingDirectory(this, text("Choose sample folder", "Выбрать папку сэмплов"),
                                                            files->rootPath());
        if (!path.isEmpty())
            setRoot(path);
    });

    auto *project = new QStandardItemModel(this);
    auto *channels = new QStandardItem(icon(Icon::Rack, theme::amber), text("Channels", "Каналы"));
    auto *patterns = new QStandardItem(icon(Icon::Playlist, theme::amber), text("Patterns", "Паттерны"));
    project->appendRow(channels);
    project->appendRow(patterns);
    const auto refresh = [&session, channels, patterns] {
        auto sync = [](QStandardItem *group, const auto &items, Icon glyph, int role) {
            const int count = int(items.size());
            if (group->rowCount() > count)
                group->removeRows(count, group->rowCount() - count);
            for (int i = 0; i < count; ++i) {
                if (!group->child(i)) {
                    auto *item = new QStandardItem(icon(glyph, theme::channel(i)), {});
                    item->setData(i, role);
                    group->appendRow(item);
                }
                group->child(i)->setText(QString::fromStdString(items[i].name));
            }
        };
        sync(channels, session.project().channels, Icon::Music, ChannelRole);
        sync(patterns, session.project().patterns, Icon::Pattern, PatternRole);
    };
    refresh();
    connect(&session, &Session::changed, this, refresh);
    auto *current = library(pages, project, search);
    connect(current, &QTreeView::clicked, this, [&session](const QModelIndex &index) {
        if (index.data(ChannelRole).isValid())
            session.selectChannel(index.data(ChannelRole).toInt());
        else if (index.data(PatternRole).isValid())
            session.selectPattern(index.data(PatternRole).toInt());
    });
    connect(current, &QTreeView::doubleClicked, this, [&session](const QModelIndex &index) {
        if (index.data(ChannelRole).isValid())
            session.selectChannel(index.data(ChannelRole).toInt(), true);
    });

    auto *plugins = new QStandardItemModel(this);
    auto *effects = new QStandardItem(icon(Icon::Plugin, theme::amber), text("Built-in effects", "Встроенные эффекты"));
    plugins->appendRow(effects);
    for (const auto *effect : Effects) {
        auto *item = new QStandardItem(icon(Icon::Fx, theme::blue), mixerEffectName(effect));
        item->setToolTip(text("Available in mixer effect slots", "Доступно в слотах эффектов микшера"));
        effects->appendRow(item);
    }
    library(pages, plugins, search);
    connect(tabs, &QTabBar::currentChanged, this, [pages, up, browse, search, location](int tab) {
        pages->setCurrentIndex(tab);
        up->setVisible(tab == 0);
        browse->setVisible(tab == 0);
        location->setVisible(tab == 0);
        search->clear();
    });
}
}

// Bofi: a small Start menu, a Rofi clone with a few tweaks.
// Written from scratch in Qt; contains no Rofi code. https://github.com/davatorium/rofi
// The wheel scrolls the list, the selector only appears after an arrow key,
// and a single click launches.
#include <QtWidgets>
#include <QtDBus>
#include <cmath>
#include <pwd.h>
#include <signal.h>
#include <unistd.h>

// extra: more text that search matches; more: only listed when searching
struct Entry { QString name, icon, exec; bool terminal; QString extra; bool more = false; };

static QList<Entry> loadApps() {
    QList<Entry> out;
    QHash<QString, int> seen;  // desktop id -> index in out, -1 if not listed
    QSet<QString> hidden;
    QString hiddenPath = QDir::homePath() + "/.config/bofi/hidden";
    if (!QFile::exists(hiddenPath)) hiddenPath = "/etc/bofi/hidden";
    QFile hf(hiddenPath);
    if (hf.open(QIODevice::ReadOnly))
        for (const QByteArray &l : hf.readAll().split('\n'))
            if (!l.trimmed().isEmpty()) hidden.insert(QString::fromUtf8(l.trimmed()));
    const QStringList desktops = qEnvironmentVariable("XDG_CURRENT_DESKTOP", "LXQt").split(':');
    auto matches = [&](const QString &list) {
        for (const QString &d : list.split(';', Qt::SkipEmptyParts))
            if (desktops.contains(d)) return true;
        return false;
    };
    for (const QString &dir : QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation)) {
        QDirIterator it(dir, {"*.desktop"}, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString path = it.next();
            const QString id = QDir(dir).relativeFilePath(path).replace('/', '-');
            QFile f(path);
            if (!f.open(QIODevice::ReadOnly)) continue;
            QHash<QString, QString> kv;
            bool main = false;
            while (!f.atEnd()) {
                const QString line = QString::fromUtf8(f.readLine()).trimmed();
                if (line.startsWith('[')) { main = (line == "[Desktop Entry]"); continue; }
                const int eq = line.indexOf('=');
                if (main && eq > 0) kv.insert(line.left(eq).trimmed(), line.mid(eq + 1).trimmed());
            }
            const QString words = QStringList{kv.value("Name"), kv.value("GenericName"), kv.value("Comment"), kv.value("Keywords")}.join(' ');
            if (seen.contains(id)) {  // renamed by a user copy: keep the real name searchable
                if (seen.value(id) >= 0) out[seen.value(id)].extra += ' ' + words;
                continue;
            }
            seen.insert(id, -1);
            if (kv.value("Type") != "Application" || kv.value("NoDisplay") == "true" || kv.value("Hidden") == "true") continue;
            if (kv.contains("OnlyShowIn") && !matches(kv.value("OnlyShowIn"))) continue;
            if (matches(kv.value("NotShowIn"))) continue;
            const QString tryExec = kv.value("TryExec");
            if (!tryExec.isEmpty() && QStandardPaths::findExecutable(tryExec).isEmpty() && !QFile::exists(tryExec)) continue;
            seen[id] = out.size();
            out.append({kv.value("Name"), kv.value("Icon"), kv.value("Exec"), kv.value("Terminal") == "true",
                        words + ' ' + QString(id).chopped(8), hidden.contains(id)});
        }
    }
    std::sort(out.begin(), out.end(), [](const Entry &a, const Entry &b) { return a.name.compare(b.name, Qt::CaseInsensitive) < 0; });
    return out;
}

static QList<Entry> powerEntries() {
    return {{"Lock", "system-lock-screen", "xdg-screensaver lock", false},
            {"Sleep", "system-suspend", "lxqt-leave --suspend", false},
            {"Log out", "system-log-out", "lxqt-leave --logout", false},
            {"Restart", "system-reboot", "lxqt-leave --reboot", false},
            {"Shut down", "system-shutdown", "lxqt-leave --shutdown", false}};
}

static QIcon iconFor(const QString &n) { return n.startsWith('/') ? QIcon(n) : QIcon::fromTheme(n, QIcon::fromTheme("application-x-executable")); }

class Row : public QStyledItemDelegate {
public:
    bool *keys;
    QListWidget *list;
    Row(bool *k, QListWidget *l) : QStyledItemDelegate(l), keys(k), list(l) {}
    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override { return {200, 27}; }
    void paint(QPainter *p, const QStyleOptionViewItem &o, const QModelIndex &i) const override {
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        const QRect r = o.rect.adjusted(0, 0, 0, -1);
        const bool selected = *keys && list->currentRow() == i.row();
        const bool hover = !*keys && (o.state & QStyle::State_MouseOver);
        if (selected || hover) {
            p->setPen(Qt::NoPen);
            p->setBrush(selected ? QColor("#3e6df0") : QColor("#2b3152"));
            p->drawRoundedRect(r, 9, 9);
        }
        i.data(Qt::DecorationRole).value<QIcon>().paint(p, QRect(r.x() + 8, r.y() + 3, 20, 20));
        p->setPen(QColor("#f4f5fb"));
        p->drawText(r.adjusted(38, 0, -6, 0), Qt::AlignVCenter, i.data(Qt::DisplayRole).toString());
        p->restore();
    }
};

// photo (~/.face, ~/.face.icon or AccountsService) or initial, plus the name
static QWidget *userHeader() {
    const passwd *pw = getpwuid(getuid());
    const QString login = pw ? QString::fromLocal8Bit(pw->pw_name) : qEnvironmentVariable("USER");
    QString name = pw ? QString::fromUtf8(pw->pw_gecos).section(',', 0, 0).trimmed() : QString();
    if (name.isEmpty()) name = login;

    const int size = 36, scale = 2;
    QPixmap face(size * scale, size * scale);
    face.fill(Qt::transparent);
    QPainter p(&face);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    QPainterPath circle;
    circle.addEllipse(face.rect());
    p.setClipPath(circle);
    QImage photo;
    for (const QString &path : {QDir::homePath() + "/.face", QDir::homePath() + "/.face.icon",
                                "/var/lib/AccountsService/icons/" + login})
        if (photo.load(path)) break;
    if (photo.isNull()) {
        p.fillRect(face.rect(), QColor("#3e6df0"));
        QFont f("Inter");
        f.setPixelSize(18 * scale);
        f.setBold(true);
        p.setFont(f);
        p.setPen(Qt::white);
        p.drawText(face.rect(), Qt::AlignCenter, name.left(1).toUpper());
    } else {
        photo = photo.scaled(face.size(), Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
        p.drawImage((face.width() - photo.width()) / 2, (face.height() - photo.height()) / 2, photo);
    }
    p.end();
    face.setDevicePixelRatio(scale);

    auto *w = new QWidget;
    auto *row = new QHBoxLayout(w);
    row->setContentsMargins(6, 2, 6, 4);
    row->setSpacing(10);
    auto *pic = new QLabel;
    pic->setPixmap(face);
    pic->setFixedSize(size, size);
    row->addWidget(pic);
    auto *label = new QLabel(name);
    label->setTextFormat(Qt::PlainText);
    label->setObjectName("user");
    row->addWidget(label, 1);
    return w;
}

class Menu : public QWidget {
public:
    QPixmap behind;
    QLineEdit *search = new QLineEdit;
    QListWidget *list = new QListWidget;
    QPushButton *appsTab = new QPushButton("Apps"), *powerTab = new QPushButton("Power");
    QList<Entry> apps = loadApps(), shown;
    bool keys = false, power = false, all = false;  // neither: shortcuts

    Menu() : QWidget(nullptr, Qt::Popup | Qt::FramelessWindowHint) {
        // full height of the screen, above the panel
        const QRect s = QGuiApplication::primaryScreen()->availableGeometry();
        setFixedSize(270, s.height() - 8);
        move(s.x() + 4, s.y() + 4);
        // no compositor: paint what is behind us so the corners look round
        behind = QGuiApplication::primaryScreen()->grabWindow(0, x(), y(), width(), height());

        auto *box = new QVBoxLayout(this);
        box->setContentsMargins(9, 9, 9, 9);
        box->setSpacing(6);
        box->addWidget(userHeader());
        search->setPlaceholderText("Search");
        search->setFixedHeight(28);
        box->addWidget(search);
        list->setItemDelegate(new Row(&keys, list));
        list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        list->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
        list->verticalScrollBar()->setSingleStep(9);
        list->setFocusPolicy(Qt::NoFocus);
        list->setSelectionMode(QAbstractItemView::NoSelection);
        list->setMouseTracking(true);
        box->addWidget(list, 1);
        auto *tabs = new QHBoxLayout;
        tabs->setSpacing(6);
        for (QPushButton *b : {appsTab, powerTab}) {
            b->setCheckable(true);
            b->setFocusPolicy(Qt::NoFocus);
            b->setFixedHeight(25);
            tabs->addWidget(b);
        }
        box->addLayout(tabs);

        setStyleSheet("QWidget { color: #f4f5fb; font-family: Inter; font-size: 10pt; }"
                      "QLabel#user { font-size: 12pt; font-weight: 600; }"
                      "QLineEdit { background: #2b3152; border: none; border-radius: 13px; padding: 0 12px; }"
                      "QListWidget { background: transparent; border: none; outline: none; }"
                      "QPushButton { background: #2b3152; border: none; border-radius: 11px; }"
                      "QPushButton:checked { background: #3e6df0; }");

        connect(search, &QLineEdit::textChanged, this, [this] { fill(); });
        connect(list, &QListWidget::itemClicked, this, [this](QListWidgetItem *it) { launch(list->row(it)); });
        connect(appsTab, &QPushButton::clicked, this, [this] { page(all ? 0 : 1); });
        connect(powerTab, &QPushButton::clicked, this, [this] { page(power ? 0 : 2); });
        search->installEventFilter(this);
        list->viewport()->installEventFilter(this);
        page(0);
    }

    // 0 shortcuts, 1 all apps, 2 power; clicking a lit button goes back to 0
    void page(int p) {
        all = p == 1;
        power = p == 2;
        appsTab->setChecked(all);
        powerTab->setChecked(power);
        search->clear();
        fill();
        search->setFocus();
    }

    void fill() {
        keys = false;
        list->clear();
        shown.clear();
        const QString q = search->text().trimmed();
        // best matches first: name starts with it, name has it, other text has it
        QList<Entry> rank[3];
        for (const Entry &e : power && q.isEmpty() ? powerEntries() : apps + powerEntries().mid(0, power ? 5 : 0)) {
            if (q.isEmpty()) { if (power || all || !e.more) rank[0].append(e); }
            else if (e.name.startsWith(q, Qt::CaseInsensitive)) rank[0].append(e);
            else if (e.name.contains(q, Qt::CaseInsensitive)) rank[1].append(e);
            else if (e.extra.contains(q, Qt::CaseInsensitive)) rank[2].append(e);
        }
        for (const Entry &e : rank[0] + rank[1] + rank[2]) {
            shown.append(e);
            list->addItem(new QListWidgetItem(iconFor(e.icon), e.name));
        }
        list->setCurrentRow(-1);
        list->scrollToTop();
    }

    void arrow(int step) {
        const int n = list->count();
        if (!n) return;
        int row;
        if (!keys) {  // first press: show the selector inside what is on screen
            QListWidgetItem *edge = list->itemAt(10, step > 0 ? 5 : list->viewport()->height() - 5);
            row = edge ? list->row(edge) : (step > 0 ? 0 : n - 1);
        } else {
            row = (list->currentRow() + step + n) % n;
        }
        keys = true;
        list->setCurrentRow(row);
        list->scrollToItem(list->item(row));
        list->viewport()->update();
    }

    void launch(int row) {
        if (row < 0 || row >= shown.size()) return;
        const Entry e = shown.at(row);
        QStringList args = QProcess::splitCommand(e.exec);
        args.removeIf([](const QString &a) { return a.size() == 2 && a.startsWith('%'); });
        if (args.isEmpty()) return;
        if (e.terminal) args = QStringList{"qterminal", "-e"} + args;
        hide();
        if (e.exec.startsWith("lxqt-leave --") || e.exec == "xdg-screensaver lock") args = QStringList{"sh", "-c", "sleep 0.5; " + e.exec};
        const QString program = args.takeFirst();
        QProcess::startDetached(program, args, QDir::homePath());
        qApp->quit();
    }

    bool eventFilter(QObject *obj, QEvent *ev) override {
        if (obj == list->viewport() && ev->type() == QEvent::MouseMove && keys) {
            keys = false;
            list->viewport()->update();
        }
        if (obj == search && ev->type() == QEvent::KeyPress) {
            auto *k = static_cast<QKeyEvent *>(ev);
            switch (k->key()) {
            case Qt::Key_Down: arrow(1); return true;
            case Qt::Key_Up: arrow(-1); return true;
            case Qt::Key_Return:
            case Qt::Key_Enter:
                if (keys) launch(list->currentRow());
                else if (!search->text().isEmpty()) launch(0);
                return true;
            case Qt::Key_Tab: page(power ? 0 : all ? 2 : 1); return true;
            case Qt::Key_Escape:
            case Qt::Key_Super_L: close(); qApp->quit(); return true;
            }
        }
        return QWidget::eventFilter(obj, ev);
    }

    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.drawPixmap(0, 0, behind);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QColor("#333a60"));
        p.setBrush(QColor("#1c2038"));
        p.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 16, 16);
    }

    void hideEvent(QHideEvent *) override { qApp->quit(); }  // click outside
};

// brightness slider popup (bofi --brightness), set through logind
class Brightness : public QWidget {
public:
    QPixmap behind;
    QString dev;
    int max = 0;

    Brightness() : QWidget(nullptr, Qt::Popup | Qt::FramelessWindowHint) {
        setFixedSize(240, 48);
        const QRect s = QGuiApplication::primaryScreen()->availableGeometry();
        move(s.right() + 1 - width() - 4, s.bottom() + 1 - height() - 4);
        behind = QGuiApplication::primaryScreen()->grabWindow(0, x(), y(), width(), height());
        const QStringList devs = QDir("/sys/class/backlight").entryList(QDir::Dirs | QDir::NoDotAndDotDot);
        dev = devs.value(0);
        auto read = [this](const char *what) {
            QFile f("/sys/class/backlight/" + dev + "/" + what);
            return f.open(QIODevice::ReadOnly) ? f.readAll().trimmed().toInt() : 0;
        };
        max = read("max_brightness");

        auto *box = new QHBoxLayout(this);
        box->setContentsMargins(14, 8, 16, 8);
        box->setSpacing(10);
        auto *sun = new QLabel;
        sun->setPixmap(QIcon::fromTheme("display-brightness-symbolic").pixmap(20, 20));
        box->addWidget(sun);
        auto *slider = new QSlider(Qt::Horizontal);
        slider->setRange(10, 100);  // never fully black
        slider->setPageStep(10);
        // squared curve: the low end feels even to the eye
        slider->setValue(max ? qRound(std::sqrt(double(read("brightness")) / max) * 100) : 100);
        box->addWidget(slider);
        setStyleSheet("QSlider::groove:horizontal { height: 10px; border-radius: 5px; background: #2b3152; }"
                      "QSlider::sub-page:horizontal { border-radius: 5px; background: #3e6df0; }"
                      "QSlider::handle:horizontal { width: 18px; margin: -4px 0; border-radius: 9px; background: #ffffff; }");
        connect(slider, &QSlider::valueChanged, this, [this](int v) {
            QDBusMessage m = QDBusMessage::createMethodCall("org.freedesktop.login1", "/org/freedesktop/login1/session/auto",
                                                            "org.freedesktop.login1.Session", "SetBrightness");
            m << QString("backlight") << dev << uint(std::lround(max * (v / 100.0) * (v / 100.0)));
            QDBusConnection::systemBus().call(m, QDBus::NoBlock);
        });
        slider->setFocus();
    }

    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.drawPixmap(0, 0, behind);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QColor("#333a60"));
        p.setBrush(QColor("#1c2038"));
        p.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 16, 16);
    }

    void hideEvent(QHideEvent *) override { qApp->quit(); }
};

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    app.setQuitOnLastWindowClosed(true);
    const QString theme = qEnvironmentVariable("BOFI_ICON_THEME");
    if (!theme.isEmpty()) QIcon::setThemeName(theme);
    if (app.arguments().contains("--list")) {
        const QString q = app.arguments().value(2);
        for (const Entry &e : loadApps())
            if (q.isEmpty() ? !e.more : (e.name + ' ' + e.extra).contains(q, Qt::CaseInsensitive)) printf("%s\n", qPrintable(e.name));
        return 0;
    }
    if (app.arguments().contains("--brightness")) {
        Brightness b;
        b.show();
        b.activateWindow();
        return app.exec();
    }
    // running it again while open closes it
    QLockFile lock(QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation) + "/bofi.lock");
    lock.setStaleLockTime(0);
    if (!lock.tryLock(0)) {
        qint64 pid = 0;
        QString host, name;
        if (lock.getLockInfo(&pid, &host, &name) && pid > 1) ::kill(pid, SIGTERM);
        return 0;
    }
    Menu menu;
    menu.show();
    menu.activateWindow();
    menu.search->setFocus();
    // the hotkey may still be held when we map; grab again once it is released
    QTimer::singleShot(250, &menu, [&menu] { menu.grabKeyboard(); menu.search->grabKeyboard(); });
    return app.exec();
}

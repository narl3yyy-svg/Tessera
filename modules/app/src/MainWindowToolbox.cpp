// MainWindow: the S toolbox, as in the familiar tool. S opens a small panel
// at the cursor: a search field, then the commands pinned to it and the ones
// used lately; typing lists every command whose name has the text. Enter (or
// a click) runs one; right-click pins or unpins it.
#include "CommandDialog.h"
#include "Icons.h"
#include "MainWindow.h"
#include "SketchEditor.h"

#include <QApplication>
#include <QCursor>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QScreen>
#include <QSettings>
#include <QVBoxLayout>

namespace tsr::app {

namespace {
constexpr int kNameRole = Qt::UserRole + 1;

// Up / Down / Enter in the search field move through and run the list.
class ToolboxKeys : public QObject {
public:
  QListWidget* list = nullptr;
  std::function<void()> runCurrent;
  bool eventFilter(QObject*, QEvent* e) override {
    if (e->type() != QEvent::KeyPress) return false;
    auto* k = static_cast<QKeyEvent*>(e);
    const int n = list->count();
    if (n == 0) return false;
    int row = std::max(0, list->currentRow());
    switch (k->key()) {
      case Qt::Key_Down: list->setCurrentRow((row + 1) % n); return true;
      case Qt::Key_Up: list->setCurrentRow((row + n - 1) % n); return true;
      case Qt::Key_Return:
      case Qt::Key_Enter: runCurrent(); return true;
      default: return false;
    }
  }
};
}  // namespace

std::vector<MainWindow::Tool> MainWindow::allTools() {
  std::vector<Tool> out;
  for (const Command* c : session_.commands().all()) {
    const auto& d = c->def();
    if (d.workspace != "Design") continue;
    const QString id = QString::fromStdString(d.id);
    out.push_back({QString::fromStdString(d.name), QString::fromStdString(d.icon), QString::fromStdString(d.shortcut),
                   [this, id] { startCommand(id); }});
  }
  for (const auto& u : uiCommands_)
    if (u.enabled && u.run)
      out.push_back({QString::fromStdString(u.name), QString::fromStdString(u.icon), QString::fromStdString(u.shortcut), u.run});
  return out;
}

QStringList MainWindow::toolboxPinned() const {
  return QSettings().value(QStringLiteral("toolbox/pinned")).toStringList();
}

void MainWindow::setToolboxPinned(const QStringList& names) {
  QSettings().setValue(QStringLiteral("toolbox/pinned"), names);
}

void MainWindow::noteToolUsed(const QString& name) {
  recentTools_.removeAll(name);
  recentTools_.prepend(name);
  while (recentTools_.size() > 8) recentTools_.removeLast();
}

QWidget* MainWindow::showToolbox() {
  if (editor_) return nullptr;   // in a sketch, S stays the sketch's
  if (toolbox_) toolbox_->close();
  auto* box = new QFrame(this, Qt::Popup);
  box->setObjectName(QStringLiteral("toolbox"));
  box->setAttribute(Qt::WA_DeleteOnClose);
  box->setFrameShape(QFrame::StyledPanel);
  auto* lay = new QVBoxLayout(box);
  lay->setContentsMargins(6, 6, 6, 6);
  lay->setSpacing(4);
  auto* search = new QLineEdit;
  search->setObjectName(QStringLiteral("toolboxSearch"));
  search->setPlaceholderText(tr("Search"));
  search->setClearButtonEnabled(true);
  auto* hint = new QLabel(tr("Pinned and recent  ·  right-click to pin"));
  hint->setObjectName(QStringLiteral("toolboxHint"));
  QFont hf = hint->font();
  hf.setPointSizeF(hf.pointSizeF() * 0.85);
  hint->setFont(hf);
  hint->setEnabled(false);
  auto* list = new QListWidget;
  list->setObjectName(QStringLiteral("toolboxList"));
  list->setIconSize(QSize(20, 20));
  list->setMinimumSize(280, 300);
  list->setContextMenuPolicy(Qt::CustomContextMenu);
  lay->addWidget(search);
  lay->addWidget(hint);
  lay->addWidget(list);

  const std::vector<Tool> tools = allTools();
  auto addRow = [list](const Tool& t, bool pinned) {
    auto* it = new QListWidgetItem(icon(t.icon), t.shortcut.isEmpty() ? t.name : t.name + QStringLiteral("   ") + t.shortcut);
    it->setData(kNameRole, t.name);
    if (pinned) {
      QFont f = it->font();
      f.setBold(true);
      it->setFont(f);
      it->setToolTip(tr("Pinned to the toolbox"));
    }
    list->addItem(it);
  };
  auto fill = [this, list, hint, tools, addRow](const QString& text) {
    list->clear();
    const QStringList pinned = toolboxPinned();
    auto find = [&](const QString& name) -> const Tool* {
      for (const auto& t : tools)
        if (t.name == name) return &t;
      return nullptr;
    };
    if (text.trimmed().isEmpty()) {
      hint->setText(tr("Pinned and recent  ·  right-click to pin"));
      for (const QString& n : pinned)
        if (const Tool* t = find(n)) addRow(*t, true);
      for (const QString& n : recentTools_)
        if (!pinned.contains(n))
          if (const Tool* t = find(n)) addRow(*t, false);
      if (list->count() == 0) {   // nothing yet: the everyday ones
        for (const char* n : {"Extrude", "Revolve", "Fillet", "Chamfer", "Shell", "Hole", "Press Pull", "Move/Copy", "Combine"})
          if (const Tool* t = find(QString::fromLatin1(n))) addRow(*t, false);
      }
    } else {
      hint->setText(tr("Every command with \"%1\"").arg(text.trimmed()));
      // Names that start with the text first, then the ones that contain it.
      for (int pass = 0; pass < 2; ++pass)
        for (const auto& t : tools) {
          const bool starts = t.name.startsWith(text.trimmed(), Qt::CaseInsensitive);
          if ((pass == 0 && starts) || (pass == 1 && !starts && t.name.contains(text.trimmed(), Qt::CaseInsensitive)))
            addRow(t, pinned.contains(t.name));
        }
    }
    if (list->count() > 0) list->setCurrentRow(0);
  };
  fill(QString());
  connect(search, &QLineEdit::textChanged, box, fill);

  auto run = [this, box, tools](const QString& name) {
    for (const auto& t : tools)
      if (t.name == name) {
        box->close();
        noteToolUsed(name);
        t.run();
        return;
      }
  };
  auto* keys = new ToolboxKeys;
  keys->setParent(box);
  keys->list = list;
  keys->runCurrent = [list, run] {
    if (QListWidgetItem* it = list->currentItem()) run(it->data(kNameRole).toString());
  };
  search->installEventFilter(keys);
  connect(list, &QListWidget::itemActivated, box, [run](QListWidgetItem* it) { run(it->data(kNameRole).toString()); });
  connect(list, &QListWidget::itemClicked, box, [run](QListWidgetItem* it) { run(it->data(kNameRole).toString()); });
  connect(list, &QListWidget::customContextMenuRequested, box, [this, list, search, fill](const QPoint& pos) {
    QListWidgetItem* it = list->itemAt(pos);
    if (!it) return;
    const QString name = it->data(kNameRole).toString();
    QStringList pinned = toolboxPinned();
    const bool isPinned = pinned.contains(name);
    QMenu m(list);
    m.addAction(isPinned ? tr("Unpin from Toolbox") : tr("Pin to Toolbox"), list, [&] {
      if (isPinned) pinned.removeAll(name);
      else pinned << name;
      setToolboxPinned(pinned);
      fill(search->text());
    });
    m.exec(list->viewport()->mapToGlobal(pos));
  });

  box->adjustSize();
  QPoint at = QCursor::pos() - QPoint(box->width() / 2, 16);
  if (const QScreen* s = QGuiApplication::screenAt(QCursor::pos())) {
    const QRect r = s->availableGeometry();
    at.setX(std::clamp(at.x(), r.left(), r.right() - box->width()));
    at.setY(std::clamp(at.y(), r.top(), r.bottom() - box->height()));
  }
  box->move(at);
  box->show();
  search->setFocus();
  toolbox_ = box;
  return box;
}

}  // namespace tsr::app

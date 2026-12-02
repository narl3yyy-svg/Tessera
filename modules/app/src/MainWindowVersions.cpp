// MainWindow: the design's version history (File > Save Version, Versions),
// kept inside its .tsr file, as the familiar tool keeps versions of a design.
#include "MainWindow.h"
#include "SketchEditor.h"

#include "tsr/doc/DocCommands.h"
#include "tsr/kernel/Io.h"

#include <BRep_Builder.hxx>
#include <TopoDS_Compound.hxx>

#include <QDialog>
#include <QDialogButtonBox>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QStatusBar>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace tsr::app {

bool MainWindow::saveVersion(const QString& noteIn) {
  if (editor_ || active_) {
    statusBar()->showMessage(tr("Finish the current command first."), 4000);
    return false;
  }
  if (!session_.path() && !saveAs()) return false;   // a version lives in the design's file
  QString note = noteIn;
  if (note.isNull()) {
    bool ok = false;
    note = QInputDialog::getText(this, tr("Save Version"), tr("What changed in this version:"), QLineEdit::Normal,
                                 QString(), &ok);
    if (!ok) return false;
  }
  if (auto err = session_.saveVersion(note.trimmed().toStdString()); !err.empty()) {
    statusBar()->showMessage(QString::fromStdString(err), 6000);
    return false;
  }
  statusBar()->showMessage(tr("Saved as version %1.").arg(session_.document().versions().back().number), 4000);
  return true;
}

QDialog* MainWindow::showVersions() {
  if (versions_) {
    versions_->raise();
    return versions_;
  }
  auto* d = new QDialog(this);
  d->setObjectName(QStringLiteral("versionsDialog"));
  d->setWindowTitle(tr("Versions"));
  d->setAttribute(Qt::WA_DeleteOnClose);
  d->resize(520, 360);
  auto* col = new QVBoxLayout(d);
  auto* hint = new QLabel(tr("Every version saved of this design, newest first. Restore makes one the design again; "
                             "save it to keep it as the latest."));
  hint->setWordWrap(true);
  col->addWidget(hint);
  auto* list = new QTreeWidget;
  list->setObjectName(QStringLiteral("versionsList"));
  list->setHeaderLabels({tr("Version"), tr("Saved"), tr("Note")});
  list->setRootIsDecorated(false);
  list->header()->setSectionResizeMode(2, QHeaderView::Stretch);
  col->addWidget(list);
  auto* buttons = new QDialogButtonBox;
  auto* saveNew = buttons->addButton(tr("Save Version…"), QDialogButtonBox::ActionRole);
  saveNew->setObjectName(QStringLiteral("versionsSave"));
  auto* restore = buttons->addButton(tr("Restore"), QDialogButtonBox::ActionRole);
  restore->setObjectName(QStringLiteral("versionsRestore"));
  buttons->addButton(QDialogButtonBox::Close);
  col->addWidget(buttons);
  connect(buttons, &QDialogButtonBox::rejected, d, &QDialog::close);

  auto fill = [this, list, restore] {
    list->clear();
    const auto& vs = session_.document().versions();
    for (auto it = vs.rbegin(); it != vs.rend(); ++it) {
      auto* row = new QTreeWidgetItem(list, {QStringLiteral("v%1").arg(it->number),
                                             QString::fromStdString(it->time).replace(QLatin1Char('T'), QLatin1Char(' ')),
                                             QString::fromStdString(it->note)});
      row->setData(0, Qt::UserRole, it->number);
    }
    if (list->topLevelItemCount() > 0) list->setCurrentItem(list->topLevelItem(0));
    restore->setEnabled(list->topLevelItemCount() > 0);
    if (list->topLevelItemCount() == 0) {
      auto* none = new QTreeWidgetItem(list, {QString(), QString(), tr("No versions yet: Save Version records one.")});
      none->setFlags(Qt::NoItemFlags);
    }
  };
  fill();
  connect(saveNew, &QPushButton::clicked, d, [this, fill] {
    if (saveVersion()) fill();
  });
  auto doRestore = [this, d, list, fill] {
    QTreeWidgetItem* it = list->currentItem();
    if (!it || !it->data(0, Qt::UserRole).isValid()) return;
    const int number = it->data(0, Qt::UserRole).toInt();
    if (session_.document().isModified() &&
        QMessageBox::question(d, tr("Restore Version"),
                              tr("The design has unsaved changes. Restore version %1 anyway?").arg(number)) != QMessageBox::Yes)
      return;
    if (auto err = session_.restoreVersion(number); !err.empty()) {
      statusBar()->showMessage(QString::fromStdString(err), 6000);
      return;
    }
    statusBar()->showMessage(tr("Version %1 restored: save to keep it as the latest.").arg(number), 5000);
    fill();
  };
  connect(restore, &QPushButton::clicked, d, doRestore);
  connect(list, &QTreeWidget::itemDoubleClicked, d, doRestore);
  versions_ = d;
  d->show();
  return d;
}

QString MainWindow::saveComponentAs(const QString& component, const QString& path) {
  const auto c = session_.document().component(component.toStdString());
  if (!c) return tr("There is no component %1.").arg(component);
  BRep_Builder b;
  TopoDS_Compound all;
  b.MakeCompound(all);
  int n = 0;
  for (const auto& name : c->bodies)
    if (const auto body = session_.document().body(name)) {
      b.Add(all, body->shape);
      ++n;
    }
  if (n == 0) return tr("%1 has no bodies to save.").arg(component);
  try {
    doc::Session out;
    tsr::Inputs in;
    in["brep"] = kernel::toBrep(all);
    if (auto err = out.run(doc::kCmdInsert, in); !err.empty()) return QString::fromStdString(err);
    out.save(path.toStdString());
  } catch (const std::exception& e) {
    return QString::fromUtf8(e.what());
  }
  return {};
}

}  // namespace tsr::app

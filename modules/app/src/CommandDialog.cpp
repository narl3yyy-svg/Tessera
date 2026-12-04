#include "CommandDialog.h"
#include "ParameterCompleter.h"

#include <QCheckBox>
#include <QComboBox>
#include <QHBoxLayout>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QScrollArea>
#include <QScrollBar>
#include <QPushButton>
#include <QSpinBox>
#include <QToolButton>
#include <QVBoxLayout>

#include "tsr/core/Expression.h"
#include "tsr/doc/DocCommands.h"
#include <IntCurvesFace_ShapeIntersector.hxx>
#include "tsr/kernel/Kernel.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <optional>

namespace tsr::app {

namespace {

// "10 mm" with trailing zeros dropped.
QString formatNumber(double v, int decimals, Unit u) {
  QString t = QString::number(v, 'f', decimals);
  if (t.contains(QLatin1Char('.'))) {
    while (t.endsWith(QLatin1Char('0'))) t.chop(1);
    if (t.endsWith(QLatin1Char('.'))) t.chop(1);
  }
  if (t == QLatin1String("-0")) t = QStringLiteral("0");
  if (u != Unit::None) t += QStringLiteral(" ") + QString::fromUtf8(unitSymbol(u).data());
  return t;
}

} // namespace

// A spin box that also takes expressions ("width / 2 + 3 mm"). Arrows and the
// wheel step the number; typed text is evaluated against the document's
// parameters, and an expression stays visible once entered.
class ExpressionSpinBox final : public QDoubleSpinBox {
public:
  using Evaluate = std::function<std::optional<double>(const QString&)>;   // display units out
  ExpressionSpinBox(Unit shown, Evaluate eval) : shown_(shown), eval_(std::move(eval)) {
    setKeyboardTracking(false);
    setCorrectionMode(QAbstractSpinBox::CorrectToPreviousValue);
  }
  const QString& expression() const { return expression_; }
  void setExpression(const QString& e) {
    expression_ = e;
    lineEdit()->setText(textFromValue(value()));
  }
  QString typedText() const { return lineEdit()->text().trimmed(); }
  QLineEdit* edit() const { return lineEdit(); }
  std::optional<double> evaluate(const QString& t) const { return eval_(t); }
  // Types text and finishes the edit, as a user pressing Enter would.
  void typeText(const QString& t) {
    lineEdit()->setText(t);
    emit editingFinished();
  }

protected:
  QValidator::State validate(QString& text, int&) const override {
    return eval_(text) ? QValidator::Acceptable : QValidator::Intermediate;
  }
  double valueFromText(const QString& text) const override { return eval_(text).value_or(value()); }
  QString textFromValue(double v) const override {
    return expression_.isEmpty() ? formatNumber(v, decimals(), shown_) : expression_;
  }
  void fixup(QString&) const override {}
  void stepBy(int steps) override {
    expression_.clear();
    QDoubleSpinBox::stepBy(steps);
  }

private:
  Unit shown_;
  Evaluate eval_;
  QString expression_;
};

namespace {
// The panel's fields in a scroll area as tall as they are, so a long panel
// (Extrude with its options) scrolls when the canvas is shorter than it.
class FitScroll : public QScrollArea {
public:
  QSize sizeHint() const override {
    if (!widget()) return QScrollArea::sizeHint();
    const QSize s = widget()->sizeHint();
    const int bar = verticalScrollBar()->isVisible() ? verticalScrollBar()->sizeHint().width() : 0;
    return {s.width() + bar, s.height()};
  }
  QSize minimumSizeHint() const override {
    return {widget() ? widget()->minimumSizeHint().width() : 0, 80};
  }
};
} // namespace

CommandDialog::CommandDialog(doc::Session& session, std::unique_ptr<CommandSession> cmd, QWidget* parent)
    : QDialog(parent), session_(session), cmd_(std::move(cmd)) {
  const CommandDef& def = cmd_->def();
  setWindowTitle(QString::fromStdString(def.name));
  setObjectName(QString::fromStdString(def.id));
  setMinimumWidth(300);
  const Unit lengthUnit = parseUnit(session_.document().lengthUnit()).value_or(Unit::Millimeter);

  auto* form = new QFormLayout;
  form_ = form;
  form->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);
  form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
  form->setHorizontalSpacing(14);
  for (const InputDef& in : def.inputs) {
    // "x=-": never shown; kept only so designs and scripts made before still work.
    if (in.visibleWhen.size() > 2 && in.visibleWhen.ends_with("=-") &&
        in.visibleWhen.substr(0, in.visibleWhen.size() - 2) == in.id)
      continue;
    const QString label = QString::fromStdString(in.label);
    const QString tip = QString::fromStdString(in.tooltip);
    const Value& cur = cmd_->inputs().at(in.id);
    QWidget* w = nullptr;
    const std::string id = in.id;

    switch (in.type) {
      case InputType::Real: {
        // Lengths are shown in the document's unit (Document Settings).
        const Unit shown = dimensionOf(in.unit) == Dimension::Length ? lengthUnit : in.unit;
        const Unit evalUnit = in.unit;
        auto* sb = new ExpressionSpinBox(shown, [this, evalUnit, shown](const QString& t) -> std::optional<double> {
          try {
            return fromInternal(session_.document().evaluate(t.toStdString(), evalUnit), shown);
          } catch (const std::exception&) {
            return std::nullopt;
          }
        });
        sb->setDecimals(shown == Unit::Inch ? 4 : 3);
        const double step = shown == Unit::Inch ? 0.0625 : shown == Unit::Degree ? 1.0 : fromInternal(0.1, shown);
        sb->setSingleStep(step > 0 ? step : 1.0);
        // Out-of-range values are reported by the command (expressions can
        // produce any value), so the box itself does not clamp.
        sb->setRange(-1e9, 1e9);
        if (auto p = std::get_if<double>(&cur)) sb->setValue(fromInternal(*p, shown));
        if (const std::string e = inputExpression(cmd_->inputs(), id); !e.empty())
          sb->setExpression(QString::fromStdString(e));
        sb->setAccelerated(true);
        ParameterCompleter::attach(sb->edit(), [this] { return parameterNames(); });
        // Sends the typed expression, or the number after stepping / typing a
        // plain value. Both signals can fire for one edit; send it once.
        auto commit = [this, id, sb, shown] {
          const QString t = sb->typedText();
          const std::optional<double> typed = sb->evaluate(t);
          const bool expression = typed && !isPlainQuantity(t.toStdString());
          const Value v = expression ? Value(t.toStdString()) : Value(toInternal(typed ? *typed : sb->value(), shown));
          if (lastSent_[id] == v) return;
          lastSent_[id] = v;
          if (expression) {
            sb->setExpression(t);
            const QSignalBlocker block(sb);
            sb->setValue(*typed);
          } else if (!sb->expression().isEmpty()) {
            sb->setExpression(QString());
          }
          onInputChanged(id, v);
        };
        connect(sb, &QDoubleSpinBox::valueChanged, this, commit);
        connect(sb, &QAbstractSpinBox::editingFinished, this, commit);
        w = sb;
        break;
      }
      case InputType::Integer: {
        // A whole number, or an expression (count / 2 ...), rounded.
        auto* sb = new ExpressionSpinBox(Unit::None, [this](const QString& t) -> std::optional<double> {
          try {
            return std::round(session_.document().evaluate(t.toStdString(), Unit::None));
          } catch (const std::exception&) {
            return std::nullopt;
          }
        });
        sb->setDecimals(0);
        sb->setSingleStep(1);
        sb->setRange(in.min ? *in.min : -1e9, in.max ? *in.max : 1e9);
        if (auto p = std::get_if<std::int64_t>(&cur)) sb->setValue(static_cast<double>(*p));
        if (const std::string e = inputExpression(cmd_->inputs(), id); !e.empty())
          sb->setExpression(QString::fromStdString(e));
        ParameterCompleter::attach(sb->edit(), [this] { return parameterNames(); });
        auto commit = [this, id, sb] {
          const QString t = sb->typedText();
          const std::optional<double> typed = sb->evaluate(t);
          bool plain = false;
          t.trimmed().toLongLong(&plain);
          const bool expression = typed && !plain;
          const Value v = expression ? Value(t.toStdString())
                                     : Value(static_cast<std::int64_t>(std::llround(typed ? *typed : sb->value())));
          if (lastSent_[id] == v) return;
          lastSent_[id] = v;
          if (expression) {
            sb->setExpression(t);
            const QSignalBlocker block(sb);
            sb->setValue(*typed);
          } else if (!sb->expression().isEmpty()) {
            sb->setExpression(QString());
          }
          onInputChanged(id, v);
        };
        connect(sb, &QDoubleSpinBox::valueChanged, this, commit);
        connect(sb, &QDoubleSpinBox::editingFinished, this, commit);
        w = sb;
        break;
      }
      case InputType::Bool: {
        auto* cb = new QCheckBox;
        if (auto p = std::get_if<bool>(&cur)) cb->setChecked(*p);
        connect(cb, &QCheckBox::toggled, this, [this, id](bool v) { onInputChanged(id, v); });
        w = cb;
        break;
      }
      case InputType::String: {
        if (id == "cells") {
          // Boundary Fill: every cell the tools enclose, with a tick box,
          // as in the familiar panel's cell list.
          cellsList_ = new QListWidget;
          cellsList_->setMaximumHeight(130);
          cellsId_ = id;
          connect(cellsList_, &QListWidget::itemChanged, this, [this] {
            if (fillingCells_) return;
            QStringList refs;
            for (int i = 0; i < cellsList_->count(); ++i)
              if (cellsList_->item(i)->checkState() == Qt::Checked) refs << cellsList_->item(i)->data(Qt::UserRole).toString();
            onInputChanged(cellsId_, refs.join(QLatin1Char(';')).toStdString());
          });
          // Cells can also be clicked in the canvas while this is on.
          cellsSelect_ = new QToolButton;
          cellsSelect_->setObjectName(QStringLiteral("cellsSelect"));
          cellsSelect_->setCheckable(true);
          cellsSelect_->setText(tr("Select cells in the canvas"));
          cellsSelect_->setToolButtonStyle(Qt::ToolButtonTextOnly);
          cellsSelect_->setToolTip(tr("On: a click toggles the cell of space under the cursor (Shift: the first cell, "
                                      "the tools' own material too). Off: clicks pick the tools."));
          auto* box = new QWidget;
          auto* col = new QVBoxLayout(box);
          col->setContentsMargins(0, 0, 0, 0);
          col->addWidget(cellsList_);
          col->addWidget(cellsSelect_);
          w = box;
          break;
        }
        if (id == "points") {
          // Hole positions are clicked on the body: shown as a selection
          // ("2 selected") with Clear, as in the familiar panel.
          auto* box = new QWidget;
          auto* row = new QHBoxLayout(box);
          row->setContentsMargins(0, 0, 0, 0);
          pointsLabel_ = new QLabel;
          auto* clear = new QPushButton(tr("Clear"));
          clear->setObjectName(QStringLiteral("clearPoints"));
          row->addWidget(pointsLabel_, 1);
          row->addWidget(clear);
          chips_.push_back({pointsLabel_, clear, id, !in.optional});
          pointsId_ = id;
          connect(clear, &QPushButton::clicked, this, [this, id] {
            onInputChanged(id, std::string());
            updateProfilesLabel();
          });
          w = box;
          break;
        }
        auto* le = new QLineEdit;
        if (auto p = std::get_if<std::string>(&cur)) le->setText(QString::fromStdString(*p));
        connect(le, &QLineEdit::textEdited, this,
                [this, id](const QString& t) { onInputChanged(id, t.toStdString()); });
        w = le;
        break;
      }
      case InputType::Choice: {
        auto* combo = new QComboBox;
        for (const auto& c : in.choices) combo->addItem(QString::fromStdString(c));
        if (auto p = std::get_if<std::string>(&cur)) combo->setCurrentText(QString::fromStdString(*p));
        connect(combo, &QComboBox::currentTextChanged, this,
                [this, id](const QString& t) { onInputChanged(id, t.toStdString()); });
        w = combo;
        break;
      }
      case InputType::Plane: {
        auto* combo = new QComboBox;
        for (const char* o : {"XY", "XZ", "YZ"}) combo->addItem(QString::fromLatin1(o), QString::fromLatin1(o));
        for (const auto& pl : session_.document().planes())
          combo->addItem(QString::fromStdString(pl.name), QString::fromStdString(pl.name));
        if (auto p = std::get_if<std::string>(&cur); p && !p->empty()) {
          const QString name = QString::fromStdString(*p);
          if (combo->findData(name) < 0)
            combo->addItem(name.startsWith(QLatin1String("custom:")) ? tr("Picked face")
                           : name.startsWith(QLatin1String("body:")) ? tr("Body %1").arg(name.mid(5))
                           : name.startsWith(QLatin1String("face:")) ? tr("Face of %1").arg(name.mid(5).section(QLatin1Char('|'), 0, 0))
                                                                     : name,
                           name);
          combo->setCurrentIndex(combo->findData(name));
        }
        connect(combo, &QComboBox::currentIndexChanged, this, [this, id, combo](int) {
          onInputChanged(id, combo->currentData().toString().toStdString());
        });
        const bool first = !planeInput_;
        if (first) planeInput_ = combo;
        w = combo;
        // Beside faces to pick (Draft, Split Face, Replace Face ...): clicks
        // go to the faces until Select is pressed, as in the familiar panel's
        // selection fields; one plane or face picked, it goes back.
        const bool withFaces = std::any_of(def.inputs.begin(), def.inputs.end(),
                                           [](const InputDef& d) { return d.type == InputType::Faces; });
        if (first && withFaces && def.id != std::string("tsr.feature.extrude")) {
          auto* row = new QWidget;
          auto* lay = new QHBoxLayout(row);
          lay->setContentsMargins(0, 0, 0, 0);
          lay->addWidget(combo, 1);
          planeSelect_ = new QToolButton;
          planeSelect_->setText(tr("Select"));
          planeSelect_->setCheckable(true);
          planeSelect_->setObjectName(QString::fromStdString(id) + QStringLiteral("Select"));
          planeSelect_->setToolTip(tr("Then click a plane or face in the canvas"));
          lay->addWidget(planeSelect_);
          connect(planeSelect_, &QToolButton::toggled, this, [this] { emit inputsChanged(); });
          combo->setObjectName(QString::fromStdString(id));
          planeRow_ = row;
          w = row;
        }
        break;
      }
      case InputType::Sketch: {
        auto* combo = new QComboBox;
        if (in.optional) combo->addItem(tr("(most recent sketch)"), QString());
        for (const auto& s : session_.document().sketches())
          combo->addItem(QString::fromStdString(s.name), QString::fromStdString(s.name));
        if (auto p = std::get_if<std::string>(&cur); p && !p->empty()) {
          const QString name = QString::fromStdString(*p);
          if (combo->findData(name) < 0) combo->addItem(name, name);
          combo->setCurrentIndex(combo->findData(name));
        }
        connect(combo, &QComboBox::currentIndexChanged, this, [this, id, combo](int) {
          onInputChanged(id, combo->currentData().toString().toStdString());
        });
        sketchInput_ = combo;
        w = combo;
        break;
      }
      case InputType::Axis: {
        auto* combo = new QComboBox;
        for (const char* o : {"X", "Y", "Z"}) combo->addItem(QString::fromLatin1(o), QString::fromLatin1(o));
        for (const auto& a : session_.document().axes())
          combo->addItem(QString::fromStdString(a.name), QString::fromStdString(a.name));
        if (auto p = std::get_if<std::string>(&cur); p && !p->empty()) {
          const QString name = QString::fromStdString(*p);
          if (combo->findData(name) < 0) combo->addItem(name, name);
          combo->setCurrentIndex(combo->findData(name));
        }
        connect(combo, &QComboBox::currentIndexChanged, this, [this, id, combo](int) {
          onInputChanged(id, combo->currentData().toString().toStdString());
        });
        axisInputs_.push_back(combo);
        w = combo;
        break;
      }
      case InputType::Features: {
        // Filled by clicking features in the timeline.
        auto* box = new QWidget;
        auto* row = new QHBoxLayout(box);
        row->setContentsMargins(0, 0, 0, 0);
        featuresLabel_ = new QLabel;
        auto* clear = new QPushButton(tr("Clear"));
        clear->setObjectName(QStringLiteral("clearFeatures"));
        row->addWidget(featuresLabel_, 1);
        row->addWidget(clear);
        chips_.push_back({featuresLabel_, clear, id, !in.optional});
        featuresId_ = id;
        connect(clear, &QPushButton::clicked, this, [this, id] {
          onInputChanged(id, std::string());
          updateProfilesLabel();
        });
        w = box;
        break;
      }
      case InputType::JointOrigin: {
        auto* box = new QWidget;
        auto* row = new QHBoxLayout(box);
        row->setContentsMargins(0, 0, 0, 0);
        auto* label = new QLabel;
        auto* clear = new QPushButton(tr("Clear"));
        clear->setObjectName(QStringLiteral("clear_") + QString::fromStdString(id));
        row->addWidget(label, 1);
        row->addWidget(clear);
        chips_.push_back({label, clear, id, !in.optional});
        jointIds_.emplace_back(id, label);
        connect(clear, &QPushButton::clicked, this, [this, id] {
          onInputChanged(id, std::string());
          updateProfilesLabel();
        });
        w = box;
        break;
      }
      case InputType::Edges:
      case InputType::Faces:
      case InputType::Vertices:
      case InputType::Bodies: {
        if (id == "participants") {
          // Participant Bodies, as in the familiar panel: every body with a
          // tick box. A new command starts with all of them ticked.
          auto* list = new QListWidget;
          std::string value = std::get_if<std::string>(&cur) ? std::get<std::string>(cur) : std::string();
          const bool fresh = value.empty() && !cmd_->def().id.empty() && !isEditingFeature();
          QStringList ticked = QString::fromStdString(value).split(QLatin1Char(';'), Qt::SkipEmptyParts);
          QStringList all;
          for (const auto& b : session_.document().bodies()) all << QString::fromStdString(b.name);
          if (fresh) ticked = all;
          for (const auto& b : session_.document().bodies()) {
            auto* item = new QListWidgetItem(QString::fromStdString(b.display));
            item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
            item->setData(Qt::UserRole, QString::fromStdString(b.name));
            item->setCheckState(ticked.contains(QString::fromStdString(b.name)) ? Qt::Checked : Qt::Unchecked);
            list->addItem(item);
          }
          // As tall as its rows (up to five), then it scrolls.
          const int rows = std::clamp(list->count(), 1, 5);
          list->setFixedHeight(rows * list->sizeHintForRow(0) + 2 * list->frameWidth() + 2);
          if (fresh && !all.isEmpty()) cmd_->setInput(id, all.join(QLatin1Char(';')).toStdString());
          connect(list, &QListWidget::itemChanged, this, [this, id, list] {
            QStringList on;
            for (int i = 0; i < list->count(); ++i)
              if (list->item(i)->checkState() == Qt::Checked) on << list->item(i)->data(Qt::UserRole).toString();
            onInputChanged(id, on.join(QLatin1Char(';')).toStdString());
          });
          w = list;
          break;
        }
        // Filled by clicking in the 3D view.
        auto* box = new QWidget;
        auto* row = new QHBoxLayout(box);
        row->setContentsMargins(0, 0, 0, 0);
        auto* label = new QLabel;
        auto* clear = new QPushButton(tr("Clear"));
        row->addWidget(label, 1);
        row->addWidget(clear);
        chips_.push_back({label, clear, id, !in.optional});
        if (in.type == InputType::Edges) {
          // Several edge sets (Fillet's selection sets): a Select button
          // says which one clicks go to; the first starts active.
          const bool sets = std::count_if(def.inputs.begin(), def.inputs.end(),
                                          [](const InputDef& d) { return d.type == InputType::Edges; }) > 1;
          QToolButton* select = nullptr;
          if (sets) {
            select = new QToolButton;
            select->setText(tr("Select"));
            select->setCheckable(true);
            select->setObjectName(QStringLiteral("select_") + QString::fromStdString(id));
            row->insertWidget(0, select);
            const size_t index = edgeSets_.size();
            connect(select, &QToolButton::clicked, this, [this, index] { activateEdgeSet(index); });
          }
          edgeSets_.push_back({id, label, select});
          if (edgesId_.empty()) {
            edgesLabel_ = label;
            edgesId_ = id;
            if (select) select->setChecked(true);
          }
          clear->setObjectName(edgeSets_.size() == 1 ? QStringLiteral("clearEdges")
                                                     : QStringLiteral("clear_") + QString::fromStdString(id));
        } else if (in.type == InputType::Faces) {
          facesLabel_ = label;
          facesId_ = id;
          clear->setObjectName(QStringLiteral("clearFaces"));
        } else if (in.type == InputType::Vertices) {
          verticesInputs_.emplace_back(id, label);
          clear->setObjectName(QStringLiteral("clearVertices"));
        } else {
          bodiesLabel_ = label;
          bodiesId_ = id;
          clear->setObjectName(QStringLiteral("clearBodies"));
        }
        connect(clear, &QPushButton::clicked, this, [this, id] {
          onInputChanged(id, std::string());
          updateProfilesLabel();
        });
        w = box;
        break;
      }
      case InputType::Profiles: {
        // Filled by clicking profiles in the 3D view.
        auto* box = new QWidget;
        auto* row = new QHBoxLayout(box);
        row->setContentsMargins(0, 0, 0, 0);
        profilesLabel_ = new QLabel;
        auto* clear = new QPushButton(tr("Clear"));
        clear->setObjectName(QStringLiteral("clearProfiles"));
        row->addWidget(profilesLabel_, 1);
        row->addWidget(clear);
        chips_.push_back({profilesLabel_, clear, id, !in.optional});
        profilesId_ = id;
        connect(clear, &QPushButton::clicked, this, [this] { setProfiles(currentSketch(), QString()); });
        w = box;
        break;
      }
      case InputType::Body: {
        // Picked from a list or by clicking the body in the 3D view.
        auto* combo = new QComboBox;
        if (in.optional) combo->addItem(tr("(most recent body)"), QString());
        for (const auto& b : session_.document().bodies())
          combo->addItem(QString::fromStdString(b.name), QString::fromStdString(b.name));
        if (auto p = std::get_if<std::string>(&cur); p && !p->empty()) {
          const QString name = QString::fromStdString(*p);
          if (combo->findData(name) < 0) combo->addItem(name, name);
          combo->setCurrentIndex(combo->findData(name));
        }
        connect(combo, &QComboBox::currentIndexChanged, this, [this, id, combo](int) {
          onInputChanged(id, combo->currentData().toString().toStdString());
        });
        if (!bodyInput_) bodyInput_ = combo;
        // A required body starts as the first one listed.
        if (!in.optional && combo->count() > 0 && std::get_if<std::string>(&cur) && std::get<std::string>(cur).empty())
          (void)cmd_->setInput(id, combo->currentData().toString().toStdString());
        w = combo;
        break;
      }
    }
    // The cells list keeps the input's name (its row holds the Select cells button too).
    const bool cellsRow = cellsList_ && w != cellsList_ && w->isAncestorOf(cellsList_);
    w->setObjectName(QString::fromStdString(in.id) +
                     (w == planeRow_ || cellsRow ? QStringLiteral("Row") : QString()));
    if (cellsRow) cellsList_->setObjectName(QString::fromStdString(in.id));
    w->setToolTip(tip);
    w->setAccessibleName(label);
    form->addRow(label, w);
    if (!in.visibleWhen.empty()) conditional_.emplace_back(w, in.visibleWhen);
  }
  updateVisibility();

  error_ = new QLabel;
  error_->setObjectName(QStringLiteral("error"));
  error_->setWordWrap(true);
  error_->setStyleSheet(QStringLiteral("color: palette(highlight);"));
  buttons_ = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
  buttons_->button(QDialogButtonBox::Ok)->setObjectName(QStringLiteral("panelOk"));
  buttons_->button(QDialogButtonBox::Cancel)->setObjectName(QStringLiteral("panelCancel"));
  connect(buttons_, &QDialogButtonBox::accepted, this, &CommandDialog::accept);
  connect(buttons_, &QDialogButtonBox::rejected, this, &CommandDialog::reject);

  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(10, 6, 10, 8);
  auto* title = new QLabel(QStringLiteral("—  ") + QString::fromStdString(def.name).toUpper());
  title->setObjectName(QStringLiteral("panelTitle"));
  layout->addWidget(title);
  auto* fields = new QWidget;
  fields->setLayout(form);
  form->setContentsMargins(0, 4, 0, 4);
  auto* scroll = new FitScroll;
  scroll_ = scroll;
  scroll->setObjectName(QStringLiteral("panelScroll"));
  scroll->setFrameShape(QFrame::NoFrame);
  scroll->setWidgetResizable(true);
  scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  scroll->setWidget(fields);
  scroll->viewport()->setAutoFillBackground(false);
  fields->setAutoFillBackground(false);
  layout->addWidget(scroll, 1);
  layout->addWidget(error_);
  layout->addWidget(buttons_);

  refreshCells();
  refreshPreview();
}

void CommandDialog::refreshCells() {
  if (!cellsList_) return;
  cmd_->clearPreview();   // the tools as they are, not as a preview left them
  std::vector<doc::BoundaryCell> cells;
  try {
    const auto w = cmd_->inputs().find("withPlane");
    const bool withPlane = w != cmd_->inputs().end() && std::get_if<bool>(&w->second) && std::get<bool>(w->second);
    cells = doc::boundaryFillCells(session_.document(), stringInput("tools").toStdString(),
                                   withPlane ? stringInput("plane").toStdString() : std::string());
  } catch (const std::exception&) {   // no tools yet, or they enclose nothing: an empty list
  }
  // Ticks stay on the cells that still hold a ticked point.
  std::vector<tsr::kernel::Vec3> ticked;
  for (const QString& r : stringInput(cellsId_).split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
    const QStringList xyz = r.split(QLatin1Char(','));
    if (xyz.size() == 3) ticked.push_back({xyz[0].toDouble(), xyz[1].toDouble(), xyz[2].toDouble()});
  }
  cells_ = cells;
  fillingCells_ = true;
  cellsList_->clear();
  QStringList kept;
  for (size_t i = 0; i < cells.size(); ++i) {
    auto* item = new QListWidgetItem(tr("Cell %1   (%2 mm³)").arg(i + 1).arg(cells[i].volume * 1000.0, 0, 'g', 5));
    item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
    item->setData(Qt::UserRole, QString::fromStdString(cells[i].ref));
    const bool on = std::any_of(ticked.begin(), ticked.end(),
                                [&](const tsr::kernel::Vec3& p) { return tsr::kernel::containsPoint(cells[i].shape, p); });
    item->setCheckState(on ? Qt::Checked : Qt::Unchecked);
    if (on) kept << QString::fromStdString(cells[i].ref);
    cellsList_->addItem(item);
  }
  if (cells.empty()) {
    auto* item = new QListWidgetItem(tr("Pick the tools: their cells are listed here"));
    item->setFlags(Qt::NoItemFlags);
    cellsList_->addItem(item);
  }
  fillingCells_ = false;
  const std::string now = kept.join(QLatin1Char(';')).toStdString();
  if (now != stringInput(cellsId_).toStdString()) cmd_->setInput(cellsId_, now);
}

bool CommandDialog::cellPicking() const { return cellsSelect_ && cellsSelect_->isChecked() && !cells_.empty(); }

bool CommandDialog::toggleCellOnRay(const gp_Lin& ray, bool anyCell) {
  if (!cellsList_ || cells_.empty()) return false;
  // The tools' own material: a cell whose inside lies in a tool body.
  std::vector<TopoDS_Shape> tools;
  for (const QString& t : stringInput("tools").split(QLatin1Char(';'), Qt::SkipEmptyParts))
    if (const auto b = session_.document().body(t.toStdString())) tools.push_back(b->shape);
  int best = -1;
  double bestW = 1e300;
  for (size_t i = 0; i < cells_.size(); ++i) {
    IntCurvesFace_ShapeIntersector hit;
    hit.Load(cells_[i].shape, 1e-7);
    hit.Perform(ray, -1e100, 1e100);
    if (!hit.IsDone() || hit.NbPnt() == 0) continue;
    double w = 1e300;
    for (int k = 1; k <= hit.NbPnt(); ++k) w = std::min(w, hit.WParameter(k));
    if (w >= bestW) continue;
    if (!anyCell) {
      tsr::kernel::Vec3 ref{};
      if (std::sscanf(cells_[i].ref.c_str(), "%lf,%lf,%lf", &ref.x, &ref.y, &ref.z) == 3 &&
          std::any_of(tools.begin(), tools.end(), [&](const TopoDS_Shape& t) { return tsr::kernel::containsPoint(t, ref); }))
        continue;
    }
    bestW = w;
    best = static_cast<int>(i);
  }
  if (best < 0 || best >= cellsList_->count()) return false;
  QListWidgetItem* item = cellsList_->item(best);
  item->setCheckState(item->checkState() == Qt::Checked ? Qt::Unchecked : Qt::Checked);   // itemChanged stores it
  return true;
}

CommandDialog::~CommandDialog() {
  if (cmd_ && !cmd_->finished()) {
    cmd_->cancel();
    session_.notifyChanged();
  }
}

void CommandDialog::onInputChanged(const std::string& id, const Value& v) {
  if (auto err = cmd_->setInput(id, v); !err.empty()) {
    showError(err);
    return;
  }
  if (cellsList_ && (id == "tools" || id == "plane" || id == "withPlane")) refreshCells();
  // More selection sets shown: the newest takes the clicks.
  if (id == "sets" && edgeSets_.size() > 1) {
    size_t last = 0;
    for (size_t i = 0; i < edgeSets_.size(); ++i)
      if (const InputDef* d = cmd_->def().input(edgeSets_[i].id); d && isInputVisible(*d, cmd_->inputs())) last = i;
    activateEdgeSet(last);
  }
  refreshPreview();
}

void CommandDialog::activateEdgeSet(size_t index) {
  if (index >= edgeSets_.size()) return;
  edgesId_ = edgeSets_[index].id;
  edgesLabel_ = edgeSets_[index].label;
  for (size_t i = 0; i < edgeSets_.size(); ++i)
    if (edgeSets_[i].select) edgeSets_[i].select->setChecked(i == index);
  updateProfilesLabel();
  emit inputsChanged();   // the canvas shows this set's edges
}

void CommandDialog::adjustAfterResize() {
  // Embedded panels keep their right edge when rows appear or disappear, and
  // stay inside the canvas: taller than it, the fields scroll.
  if (QWidget* p = parentWidget(); p && !isWindow()) {
    const int room = p->height() - y() - 12;
    if (room > 120 && height() > room) resize(width(), room);
    move(p->width() - width() - 12, y());
  }
}

void CommandDialog::updateVisibility() {
  for (const auto& [w, rule] : conditional_) {
    InputDef d;
    d.visibleWhen = rule;
    form_->setRowVisible(w, isInputVisible(d, cmd_->inputs()));
  }
  fitToContents();
}

void CommandDialog::fitToContents() {
  // Rows just shown or hidden: the fields' layout settles first, so the size
  // asked for is the new one.
  form_->invalidate();
  form_->activate();
  if (scroll_) {
    if (scroll_->widget()) scroll_->widget()->adjustSize();
    scroll_->updateGeometry();   // its size request follows the fields
  }
  if (layout()) {
    layout()->invalidate();
    layout()->activate();
  }
  adjustSize();
  adjustAfterResize();
}

void CommandDialog::setRequireSelection(bool on) {
  requireSelection_ = on;
  refreshPreview();
}

bool CommandDialog::waitingForSelection() const {
  return requireSelection_ && currentProfiles().isEmpty() && currentFaces().isEmpty();
}

void CommandDialog::refreshPreview() {
  updateVisibility();
  updateProfilesLabel();
  if (waitingForSelection()) {
    cmd_->clearPreview();
    emit inputsChanged();
    showError(tr("Select sketch profiles or planar faces to extrude.").toStdString());
    session_.notifyChanged();
    return;
  }
  emit inputsChanged();
  showError(cmd_->preview());
  session_.notifyChanged();
}

void CommandDialog::showError(const std::string& err) {
  const QString text = QString::fromStdString(err);
  const bool changed = text != error_->text() || error_->isVisible() != !err.empty();
  error_->setText(text);
  error_->setVisible(!err.empty());
  buttons_->button(QDialogButtonBox::Ok)->setEnabled(err.empty());
  // The panel grows (or shrinks back) with the message, so the fields keep
  // their size and stay readable.
  if (changed) fitToContents();
}

void CommandDialog::accept() {
  const std::string err = cmd_->execute();
  session_.notifyChanged();
  if (!err.empty()) {
    showError(err);
    return;
  }
  QDialog::accept();
}

void CommandDialog::reject() {
  cmd_->cancel();
  session_.notifyChanged();
  QDialog::reject();
}

bool CommandDialog::hasProfilesInput() const { return !profilesId_.empty(); }
bool CommandDialog::hasPlaneInput() const { return planeInput_ != nullptr; }

bool CommandDialog::planeInputShown() const {
  if (!planeInput_) return false;
  if (planeSelect_ && !planeSelect_->isChecked()) return false;   // clicks go to the faces
  const InputDef* d = cmd_->def().input(planeInput_->objectName().toStdString());
  return !d || isInputVisible(*d, cmd_->inputs());
}

bool CommandDialog::picksBodies() const {
  auto shown = [this](const std::string& id) {
    if (id.empty()) return false;
    const InputDef* d = cmd_->def().input(id);
    return d && isInputVisible(*d, cmd_->inputs());
  };
  return (bodyInput_ && shown(bodyInput_->objectName().toStdString())) || shown(bodiesId_);
}

bool CommandDialog::hasAxisInput() const {
  return std::any_of(axisInputs_.begin(), axisInputs_.end(), [](QComboBox* c) { return c->isVisibleTo(c->window()); });
}

void CommandDialog::pickAxis(const QString& name) {
  // The visible axis fields in turn (Rectangular Pattern's two directions).
  std::vector<QComboBox*> shown;
  for (QComboBox* c : axisInputs_)
    if (c->isVisibleTo(c->window())) shown.push_back(c);
  if (shown.empty()) return;
  QComboBox* c = shown[static_cast<size_t>(axisPicks_++) % shown.size()];
  int i = c->findData(name);
  if (i < 0) {
    // A body edge shows as "Edge (Body1)".
    const QString label = name.startsWith(QLatin1String("edge:"))
                              ? tr("Edge (%1)").arg(name.mid(5).section(QLatin1Char('|'), 0, 0))
                          : name.startsWith(QLatin1String("face:"))
                              ? tr("Round face axis (%1)").arg(name.mid(5).section(QLatin1Char('|'), 0, 0))
                              : name;
    c->addItem(label, name);
    i = c->count() - 1;
  }
  c->setCurrentIndex(i);
}

void CommandDialog::pickPoint(const QString& name) {
  // A construction point among the vertices, or out again.
  QStringList refs = currentVertices().split(QLatin1Char(';'), Qt::SkipEmptyParts);
  const QString ref = QStringLiteral("point:") + name;
  if (refs.contains(ref)) refs.removeAll(ref);
  else refs << ref;
  setVertices(refs.join(QLatin1Char(';')));
}

void CommandDialog::pickPlane(const QString& spec, const QString& label) {
  if (!planeInput_) return;
  int i = planeInput_->findData(spec);
  if (i < 0) {
    planeInput_->addItem(spec.startsWith(QLatin1String("custom:")) ? tr("Picked %1").arg(label) : label, spec);
    i = planeInput_->count() - 1;
  }
  planeInput_->setCurrentIndex(i);
  // Picked: clicks go back to the faces.
  if (planeSelect_ && planeSelect_->isChecked()) planeSelect_->setChecked(false);
}
bool CommandDialog::hasEdgesInput() const {
  // Only while an edges field is shown (Draft's parting line is hidden for a Fixed Plane draft).
  for (const auto& set : edgeSets_) {
    const InputDef* d = cmd_->def().input(set.id);
    if (!d || isInputVisible(*d, cmd_->inputs())) return true;
  }
  return false;
}
std::string CommandDialog::verticesId() const {
  for (const auto& [id, label] : verticesInputs_) {
    const InputDef* d = cmd_->def().input(id);
    if (!d || isInputVisible(*d, cmd_->inputs())) return id;
  }
  return {};
}
bool CommandDialog::hasVerticesInput() const { return !verticesId().empty(); }
bool CommandDialog::hasFacesInput() const { return !facesId_.empty(); }
bool CommandDialog::hasBodiesInput() const { return !bodiesId_.empty(); }

QStringList CommandDialog::parameterNames() const {
  QStringList n;
  for (const auto& prm : session_.document().userParameters()) n << QString::fromStdString(prm.name);
  return n;
}

bool CommandDialog::wantsFeatures() const {
  if (featuresId_.empty()) return false;
  const InputDef* d = cmd_->def().input(featuresId_);
  return d && isInputVisible(*d, cmd_->inputs());
}

QString CommandDialog::currentFeatures() const { return stringInput(featuresId_); }

void CommandDialog::toggleFeature(const QString& name) {
  if (featuresId_.empty() || name.isEmpty()) return;
  QStringList list = currentFeatures().split(QLatin1Char(';'), Qt::SkipEmptyParts);
  if (list.contains(name)) list.removeAll(name);
  else list.append(name);
  onInputChanged(featuresId_, list.join(QLatin1Char(';')).toStdString());
  updateProfilesLabel();
}

QString CommandDialog::stringInput(const std::string& id) const {
  if (id.empty()) return {};
  if (auto s = std::get_if<std::string>(&cmd_->inputs().at(id))) return QString::fromStdString(*s);
  return {};
}
QString CommandDialog::currentFaces() const { return stringInput(facesId_); }
QString CommandDialog::currentTools() const { return stringInput(bodiesId_); }

void CommandDialog::setFaces(const QString& faces) {
  if (!facesId_.empty()) onInputChanged(facesId_, faces.toStdString());
  updateProfilesLabel();
}

void CommandDialog::pickJointOrigin(const QString& spec) {
  if (jointIds_.empty()) return;
  std::string target = jointIds_.back().first;
  for (const auto& [id, label] : jointIds_)
    if (stringInput(id).isEmpty()) {
      target = id;
      break;
    }
  onInputChanged(target, spec.toStdString());
  updateProfilesLabel();
}

void CommandDialog::setVertices(const QString& v) {
  if (const std::string id = verticesId(); !id.empty()) onInputChanged(id, v.toStdString());
  updateProfilesLabel();
}

void CommandDialog::setTools(const QString& bodies) {
  if (!bodiesId_.empty()) onInputChanged(bodiesId_, bodies.toStdString());
  updateProfilesLabel();
}

QString CommandDialog::currentEdges() const {
  if (edgesId_.empty()) return {};
  if (auto s = std::get_if<std::string>(&cmd_->inputs().at(edgesId_))) return QString::fromStdString(*s);
  return {};
}

QString CommandDialog::currentBody() const {
  for (const auto& in : cmd_->def().inputs)
    if (in.type == InputType::Body)
      if (auto s = std::get_if<std::string>(&cmd_->inputs().at(in.id))) return QString::fromStdString(*s);
  return {};
}

void CommandDialog::setEdges(const QString& edges) {
  if (!edgesId_.empty()) onInputChanged(edgesId_, edges.toStdString());
  updateProfilesLabel();
}

QString CommandDialog::currentSketch() const {
  for (const auto& in : cmd_->def().inputs)
    if (in.type == InputType::Sketch)
      if (auto s = std::get_if<std::string>(&cmd_->inputs().at(in.id))) return QString::fromStdString(*s);
  return {};
}

QString CommandDialog::currentProfiles() const {
  if (profilesId_.empty()) return {};
  if (auto s = std::get_if<std::string>(&cmd_->inputs().at(profilesId_))) return QString::fromStdString(*s);
  return {};
}

void CommandDialog::setProfiles(const QString& sketch, const QString& profiles) {
  if (sketchInput_ && !sketch.isEmpty() && sketchInput_->currentData().toString() != sketch) {
    int i = sketchInput_->findData(sketch);
    if (i < 0) {
      sketchInput_->addItem(sketch, sketch);
      i = sketchInput_->count() - 1;
    }
    const QSignalBlocker block(sketchInput_);
    sketchInput_->setCurrentIndex(i);
    for (const auto& in : cmd_->def().inputs)
      if (in.type == InputType::Sketch) (void)cmd_->setInput(in.id, sketch.toStdString());
  }
  if (!profilesId_.empty()) onInputChanged(profilesId_, profiles.toStdString());
  updateProfilesLabel();
}

void CommandDialog::updateProfilesLabel() {
  updateSelectionLabels();
  styleChips();
}

void CommandDialog::updateSelectionLabels() {
  auto count = [](const QString& s) { return s.isEmpty() ? 0 : static_cast<int>(s.count(QLatin1Char(';'))) + 1; };
  for (const auto& set : edgeSets_) {
    const int n = count(stringInput(set.id));
    set.label->setText(n == 0 ? (set.select && !set.select->isChecked() ? tr("Press Select, then click edges")
                                                                         : tr("Click edges in the canvas"))
                              : tr("%n edge(s)", nullptr, n));
  }
  if (facesLabel_) {
    const int n = count(currentFaces());
    facesLabel_->setText(n == 0 ? tr("None (click faces)") : tr("%n face(s)", nullptr, n));
  }
  for (const auto& [id, label] : jointIds_) {
    const QString spec = stringInput(id);
    const QStringList parts = spec.split(QLatin1Char('|'));
    label->setText(parts.size() < 2 ? tr("Click a face, edge or point") : tr("%1: %2").arg(parts[0], parts[1] == QLatin1String("faceat") ? tr("point on face") : parts[1]));
  }
  for (const auto& [id, label] : verticesInputs_) {
    const int n = count(stringInput(id));
    const InputDef* d = cmd_->def().input(id);
    const bool one = d && d->id == "pivot";
    label->setText(n == 0 ? (one ? tr("Centre of the objects (click a vertex)") : tr("Click vertices in the canvas"))
                          : tr("%n vertex(es)", nullptr, n));
  }
  if (pointsLabel_) {
    const int n = count(stringInput(pointsId_));
    pointsLabel_->setText(n == 0 ? tr("Click the body") : tr("%n selected", nullptr, n));
  }
  if (featuresLabel_) {
    const int n = count(currentFeatures());
    featuresLabel_->setText(n == 0 ? tr("Click features in the timeline") : tr("%n feature(s)", nullptr, n));
    featuresLabel_->setToolTip(currentFeatures());
  }
  if (bodiesLabel_) {
    const QString t = currentTools();
    bodiesLabel_->setText(t.isEmpty() ? tr("Click bodies in the canvas") : t);
  }
  if (!profilesLabel_) return;
  const QString p = currentProfiles();
  const int n = p.isEmpty() ? 0 : p.count(QLatin1Char(';')) + 1;
  profilesLabel_->setText(n > 0              ? tr("%n selected", nullptr, n)
                          : requireSelection_ ? tr("None (click profiles)")
                                              : tr("All (click profiles to choose)"));
}

// Selection fields as the familiar panel shows them: empty and required, an
// outlined field with a red edge; filled, a blue chip with a × to clear it.
void CommandDialog::styleChips() {
  for (const auto& c : chips_) {
    const QString value = c.id == profilesId_ ? currentProfiles() : stringInput(c.id);
    const bool filled = !value.isEmpty();
    const bool required = c.required && !(c.id == profilesId_ && !requireSelection_);
    const char* state = filled ? "filled" : required ? "required" : "empty";
    if (c.label->property("chip").toString() != QLatin1String(state)) {
      c.label->setProperty("chip", QString::fromLatin1(state));
      c.label->setStyleSheet(filled ? QStringLiteral("QLabel { background: rgba(47,143,232,0.85); color: white; border-radius: 3px; "
                                                     "padding: 2px 6px; }")
                             : required ? QStringLiteral("QLabel { border: 1px solid rgba(214,69,65,0.9); border-radius: 3px; "
                                                         "padding: 1px 5px; }")
                                        : QStringLiteral("QLabel { border: 1px solid rgba(128,128,128,0.6); border-radius: 3px; "
                                                         "padding: 1px 5px; }"));
    }
    c.clear->setText(QString::fromUtf8("\u00D7"));
    c.clear->setToolTip(tr("Clear the selection"));
    c.clear->setStyleSheet(QStringLiteral("QPushButton { padding: 0px; min-width: 0px; font-size: 14px; }"));
    c.clear->setFixedWidth(24);
    c.clear->setFlat(true);
    c.clear->setVisible(filled);
  }
}

bool CommandDialog::pickBody(const QString& name) {
  if (!bodyInput_ || !bodyInput_->isEnabled()) return false;
  int i = bodyInput_->findData(name);
  if (i < 0) return false;
  bodyInput_->setCurrentIndex(i);
  return true;
}

std::optional<double> CommandDialog::realInput(const QString& id) const {
  auto it = cmd_->inputs().find(id.toStdString());
  if (it == cmd_->inputs().end()) return std::nullopt;
  if (auto d = std::get_if<double>(&it->second)) return *d;
  return std::nullopt;
}

std::optional<long long> CommandDialog::intInput(const QString& id) const {
  auto it = cmd_->inputs().find(id.toStdString());
  if (it == cmd_->inputs().end()) return std::nullopt;
  if (auto i = std::get_if<std::int64_t>(&it->second)) return static_cast<long long>(*i);
  return std::nullopt;
}

QString CommandDialog::displayText(const QString& id) const {
  if (const std::string e = inputExpression(cmd_->inputs(), id.toStdString()); !e.empty()) return QString::fromStdString(e);
  const InputDef* d = cmd_->def().input(id.toStdString());
  const auto v = realInput(id);
  if (!d || !v) return {};
  const Unit length = parseUnit(session_.document().lengthUnit()).value_or(Unit::Millimeter);
  const Unit shown = dimensionOf(d->unit) == Dimension::Length ? length : d->unit;
  return formatNumber(fromInternal(*v, shown), shown == Unit::Inch ? 4 : 2, shown);
}

void CommandDialog::setRealInput(const QString& id, double value) {
  if (auto* sb = dynamic_cast<ExpressionSpinBox*>(findChild<QDoubleSpinBox*>(id))) {
    const InputDef* d = cmd_->def().input(id.toStdString());
    const Unit length = parseUnit(session_.document().lengthUnit()).value_or(Unit::Millimeter);
    const Unit shown = d && dimensionOf(d->unit) == Dimension::Length ? length : (d ? d->unit : Unit::None);
    const QSignalBlocker block(sb);
    sb->setExpression(QString());
    sb->setValue(fromInternal(value, shown));
  }
  lastSent_[id.toStdString()] = value;
  onInputChanged(id.toStdString(), value);
}

bool CommandDialog::isEditingFeature() const { return cmd_->def().name.rfind("Edit ", 0) == 0; }

bool CommandDialog::setInputForTest(const QString& id, const QVariant& value) {
  QWidget* w = findChild<QWidget*>(id);
  if (auto* combo = qobject_cast<QComboBox*>(w)) {
    int i = combo->findText(value.toString());
    if (i < 0) i = combo->findData(value.toString());
    if (i < 0) return false;
    combo->setCurrentIndex(i);
    return true;
  }
  if (auto* sb = dynamic_cast<ExpressionSpinBox*>(w); sb && value.typeId() == QMetaType::QString) {
    sb->typeText(value.toString());
    return true;
  }
  if (auto* sb = qobject_cast<QDoubleSpinBox*>(w)) { sb->setValue(value.toDouble()); return true; }
  if (auto* sb = qobject_cast<QSpinBox*>(w)) { sb->setValue(value.toInt()); return true; }
  if (auto* cb = qobject_cast<QCheckBox*>(w)) { cb->setChecked(value.toBool()); return true; }
  if (auto* le = qobject_cast<QLineEdit*>(w)) {
    le->setText(value.toString());
    emit le->textEdited(le->text()); // setText does not emit textEdited
    return true;
  }
  // Selection rows (clicked in the canvas): set the value itself.
  if (w && cmd_->def().input(id.toStdString())) {
    onInputChanged(id.toStdString(), value.toString().toStdString());
    updateProfilesLabel();
    return true;
  }
  return false;
}

} // namespace tsr::app

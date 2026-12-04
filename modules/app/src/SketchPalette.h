#pragma once
#include <QDialog>
#include <QPointer>

#include <utility>
#include <vector>

class QCheckBox;
class QComboBox;
class QLabel;
class QToolButton;
class QWidget;

namespace tsr::app {

class SketchEditor;

// The SKETCH PALETTE panel shown in the canvas while a sketch is open:
// Feature Options for the current tool, display and grid options, Look At,
// Slice and Finish Sketch. It is a QDialog only for the panel styling; it is
// embedded in the canvas like the command panels.
class SketchPalette : public QDialog {
  Q_OBJECT
public:
  SketchPalette(SketchEditor* editor, QWidget* parent);

  // The palette lives in the canvas: Escape (and any key it does not use)
  // belongs to the sketch, and never closes it.
  void reject() override {}

  // Reflect the editor's current tool and linetype.
  void sync();
  void setGrid(bool on, bool snap);
  bool sliceOn() const;

signals:
  void lookAtRequested();
  void sliceToggled(bool on);
  void gridToggled(bool on);
  void snapToggled(bool on);
  void finishRequested();

protected:
  void keyPressEvent(QKeyEvent* e) override;

private:
  QToolButton* toolButton(const QString& name, const QString& icon, const QString& tip);
  QWidget* sectionHeader(const QString& title, QWidget* body);
  QCheckBox* option(const QString& name, const QString& label, bool on);
  void applyDisplay();
  // Shrinks (or grows) to what is shown: the layouts settle first, so hidden
  // sections leave no empty space over the canvas.
  void fit();

  QPointer<SketchEditor> editor_;
  QWidget* body_ = nullptr;
  QWidget* featureSection_ = nullptr;
  // Feature Options: a row per tool family, a button per variant.
  struct Family {
    QWidget* row = nullptr;
    std::vector<std::pair<int, QToolButton*>> buttons;   // SketchEditor::Tool, its button
  };
  std::vector<Family> families_;
  QWidget* chamferRow_ = nullptr;
  QComboBox* chamferType_ = nullptr;
  QToolButton* chamferFlip_ = nullptr;
  QWidget* projectRow_ = nullptr;        // Project / Intersect / Include 3D Geometry
  QCheckBox* projectionLink_ = nullptr;
  QWidget* offsetRow_ = nullptr;         // Offset
  QCheckBox* offsetChain_ = nullptr;
  QToolButton* lineNormal_ = nullptr;
  QToolButton* lineConstruction_ = nullptr;
  QToolButton* lineCenter_ = nullptr;
  QCheckBox* grid_ = nullptr;
  QCheckBox* snap_ = nullptr;
  QCheckBox* slice_ = nullptr;
  QCheckBox* profiles_ = nullptr;
  QCheckBox* points_ = nullptr;
  QCheckBox* dimensions_ = nullptr;
  QCheckBox* constraints_ = nullptr;
  QCheckBox* construction_ = nullptr;
  QCheckBox* projected_ = nullptr;
};

} // namespace tsr::app

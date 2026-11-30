#pragma once
// The Drawing workspace: 2D drawings of the design on a sheet. Standard views
// (front, top, right, isometric) are exact hidden-line projections laid out
// in third or first angle, with a border, a title block and dimensions, and
// are exported as PDF or DXF.
#include "tsr/kernel/Kernel.h"

#include <QMainWindow>
#include <QPointF>

#include <map>
#include <optional>
#include <vector>

class QCheckBox;
class QComboBox;
class QGraphicsItemGroup;
class QGraphicsScene;
class QGraphicsView;
class QLineEdit;
class QLabel;
class QKeyEvent;

namespace tsr::app {

class DrawingWindow : public QMainWindow {
  Q_OBJECT
public:
  struct Source {
    QString name;
    TopoDS_Shape shape;
  };
  // `unit`: the design's length unit ("mm", "cm", "in", "m").
  DrawingWindow(std::vector<Source> bodies, const QString& title, const QString& unit, QWidget* parent = nullptr);

  // For tests and scripts.
  bool exportPdf(const QString& path);
  bool exportDxf(const QString& path);
  double scale() const { return scale_; }
  int viewCount() const;
  int dimensionCount() const;
  // Adds a dimension between two points of a view (sheet mm), placed through `at`.
  bool addDimension(const QString& view, QPointF a, QPointF b, QPointF at);

protected:
  bool eventFilter(QObject* watched, QEvent* event) override;
  void keyPressEvent(QKeyEvent* e) override;

private:
  enum class Tool { Select, Dimension };
  struct ViewInfo {
    QString key;                 // "front", "top", "right", "iso"
    QGraphicsItemGroup* group = nullptr;
    std::vector<QPointF> snaps;  // ends and circle centres, group coordinates
    struct Circle {
      QPointF c;
      double r;
    };
    std::vector<Circle> circles;
    QRectF box;                  // the drawn geometry, group coordinates
    double cx = 0, cy = 0;       // the view-plane point (cm) at the group's origin
  };
  // A dimension placed by hand, in view-plane cm, so it survives a rebuild.
  struct UserDim {
    QString view;
    QPointF a, b, at;
    bool aligned = false;
    bool diameter = false;   // a: the circle's centre
  };

  void rebuild();
  QSizeF sheetSize() const;
  void drawFrame();
  QGraphicsItemGroup* drawView(const QString& key, const kernel::Projection2D& p, QPointF centre, ViewInfo& info);
  void addLinear(ViewInfo& v, QPointF a, QPointF b, QPointF at, bool aligned);
  void addDiameter(ViewInfo& v, const ViewInfo::Circle& c, QPointF at);
  QString formatLength(double paperMm) const;
  const kernel::Projection2D& projection(const QString& key);
  std::optional<std::pair<int, QPointF>> snapAt(QPointF scenePos, double tol) const;
  void setTool(Tool t);

  std::vector<Source> bodies_;
  QString unit_;
  std::map<QString, kernel::Projection2D> projections_;
  std::vector<ViewInfo> views_;
  double scale_ = 1;

  QGraphicsScene* scene_ = nullptr;
  QGraphicsView* view_ = nullptr;
  QComboBox* sheet_ = nullptr;
  QComboBox* scaleBox_ = nullptr;
  QComboBox* angle_ = nullptr;
  QCheckBox *front_ = nullptr, *top_ = nullptr, *right_ = nullptr, *iso_ = nullptr;
  QCheckBox *hidden_ = nullptr, *tangent_ = nullptr, *dims_ = nullptr;
  QLineEdit *title_ = nullptr, *number_ = nullptr, *author_ = nullptr;
  QLabel* hint_ = nullptr;

  Tool tool_ = Tool::Select;
  std::vector<std::pair<int, QPointF>> picks_;   // dimension tool: (view, group point)
  std::optional<std::pair<int, int>> pendingCircle_;   // (view, circle) waiting to be placed
  std::vector<UserDim> userDims_;
  bool panning_ = false;
  QPointF panFrom_;
};

}  // namespace tsr::app

#pragma once

#include <QAbstractScrollArea>
#include <QIcon>
#include <QList>
#include <QPixmap>
#include <QString>

#include <map>
#include <set>
#include <vector>

class QTimer;

namespace tsr::app {

// The design history along the bottom of the window, drawn as the familiar
// timeline: one icon per feature, left to right, and the history marker as a
// handle between them.
//
// - Drag a feature (or several selected ones, or a group) to move it: a ghost
//   follows the pointer and a bar shows where it lands. The stretch it may not
//   go to (before what it uses, after what uses it) is shaded red.
// - Drag the history marker: the design rolls back and forward live.
// - Click, Ctrl-click, Shift-click or drag a box over empty space to select;
//   double-click to edit; right-click for the menu; hover to see the feature's
//   geometry in the canvas.
// - Dragging near either end scrolls; the wheel scrolls sideways.
class TimelineBar : public QAbstractScrollArea {
  Q_OBJECT
public:
  struct Entry {
    enum Kind { Feature, Group, Marker };
    Kind kind = Feature;
    int featureId = 0;      // Feature
    QString name;           // the feature's or group's name; "History Marker"
    QIcon icon;
    QString tooltip;        // rich text
    QList<int> members;     // Group: its features, in order
    bool collapsed = false; // Group: shown as the folder alone (it stands for its members)
    QString group;          // Feature in an open group: that group's name
    bool rolledBack = false, suppressed = false, error = false;
    bool warning = false;   // built, but something it uses had to be guessed
  };

  explicit TimelineBar(QWidget* parent = nullptr);

  // `uses`: feature id -> the features it uses (never moved past each other).
  void setEntries(std::vector<Entry> entries, std::map<int, std::set<int>> uses);
  int count() const { return static_cast<int>(entries_.size()); }
  const Entry& entry(int i) const { return entries_[static_cast<size_t>(i)]; }
  QRect entryRect(int i) const;   // viewport coordinates
  int entryAt(const QPoint& p) const;   // -1: none
  int markerIndex() const;

  QList<int> selectedIndices() const;
  QList<int> selectedFeatureIds() const;   // features only (not groups or the marker)
  int currentIndex() const { return current_; }
  void selectFeature(int featureId);   // the only selection, scrolled into view
  void ensureVisible(int index);

  bool dragging() const { return drag_ != Drag::None; }

signals:
  void entryClicked(int index);
  void entryDoubleClicked(int index);
  void menuRequested(int index, const QPoint& globalPos);   // index -1: empty space
  void hoveredFeature(int featureId);                       // 0: none
  // Move the entries `indices` to before entry `slot` (count(): to the end).
  void moveRequested(const QList<int>& indices, int slot);
  // The history marker is dragged: how many features it replays now.
  void markerDragStarted();
  void markerDragMoved(int marker);
  void markerDragEnded(bool keep);   // false: Escape, put it back
  void selectionChanged();

protected:
  void paintEvent(QPaintEvent* e) override;
  void mousePressEvent(QMouseEvent* e) override;
  void mouseMoveEvent(QMouseEvent* e) override;
  void mouseReleaseEvent(QMouseEvent* e) override;
  void mouseDoubleClickEvent(QMouseEvent* e) override;
  void wheelEvent(QWheelEvent* e) override;
  void keyPressEvent(QKeyEvent* e) override;
  void leaveEvent(QEvent* e) override;
  void resizeEvent(QResizeEvent* e) override;
  bool viewportEvent(QEvent* e) override;
  void contextMenuEvent(QContextMenuEvent* e) override;
  QSize sizeHint() const override;

private:
  enum class Drag { None, Pending, Entries, Marker, Band };
  static constexpr int kTile = 30, kMarker = 14, kGap = 2, kPad = 6, kIcon = 22;

  void layoutEntries();
  int contentWidth() const;
  int offset() const;
  int slotAt(int x) const;   // where a drop at viewport x goes (0..count())
  int slotX(int slot) const; // viewport x of the boundary before entry `slot`
  int featuresBefore(int slot) const;   // features replayed with the marker at `slot`
  // The slots the dragged entries may go to, from what they use and what uses them.
  std::pair<int, int> allowedSlots(const QList<int>& dragged) const;
  QList<int> dragSet(int pressed) const;   // what a drag from `pressed` moves
  bool movesNothing(int slot) const;
  void setHover(int index);
  void finishDrag(bool apply, const QPoint& pos);
  void autoScroll();
  QPixmap ghost() const;

  std::vector<Entry> entries_;
  std::vector<int> x_;   // content x of each entry's left edge
  std::map<int, std::set<int>> uses_;
  std::set<int> selected_;
  int current_ = -1, anchor_ = -1, hover_ = -1;

  Drag drag_ = Drag::None;
  int pressIndex_ = -1;
  QPoint pressPos_, pointer_;
  QList<int> dragged_;
  std::pair<int, int> allowed_{0, 0};
  int dropSlot_ = -1;
  int markerFeatures_ = -1;   // while dragging the marker: where it is now
  std::set<int> bandBase_;    // selection before a box drag (Ctrl adds to it)
  QTimer* scrollTimer_ = nullptr;
};

} // namespace tsr::app

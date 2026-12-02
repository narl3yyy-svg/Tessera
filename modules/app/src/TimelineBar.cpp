#include "TimelineBar.h"

#include "Theme.h"

#include <QApplication>
#include <QContextMenuEvent>
#include <QHelpEvent>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScrollBar>
#include <QSet>
#include <QTimer>
#include <QToolTip>
#include <QWheelEvent>

#include <algorithm>

namespace tsr::app {

namespace {
constexpr QColor kDropOk(47, 143, 232);
constexpr QColor kDropNo(214, 69, 65);
}  // namespace

TimelineBar::TimelineBar(QWidget* parent) : QAbstractScrollArea(parent) {
  setObjectName(QStringLiteral("timeline"));
  setAccessibleName(tr("Timeline"));
  setFrameShape(QFrame::NoFrame);
  setFocusPolicy(Qt::StrongFocus);
  setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
  setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  viewport()->setMouseTracking(true);
  horizontalScrollBar()->setSingleStep(kTile);
  connect(horizontalScrollBar(), &QScrollBar::valueChanged, viewport(), [this] { viewport()->update(); });
  scrollTimer_ = new QTimer(this);
  scrollTimer_->setInterval(30);
  connect(scrollTimer_, &QTimer::timeout, this, &TimelineBar::autoScroll);
}

QSize TimelineBar::sizeHint() const { return {480, 52}; }

void TimelineBar::setEntries(std::vector<Entry> entries, std::map<int, std::set<int>> uses) {
  // Keep the selection (by feature id or group name) across the rebuild.
  auto key = [](const Entry& e) {
    return e.kind == Entry::Feature ? QString::number(e.featureId)
           : e.kind == Entry::Group ? QStringLiteral("g:") + e.name
                                    : QStringLiteral("marker");
  };
  QSet<QString> keep;
  for (int i : selected_) keep.insert(key(entries_[static_cast<size_t>(i)]));
  const QString currentKey = current_ >= 0 && current_ < count() ? key(entries_[static_cast<size_t>(current_)]) : QString();
  const QString anchorKey = anchor_ >= 0 && anchor_ < count() ? key(entries_[static_cast<size_t>(anchor_)]) : QString();
  if (drag_ == Drag::Entries || drag_ == Drag::Band || drag_ == Drag::Pending) {   // what they point at changed
    drag_ = Drag::None;
    scrollTimer_->stop();
    viewport()->unsetCursor();
  }

  entries_ = std::move(entries);
  uses_ = std::move(uses);
  selected_.clear();
  if (hover_ >= 0) emit hoveredFeature(0);   // what it showed may be gone
  current_ = anchor_ = hover_ = -1;
  for (int i = 0; i < count(); ++i) {
    const QString k = key(entries_[static_cast<size_t>(i)]);
    if (keep.contains(k)) selected_.insert(i);
    if (k == currentKey) current_ = i;
    if (k == anchorKey) anchor_ = i;
  }
  layoutEntries();
  if (drag_ != Drag::Marker) ensureVisible(markerIndex());
  viewport()->update();
}

void TimelineBar::layoutEntries() {
  x_.resize(entries_.size());
  int x = kPad;
  for (size_t i = 0; i < entries_.size(); ++i) {
    x_[i] = x;
    x += (entries_[i].kind == Entry::Marker ? kMarker : kTile) + kGap;
  }
  QScrollBar* sb = horizontalScrollBar();
  sb->setPageStep(viewport()->width());
  sb->setRange(0, std::max(0, contentWidth() - viewport()->width()));
}

int TimelineBar::contentWidth() const {
  if (entries_.empty()) return 2 * kPad;
  const size_t last = entries_.size() - 1;
  return x_[last] + (entries_[last].kind == Entry::Marker ? kMarker : kTile) + kPad;
}

int TimelineBar::offset() const { return horizontalScrollBar()->value(); }

QRect TimelineBar::entryRect(int i) const {
  if (i < 0 || i >= count()) return {};
  const int w = entries_[static_cast<size_t>(i)].kind == Entry::Marker ? kMarker : kTile;
  const int h = viewport()->height();
  if (entries_[static_cast<size_t>(i)].kind == Entry::Marker) return {x_[static_cast<size_t>(i)] - offset(), 0, w, h};
  return {x_[static_cast<size_t>(i)] - offset(), (h - kTile) / 2 - 2, w, kTile};
}

int TimelineBar::entryAt(const QPoint& p) const {
  for (int i = 0; i < count(); ++i) {
    QRect r = entryRect(i);
    r.setTop(0);
    r.setBottom(viewport()->height());
    if (entries_[static_cast<size_t>(i)].kind == Entry::Marker) r.adjust(-2, 0, 2, 0);   // easier to catch
    if (r.contains(p)) return i;
  }
  return -1;
}

int TimelineBar::markerIndex() const {
  for (int i = 0; i < count(); ++i)
    if (entries_[static_cast<size_t>(i)].kind == Entry::Marker) return i;
  return -1;
}

QList<int> TimelineBar::selectedIndices() const { return QList<int>(selected_.begin(), selected_.end()); }

QList<int> TimelineBar::selectedFeatureIds() const {
  QList<int> ids;
  for (int i : selected_)
    if (entries_[static_cast<size_t>(i)].kind == Entry::Feature) ids << entries_[static_cast<size_t>(i)].featureId;
  return ids;
}

void TimelineBar::selectFeature(int featureId) {
  selected_.clear();
  for (int i = 0; i < count(); ++i) {
    const Entry& e = entries_[static_cast<size_t>(i)];
    if ((e.kind == Entry::Feature && e.featureId == featureId) ||
        (e.kind == Entry::Group && e.collapsed && e.members.contains(featureId))) {
      selected_.insert(i);
      current_ = anchor_ = i;
      ensureVisible(i);
      break;
    }
  }
  viewport()->update();
  emit selectionChanged();
}

void TimelineBar::ensureVisible(int index) {
  if (index < 0 || index >= count()) return;
  const int left = x_[static_cast<size_t>(index)] - kPad;
  const int right = left + kTile + 2 * kPad;
  QScrollBar* sb = horizontalScrollBar();
  if (left < sb->value()) sb->setValue(left);
  else if (right > sb->value() + viewport()->width()) sb->setValue(right - viewport()->width());
}

int TimelineBar::slotAt(int x) const {
  const int cx = x + offset();
  int slot = 0;
  for (int i = 0; i < count(); ++i) {
    const int w = entries_[static_cast<size_t>(i)].kind == Entry::Marker ? kMarker : kTile;
    if (x_[static_cast<size_t>(i)] + w / 2 < cx) slot = i + 1;
  }
  return slot;
}

int TimelineBar::slotX(int slot) const {
  if (entries_.empty()) return kPad - offset();
  if (slot < count()) return x_[static_cast<size_t>(slot)] - kGap / 2 - offset() - 1;
  const size_t last = entries_.size() - 1;
  return x_[last] + (entries_[last].kind == Entry::Marker ? kMarker : kTile) + kGap / 2 - offset();
}

int TimelineBar::featuresBefore(int slot) const {
  int n = 0;
  for (int i = 0; i < std::min(slot, count()); ++i) {
    const Entry& e = entries_[static_cast<size_t>(i)];
    if (e.kind == Entry::Feature) ++n;
    else if (e.kind == Entry::Group && e.collapsed) n += static_cast<int>(e.members.size());
  }
  return n;
}

QList<int> TimelineBar::dragSet(int pressed) const {
  QList<int> set;
  if (selected_.count(pressed)) set = selectedIndices();
  else set << pressed;
  // An open group moves with its features.
  for (int i : QList<int>(set))
    if (const Entry& g = entries_[static_cast<size_t>(i)]; g.kind == Entry::Group && !g.collapsed)
      for (int j = 0; j < count(); ++j)
        if (entries_[static_cast<size_t>(j)].group == g.name && !set.contains(j)) set << j;
  set.removeIf([this](int i) { return entries_[static_cast<size_t>(i)].kind == Entry::Marker; });
  std::sort(set.begin(), set.end());
  return set;
}

std::pair<int, int> TimelineBar::allowedSlots(const QList<int>& dragged) const {
  std::set<int> moving;
  for (int i : dragged) {
    const Entry& e = entries_[static_cast<size_t>(i)];
    if (e.kind == Entry::Feature) moving.insert(e.featureId);
    for (int m : e.members) moving.insert(m);
  }
  std::map<int, int> where;   // feature id -> the entry that shows it
  for (int i = 0; i < count(); ++i) {
    const Entry& e = entries_[static_cast<size_t>(i)];
    if (e.kind == Entry::Feature) where[e.featureId] = i;
    else if (e.kind == Entry::Group && e.collapsed)
      for (int m : e.members) where[m] = i;
  }
  int lo = 0, hi = count();
  for (const auto& [id, used] : uses_) {
    const bool idMoves = moving.count(id) > 0;
    for (int u : used) {
      const bool uMoves = moving.count(u) > 0;
      if (idMoves && !uMoves && where.count(u)) lo = std::max(lo, where[u] + 1);       // after what it uses
      if (!idMoves && uMoves && where.count(id)) hi = std::min(hi, where[id]);         // before what uses it
    }
  }
  return {lo, hi};
}

bool TimelineBar::movesNothing(int slot) const {
  if (dragged_.isEmpty()) return true;
  // A block dropped inside or right beside itself stays where it is.
  for (int k = 1; k < dragged_.size(); ++k) {
    // Entries between the dragged ones (other than the marker) mean it is not one block.
    for (int j = dragged_[k - 1] + 1; j < dragged_[k]; ++j)
      if (entries_[static_cast<size_t>(j)].kind != Entry::Marker) return false;
  }
  return slot >= dragged_.front() && slot <= dragged_.back() + 1;
}

void TimelineBar::setHover(int index) {
  if (index == hover_) return;
  hover_ = index;
  viewport()->update();
  const bool feature = index >= 0 && entries_[static_cast<size_t>(index)].kind == Entry::Feature;
  emit hoveredFeature(feature ? entries_[static_cast<size_t>(index)].featureId : 0);
}

QPixmap TimelineBar::ghost() const {
  const int n = std::min<int>(static_cast<int>(dragged_.size()), 5);
  const qreal dpr = devicePixelRatioF();
  QPixmap pm(QSize(n * (kIcon + 4) + 6, kIcon + 8) * dpr);
  pm.setDevicePixelRatio(dpr);
  pm.fill(Qt::transparent);
  QPainter p(&pm);
  p.setRenderHint(QPainter::Antialiasing);
  QColor bg = themeColors().highlight;
  bg.setAlpha(170);
  p.setBrush(bg);
  p.setPen(Qt::NoPen);
  p.drawRoundedRect(QRectF(0, 0, pm.width() / dpr, pm.height() / dpr), 4, 4);
  for (int k = 0; k < n; ++k)
    p.drawPixmap(4 + k * (kIcon + 4), 4, entries_[static_cast<size_t>(dragged_[k])].icon.pixmap(kIcon, kIcon));
  return pm;
}

void TimelineBar::paintEvent(QPaintEvent*) {
  QPainter p(viewport());
  p.setRenderHint(QPainter::Antialiasing);
  const Theme::Colors& c = themeColors();
  const int h = viewport()->height();
  p.fillRect(viewport()->rect(), c.base);

  // Everything after the marker is rolled back: a darker band.
  if (const int m = markerIndex(); m >= 0 && m + 1 < count()) {
    QColor shade = Qt::black;
    shade.setAlpha(55);
    p.fillRect(QRect(QPoint(slotX(m + 1), 0), QPoint(viewport()->width(), h)), shade);
  }

  // While a feature is dragged: where it may not go, shaded red.
  if (drag_ == Drag::Entries) {
    QColor no = kDropNo;
    no.setAlpha(50);
    if (allowed_.first > 0) p.fillRect(QRect(QPoint(0, 0), QPoint(slotX(allowed_.first), h)), no);
    if (allowed_.second < count()) p.fillRect(QRect(QPoint(slotX(allowed_.second), 0), QPoint(viewport()->width(), h)), no);
  }

  // Open groups: a bracket under their features.
  for (int i = 0; i < count(); ++i) {
    const Entry& g = entries_[static_cast<size_t>(i)];
    if (g.kind != Entry::Group || g.collapsed) continue;
    int last = i;
    for (int j = i + 1; j < count(); ++j)
      if (entries_[static_cast<size_t>(j)].group == g.name) last = j;
    const QRect a = entryRect(i), b = entryRect(last);
    QColor bc = c.highlight;
    bc.setAlpha(210);
    p.setPen(QPen(bc, 2));
    const int y = a.bottom() + 4;
    p.drawLine(a.left() + 2, y, b.right() - 2, y);
    p.drawLine(a.left() + 2, y, a.left() + 2, y - 4);
    p.drawLine(b.right() - 2, y, b.right() - 2, y - 4);
  }

  const bool movingEntries = drag_ == Drag::Entries;
  for (int i = 0; i < count(); ++i) {
    const Entry& e = entries_[static_cast<size_t>(i)];
    const QRect r = entryRect(i);
    if (r.right() < 0 || r.left() > viewport()->width()) continue;
    if (e.kind == Entry::Marker) {
      // A handle on a thin line, as a playhead.
      const bool hot = hover_ == i || drag_ == Drag::Marker;
      const qreal cx = r.center().x() + 0.5;
      QColor line = hot ? c.highlight : c.text;
      p.setPen(QPen(line, 2));
      p.drawLine(QPointF(cx, 3), QPointF(cx, h - 3));
      QRectF handle(cx - 5, h / 2.0 - 11, 10, 22);
      p.setPen(QPen(c.base.darker(130), 1));
      p.setBrush(hot ? c.highlight : c.text);
      p.drawRoundedRect(handle, 3, 3);
      p.setPen(QPen(hot ? c.highlight.darker(160) : c.base, 1));
      for (int k = -1; k <= 1; ++k) p.drawLine(QPointF(cx - 2.5, h / 2.0 + 4 * k), QPointF(cx + 2.5, h / 2.0 + 4 * k));
      continue;
    }
    const bool sel = selected_.count(i) > 0;
    p.setOpacity(movingEntries && dragged_.contains(i) ? 0.3 : 1.0);
    QRectF tile = QRectF(r).adjusted(0.5, 0.5, -0.5, -0.5);
    if (e.error || e.warning) {
      p.setPen(Qt::NoPen);
      p.setBrush(e.error ? c.errorBackground : QColor(214, 160, 30, 150));   // a warning: amber
      p.drawRoundedRect(tile, 3, 3);
    }
    if (e.kind == Entry::Feature && !e.group.isEmpty()) {   // inside an open group
      QColor gc = c.highlight;
      gc.setAlpha(35);
      p.fillRect(tile, gc);
    }
    if (sel) {
      QColor f = c.highlight;
      f.setAlpha(120);
      p.setBrush(f);
      p.setPen(QPen(c.highlight, 1.2));
      p.drawRoundedRect(tile, 3, 3);
    } else if (hover_ == i) {
      QColor f = c.text;
      f.setAlpha(35);
      p.setBrush(f);
      p.setPen(Qt::NoPen);
      p.drawRoundedRect(tile, 3, 3);
    }
    const QIcon::Mode mode = e.suppressed ? QIcon::Disabled : QIcon::Normal;
    const QPixmap pm = e.icon.pixmap(QSize(kIcon, kIcon), devicePixelRatioF(), mode);
    const qreal base = p.opacity();
    if (e.rolledBack) p.setOpacity(base * 0.4);
    p.drawPixmap(r.left() + (kTile - kIcon) / 2, r.top() + (kTile - kIcon) / 2, pm);
    p.setOpacity(base);
    if (e.kind == Entry::Group && e.collapsed) {   // how many it holds
      QFont f = font();
      f.setPixelSize(9);
      f.setBold(true);
      p.setFont(f);
      p.setPen(c.text);
      p.drawText(r.adjusted(0, 0, -1, 1), Qt::AlignRight | Qt::AlignBottom, QString::number(e.members.size()));
    }
    if (e.suppressed) {   // struck through
      p.setPen(QPen(c.mutedText, 2));
      p.drawLine(r.left() + 5, r.bottom() - 5, r.right() - 5, r.top() + 5);
    }
    p.setOpacity(1.0);
  }

  if (drag_ == Drag::Entries && dropSlot_ >= 0) {
    const bool ok = movesNothing(dropSlot_) || (dropSlot_ >= allowed_.first && dropSlot_ <= allowed_.second);
    const int x = slotX(dropSlot_);
    p.setPen(Qt::NoPen);
    p.setBrush(ok ? kDropOk : kDropNo);
    p.drawRoundedRect(QRectF(x - 1.5, 2, 3, h - 4), 1.5, 1.5);
    const QPixmap g = ghost();
    p.setOpacity(0.85);
    p.drawPixmap(pointer_ + QPoint(8, -g.height() / int(g.devicePixelRatio()) / 2), g);
    p.setOpacity(1.0);
  }
  if (drag_ == Drag::Band) {
    QColor f = c.highlight;
    f.setAlpha(50);
    p.setBrush(f);
    p.setPen(QPen(c.highlight, 1));
    p.drawRect(QRectF(QRect(pressPos_, pointer_).normalized()).adjusted(0.5, 0.5, -0.5, -0.5));
  }
}

void TimelineBar::mousePressEvent(QMouseEvent* e) {
  setFocus(Qt::MouseFocusReason);
  QToolTip::hideText();
  const QPoint pos = e->position().toPoint();
  const int i = entryAt(pos);
  pressPos_ = pointer_ = pos;
  pressIndex_ = i;
  const bool ctrl = e->modifiers() & Qt::ControlModifier, shift = e->modifiers() & Qt::ShiftModifier;
  if (e->button() == Qt::RightButton) {
    if (i >= 0 && !selected_.count(i) && entries_[static_cast<size_t>(i)].kind != Entry::Marker) {
      selected_ = {i};
      current_ = anchor_ = i;
      emit selectionChanged();
    }
    viewport()->update();
    return;
  }
  if (e->button() != Qt::LeftButton) return;
  if (i < 0) {   // a box over empty space selects
    drag_ = Drag::Band;
    bandBase_ = ctrl ? selected_ : std::set<int>{};
    if (!ctrl) selected_.clear();
    emit selectionChanged();
    viewport()->update();
    return;
  }
  drag_ = Drag::Pending;
  if (entries_[static_cast<size_t>(i)].kind == Entry::Marker) return;
  if (ctrl) {
    if (!selected_.erase(i)) selected_.insert(i);
    anchor_ = i;
  } else if (shift && anchor_ >= 0) {
    selected_.clear();
    for (int k = std::min(anchor_, i); k <= std::max(anchor_, i); ++k)
      if (entries_[static_cast<size_t>(k)].kind != Entry::Marker) selected_.insert(k);
  } else if (!selected_.count(i)) {
    selected_ = {i};
    anchor_ = i;
  }
  current_ = i;
  emit selectionChanged();
  viewport()->update();
}

void TimelineBar::mouseMoveEvent(QMouseEvent* e) {
  pointer_ = e->position().toPoint();
  if (drag_ == Drag::None) {
    setHover(entryAt(pointer_));
    return;
  }
  if (drag_ == Drag::Pending) {
    if (!(e->buttons() & Qt::LeftButton) || pressIndex_ < 0 ||
        (pointer_ - pressPos_).manhattanLength() < QApplication::startDragDistance())
      return;
    setHover(-1);
    if (entries_[static_cast<size_t>(pressIndex_)].kind == Entry::Marker) {
      drag_ = Drag::Marker;
      markerFeatures_ = featuresBefore(markerIndex());
      viewport()->setCursor(Qt::SizeHorCursor);
      emit markerDragStarted();
    } else {
      drag_ = Drag::Entries;
      dragged_ = dragSet(pressIndex_);
      allowed_ = allowedSlots(dragged_);
      viewport()->setCursor(Qt::ClosedHandCursor);
    }
    scrollTimer_->start();
  }
  autoScroll();   // also follows the pointer
}

// Follows the pointer during a drag, scrolling when it is near either end.
void TimelineBar::autoScroll() {
  if (drag_ == Drag::None || drag_ == Drag::Pending) {
    scrollTimer_->stop();
    return;
  }
  const int edge = 24, w = viewport()->width();
  QScrollBar* sb = horizontalScrollBar();
  if (pointer_.x() < edge) sb->setValue(sb->value() - 8);
  else if (pointer_.x() > w - edge) sb->setValue(sb->value() + 8);

  switch (drag_) {
    case Drag::Entries: {
      dropSlot_ = slotAt(pointer_.x());
      const bool ok = movesNothing(dropSlot_) || (dropSlot_ >= allowed_.first && dropSlot_ <= allowed_.second);
      viewport()->setCursor(ok ? Qt::ClosedHandCursor : Qt::ForbiddenCursor);
      break;
    }
    case Drag::Marker: {
      const int f = featuresBefore(slotAt(pointer_.x()));
      if (f != markerFeatures_) {
        markerFeatures_ = f;
        emit markerDragMoved(f);   // the design follows; setEntries comes back
      }
      break;
    }
    case Drag::Band: {
      selected_ = bandBase_;
      const QRect band = QRect(pressPos_, pointer_).normalized();
      for (int i = 0; i < count(); ++i)
        if (entries_[static_cast<size_t>(i)].kind != Entry::Marker && entryRect(i).intersects(band)) selected_.insert(i);
      emit selectionChanged();
      break;
    }
    default:
      break;
  }
  viewport()->update();
}

void TimelineBar::mouseReleaseEvent(QMouseEvent* e) {
  if (e->button() != Qt::LeftButton) return;
  pointer_ = e->position().toPoint();
  if (drag_ == Drag::Pending) {
    drag_ = Drag::None;
    const bool plain = !(e->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier));
    if (pressIndex_ >= 0 && entries_[static_cast<size_t>(pressIndex_)].kind != Entry::Marker) {
      if (plain && selected_.size() > 1) {   // a click (not a drag) on one of several: just that one
        selected_ = {pressIndex_};
        anchor_ = pressIndex_;
        emit selectionChanged();
      }
      viewport()->update();
      emit entryClicked(pressIndex_);
    }
    return;
  }
  finishDrag(true, pointer_);
}

void TimelineBar::finishDrag(bool apply, const QPoint& pos) {
  const Drag was = drag_;
  drag_ = Drag::None;
  scrollTimer_->stop();
  viewport()->unsetCursor();
  viewport()->update();
  if (was == Drag::Marker) {
    emit markerDragEnded(apply);
  } else if (was == Drag::Entries && apply) {
    const int slot = slotAt(pos.x());
    if (movesNothing(slot)) return;
    if (slot < allowed_.first || slot > allowed_.second) {
      QToolTip::showText(viewport()->mapToGlobal(pos),
                         slot < allowed_.first ? tr("Can't go here: it would come before a feature it uses.")
                                               : tr("Can't go here: it would come after a feature that uses it."),
                         viewport());
      return;
    }
    const QList<int> moved = dragged_;
    dragged_.clear();
    emit moveRequested(moved, slot);
  }
  dragged_.clear();
}

void TimelineBar::mouseDoubleClickEvent(QMouseEvent* e) {
  if (e->button() != Qt::LeftButton) return;
  if (const int i = entryAt(e->position().toPoint()); i >= 0) emit entryDoubleClicked(i);
}

void TimelineBar::wheelEvent(QWheelEvent* e) {
  const QPoint d = e->angleDelta();
  const int step = std::abs(d.x()) > std::abs(d.y()) ? d.x() : d.y();
  horizontalScrollBar()->setValue(horizontalScrollBar()->value() - step / 3);
  e->accept();
}

void TimelineBar::keyPressEvent(QKeyEvent* e) {
  if (e->key() == Qt::Key_Escape) {
    if (drag_ == Drag::Marker || drag_ == Drag::Entries || drag_ == Drag::Band) {
      if (drag_ == Drag::Band) selected_ = bandBase_;
      finishDrag(false, pointer_);
    } else if (!selected_.empty()) {
      selected_.clear();
      emit selectionChanged();
      viewport()->update();
    }
    return;
  }
  if (e->key() == Qt::Key_Left || e->key() == Qt::Key_Right || e->key() == Qt::Key_Home || e->key() == Qt::Key_End) {
    if (entries_.empty()) return;
    int i = current_ < 0 ? (e->key() == Qt::Key_Left ? count() : -1) : current_;
    const int dir = e->key() == Qt::Key_Left || e->key() == Qt::Key_Home ? -1 : 1;
    const bool far = e->key() == Qt::Key_Home || e->key() == Qt::Key_End;
    int next = -1;
    for (int k = i + dir; k >= 0 && k < count(); k += dir)
      if (entries_[static_cast<size_t>(k)].kind != Entry::Marker) {
        next = k;
        if (!far) break;
      }
    if (next < 0) return;
    current_ = next;
    if (e->modifiers() & Qt::ShiftModifier && anchor_ >= 0) {
      selected_.clear();
      for (int k = std::min(anchor_, next); k <= std::max(anchor_, next); ++k)
        if (entries_[static_cast<size_t>(k)].kind != Entry::Marker) selected_.insert(k);
    } else {
      selected_ = {next};
      anchor_ = next;
    }
    ensureVisible(next);
    emit selectionChanged();
    viewport()->update();
    return;
  }
  if ((e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) && current_ >= 0) {
    emit entryDoubleClicked(current_);
    return;
  }
  QAbstractScrollArea::keyPressEvent(e);
}

void TimelineBar::leaveEvent(QEvent* e) {
  setHover(-1);
  QAbstractScrollArea::leaveEvent(e);
}

void TimelineBar::resizeEvent(QResizeEvent* e) {
  QAbstractScrollArea::resizeEvent(e);
  layoutEntries();
}

bool TimelineBar::viewportEvent(QEvent* e) {
  if (e->type() == QEvent::ToolTip) {
    auto* he = static_cast<QHelpEvent*>(e);
    const int i = drag_ == Drag::None ? entryAt(he->pos()) : -1;
    if (i >= 0 && !entries_[static_cast<size_t>(i)].tooltip.isEmpty())
      QToolTip::showText(he->globalPos(), entries_[static_cast<size_t>(i)].tooltip, viewport(), entryRect(i));
    else
      QToolTip::hideText();
    return true;
  }
  if (e->type() == QEvent::Leave) setHover(-1);
  return QAbstractScrollArea::viewportEvent(e);
}

void TimelineBar::contextMenuEvent(QContextMenuEvent* e) {
  if (drag_ != Drag::None) return;
  emit menuRequested(entryAt(e->pos()), e->globalPos());
}

}  // namespace tsr::app

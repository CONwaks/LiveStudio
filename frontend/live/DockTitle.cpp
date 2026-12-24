/******************************************************************************
    LiveStudio
    Copyright (C) 2026 ConsoftRix Ltd

    This program is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation, either version 2 of the License, or
    (at your option) any later version.

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with this program.  If not, see <http://www.gnu.org/licenses/>.
******************************************************************************/

#include "DockTitle.hpp"
#include "Options.hpp"
#include "Widgets.hpp"

#include <util/base.h>
#include <QBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QMainWindow>
#include <QPainter>
#include <QTimer>

#include "moc_DockTitle.cpp"

namespace Live {

/* The name of a folded dock, reading downwards. */
class UprightName : public QAbstractButton {
public:
	UprightName(const QString &name, QWidget *parent) : QAbstractButton(parent)
	{
		setText(name);
		setToolTip(DockTitle::tr("Open %1").arg(name));
		setAccessibleName(toolTip());
		setCursor(Qt::PointingHandCursor);
		setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
	}
	QSize sizeHint() const override
	{
		QFont bold = font();
		bold.setBold(true);
		return {DockTitle::kThick - 6, QFontMetrics(bold).horizontalAdvance(text()) + 24};
	}
	QSize minimumSizeHint() const override { return {DockTitle::kThick - 6, 40}; }

protected:
	void enterEvent(QEnterEvent *) override { update(); }
	void leaveEvent(QEvent *) override { update(); }
	void paintEvent(QPaintEvent *) override
	{
		QPainter painter(this);
		painter.setRenderHint(QPainter::Antialiasing);
		if (underMouse() || hasFocus()) {
			QColor fill = palette().color(QPalette::WindowText);
			fill.setAlphaF(0.09f);
			painter.setPen(Qt::NoPen);
			painter.setBrush(fill);
			painter.drawRoundedRect(rect(), 6, 6);
		}
		QFont bold = font();
		bold.setBold(true);
		painter.setFont(bold);
		painter.setPen(palette().color(QPalette::WindowText));
		painter.translate(width(), 0);
		painter.rotate(90);
		const QRect line(0, 0, height(), width());
		painter.drawText(line, Qt::AlignCenter,
				 painter.fontMetrics().elidedText(text(), Qt::ElideRight, height() - 16));
	}
};

DockTitle::DockTitle(QDockWidget *dock_) : QWidget(dock_), dock(dock_)
{
	setObjectName("liveDockTitle");
	setAttribute(Qt::WA_StyledBackground);
	layout = new QBoxLayout(QBoxLayout::LeftToRight, this);
	layout->setContentsMargins(12, 3, 4, 3);
	layout->setSpacing(1);
	text = new QLabel(dock->windowTitle());
	/* Dragging the title moves the dock. */
	text->setAttribute(Qt::WA_TransparentForMouseEvents);
	text->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
	layout->addWidget(text, 1);
	auto button = [&](Glyph glyph, const QString &tip) {
		auto *result = new GlyphButton(glyph, tip);
		result->setObjectName("liveTitleButton");
		result->setAccessibleName(tip + ": " + dock->windowTitle());
		result->setFixedSize(26, 26);
		result->setIconSize({14, 14});
		layout->addWidget(result);
		return result;
	};
	fold = button(Glyph::Down, tr("Collapse"));
	floating = button(Glyph::Float, tr("Take out of the window, or put back"));
	close = button(Glyph::Close, tr("Close"));
	connect(fold, &QToolButton::clicked, this, &DockTitle::Clicked);
	connect(floating, &QToolButton::clicked, dock, [this] { dock->setFloating(!dock->isFloating()); });
	connect(close, &QToolButton::clicked, dock, &QWidget::close);
	connect(dock, &QWidget::windowTitleChanged, text, &QLabel::setText);
	connect(dock, &QDockWidget::featuresChanged, this, &DockTitle::ApplyFeatures);
	ApplyFeatures(dock->features());
}

void DockTitle::ApplyFeatures(QDockWidget::DockWidgetFeatures features)
{
	floating->setVisible(!strip && (features & QDockWidget::DockWidgetFloatable));
	close->setVisible(!strip && (features & QDockWidget::DockWidgetClosable));
	/* Locking the docks takes this away as well. */
	if (strip && !(features & QDockWidget::DockWidgetVerticalTitleBar)) {
		dock->setFeatures(features | QDockWidget::DockWidgetVerticalTitleBar);
	}
}

void DockTitle::SetFolded(bool folded, bool upright, Qt::DockWidgetArea area, const QList<QDockWidget *> &tabs)
{
	strip = folded && upright;
	qDeleteAll(names);
	names.clear();
	text->setVisible(!strip);
	layout->setDirection(strip ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
	layout->setContentsMargins(strip ? QMargins(3, 4, 3, 4) : QMargins(12, 3, 4, 3));
	layout->removeWidget(fold);
	if (strip) {
		layout->insertWidget(0, fold, 0, Qt::AlignHCenter);
		for (QDockWidget *tab : QList<QDockWidget *>{dock} + tabs) {
			auto *name = new UprightName(tab->windowTitle(), this);
			connect(name, &QAbstractButton::clicked, this,
				[this, id = tab->objectName()] { emit TabClicked(id); });
			layout->addWidget(name);
			names << name;
			name->show();
		}
		auto *rest = new QWidget(this);
		rest->setAttribute(Qt::WA_TransparentForMouseEvents);
		layout->addWidget(rest, 1);
		names << rest;
		rest->show();
	} else {
		layout->insertWidget(1, fold);
	}
	fold->SetGlyph(!folded ? Glyph::Down
		       : !strip ? (area == Qt::BottomDockWidgetArea ? Glyph::Up : Glyph::Right)
		       : area == Qt::RightDockWidgetArea ? Glyph::Left
							 : Glyph::Right);
	fold->setToolTip(folded ? tr("Expand") : tr("Collapse"));
	fold->setAccessibleName(fold->toolTip() + ": " + dock->windowTitle());
	const auto features = dock->features();
	dock->setFeatures(strip ? features | QDockWidget::DockWidgetVerticalTitleBar
				: features & ~QDockWidget::DockWidgetFeatures(QDockWidget::DockWidgetVerticalTitleBar));
	ApplyFeatures(dock->features());
	updateGeometry();
}

QSize DockTitle::sizeHint() const
{
	return strip ? QSize(kThick, 160) : QSize(140, kThick);
}

QSize DockTitle::minimumSizeHint() const
{
	return strip ? QSize(kThick, 36) : QSize(108, kThick);
}

/* ------------------------------------------------------------------------- */

DockFolder::DockFolder(QMainWindow *window_) : QObject(window_), window(window_) {}

QDockWidget *DockFolder::Find(const QString &id) const
{
	return id.isEmpty() ? nullptr : window->findChild<QDockWidget *>(id);
}

void DockFolder::Attach(QDockWidget *dock)
{
	const QString id = dock->objectName();
	if (id.isEmpty() || qobject_cast<DockTitle *>(dock->titleBarWidget())) {
		return;
	}
	auto *title = new DockTitle(dock);
	dock->setTitleBarWidget(title);
	connect(title, &DockTitle::Clicked, this, [this, id] { Toggle(id); }, Qt::QueuedConnection);
	connect(title, &DockTitle::TabClicked, this, [this, id](const QString &tab) { Open(id, tab); },
		Qt::QueuedConnection);
	/* Opened from the menu: the one that was asked for has to be seen. */
	connect(dock->toggleViewAction(), &QAction::triggered, this, [this, id](bool shown) {
		if (!shown) {
			return;
		}
		for (const auto &[folded, fold] : folds) {
			if (folded == id || fold.tabs.contains(id)) {
				Open(QString(folded), id);
				return;
			}
		}
	});
	connect(dock, &QDockWidget::visibilityChanged, this, &DockFolder::ArrangeLater);
	connect(dock, &QDockWidget::dockLocationChanged, this, &DockFolder::ArrangeLater);
	connect(dock, &QDockWidget::topLevelChanged, this, &DockFolder::ArrangeLater);
}

void DockFolder::Toggle(const QString &id)
{
	if (folds.count(id)) {
		Open(id, id);
	} else if (QDockWidget *dock = Find(id)) {
		QStringList tabs;
		if (!dock->isFloating()) {
			for (QDockWidget *tab : window->tabifiedDockWidgets(dock)) {
				if (!tab->isHidden()) {
					tabs << tab->objectName();
				}
			}
		}
		Close(dock, tabs, dock->size());
		Save();
	}
}

/* Qt gives a dock without visible contents no size at all, and the docks beside
 * it would have to follow. */
static void KeepSize(QWidget *content, bool keep)
{
	QSizePolicy policy = content->sizePolicy();
	policy.setRetainSizeWhenHidden(keep);
	content->setSizePolicy(policy);
}

void DockFolder::Close(QDockWidget *dock, const QStringList &tabs, QSize size)
{
	for (const QString &tab : tabs) {
		if (QDockWidget *other = Find(tab)) {
			other->hide();
		}
	}
	Fold &fold = folds[dock->objectName()];
	fold = {dock, tabs, size, dock->minimumSize(), dock->maximumSize(), {}, {}};
	if (QWidget *content = dock->widget()) {
		fold.contentSmallest = content->minimumSize();
		fold.contentLargest = content->maximumSize();
		KeepSize(content, true);
		content->hide();
	}
	Arrange();
	if (dock->isFloating()) {
		return;
	}
	/* The docks beside it keep the row, or the column, as big as it was. */
	QList<QDockWidget *> beside;
	for (QDockWidget *other : window->findChildren<QDockWidget *>(Qt::FindDirectChildrenOnly)) {
		if (other != dock && !other->isHidden() && !other->isFloating() && !folds.count(other->objectName()) &&
		    window->dockWidgetArea(other) == window->dockWidgetArea(dock)) {
			beside << other;
		}
	}
	const Qt::DockWidgetArea area = window->dockWidgetArea(dock);
	const bool side = area == Qt::LeftDockWidgetArea || area == Qt::RightDockWidgetArea;
	QTimer::singleShot(0, this, [this, beside, side, size] {
		if (!beside.isEmpty()) {
			window->resizeDocks(beside, QList<int>(beside.size(), side ? size.width() : size.height()),
					    side ? Qt::Horizontal : Qt::Vertical);
		}
	});
}

void DockFolder::Open(const QString &id, const QString &front)
{
	const auto found = folds.find(id);
	if (found == folds.end()) {
		return;
	}
	const Fold fold = found->second;
	folds.erase(found);
	Save();
	if (!fold.dock) {
		return;
	}
	if (auto *title = qobject_cast<DockTitle *>(fold.dock->titleBarWidget())) {
		title->SetFolded(false, false, Qt::NoDockWidgetArea, {});
	}
	if (QWidget *content = fold.dock->widget()) {
		KeepSize(content, false);
		content->setMinimumSize(fold.contentSmallest);
		content->setMaximumSize(fold.contentLargest);
		content->show();
	}
	fold.dock->setMinimumSize(fold.smallest);
	fold.dock->setMaximumSize(fold.largest);
	fold.dock->show();
	for (const QString &tab : fold.tabs) {
		if (QDockWidget *other = Find(tab)) {
			other->show();
		}
	}
	Arrange();
	/* Once the window has taken in the new limits. */
	QTimer::singleShot(0, this, [this, fold, front] {
		if (!fold.dock) {
			return;
		}
		if (fold.dock->isFloating()) {
			fold.dock->resize(fold.size);
		} else {
			window->resizeDocks({fold.dock}, {fold.size.width()}, Qt::Horizontal);
			window->resizeDocks({fold.dock}, {fold.size.height()}, Qt::Vertical);
		}
		if (QDockWidget *wanted = Find(front)) {
			wanted->raise();
		}
	});
}

void DockFolder::OpenAll()
{
	while (!folds.empty()) {
		const QString id = folds.begin()->first;
		Open(id, id);
	}
}

void DockFolder::ArrangeLater()
{
	if (!waiting && !folds.empty()) {
		waiting = true;
		QTimer::singleShot(0, this, [this] {
			waiting = false;
			Arrange();
		});
	}
}

void DockFolder::Arrange()
{
	const auto docks = window->findChildren<QDockWidget *>(Qt::FindDirectChildrenOnly);
	for (const auto &[id, fold] : folds) {
		QDockWidget *dock = fold.dock;
		auto *title = dock ? qobject_cast<DockTitle *>(dock->titleBarWidget()) : nullptr;
		if (!title) {
			continue;
		}
		const Qt::DockWidgetArea area = window->dockWidgetArea(dock);
		const bool side = area == Qt::LeftDockWidgetArea || area == Qt::RightDockWidgetArea;
		bool company = false;
		for (QDockWidget *other : docks) {
			company |= other != dock && !other->isFloating() && !other->isHidden() &&
				   !folds.count(other->objectName()) && window->dockWidgetArea(other) == area;
		}
		const bool strip = !dock->isFloating() && (side ? !company : company);
		QList<QDockWidget *> tabs;
		for (const QString &tab : fold.tabs) {
			if (QDockWidget *other = Find(tab)) {
				tabs << other;
			}
		}
		title->SetFolded(true, strip, area, tabs);
		constexpr int kThick = DockTitle::kThick;
		if (dock->widget()) {
			dock->widget()->setMinimumSize(1, 1);
			dock->widget()->setMaximumSize(strip ? QSize(1, QWIDGETSIZE_MAX) : QSize(QWIDGETSIZE_MAX, 1));
		}
		dock->setMinimumSize(strip ? QSize(kThick, 0) : QSize(0, kThick));
		dock->setMaximumSize(strip ? QSize(kThick, QWIDGETSIZE_MAX) : QSize(QWIDGETSIZE_MAX, kThick));
	}
}

void DockFolder::Save() const
{
	QJsonArray list;
	for (const auto &[id, fold] : folds) {
		list.append(QJsonObject{{"dock", id},
					{"tabs", QJsonArray::fromStringList(fold.tabs)},
					{"width", fold.size.width()},
					{"height", fold.size.height()}});
	}
	Options::Get().SetText("FoldedDocks", QJsonDocument(list).toJson(QJsonDocument::Compact));
}

void DockFolder::Restore()
{
	/* An earlier version hid minimised docks. */
	for (const QString &id : Options::Get().Text("MinimizedDocks").split('|', Qt::SkipEmptyParts)) {
		if (QDockWidget *dock = Find(id)) {
			dock->show();
		}
	}
	Options::Get().SetText("MinimizedDocks", QString());
	for (const QJsonValue &entry :
	     QJsonDocument::fromJson(Options::Get().Text("FoldedDocks").toUtf8()).array()) {
		QStringList tabs;
		for (const QJsonValue &tab : entry["tabs"].toArray()) {
			tabs << tab.toString();
		}
		QDockWidget *dock = Find(entry["dock"].toString());
		if (dock && !dock->isHidden() && !folds.count(dock->objectName())) {
			Close(dock, tabs, {entry["width"].toInt(), entry["height"].toInt()});
		}
	}
}

} // namespace Live

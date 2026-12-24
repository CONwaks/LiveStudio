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

#pragma once

#include <QDockWidget>
#include <QPointer>
#include <QStringList>
#include <QWidget>

#include <map>

class QBoxLayout;
class QLabel;
class QMainWindow;

namespace Live {

class DockTitle;
class GlyphButton;

/* Folds docks down to their title bar where they are. One that shares its side
 * of the window with open docks gives them its room; one that has a side of its
 * own gives the room to the picture. */
class DockFolder : public QObject {
	Q_OBJECT

public:
	explicit DockFolder(QMainWindow *window);
	/* Gives the dock a title bar with a collapse button. */
	void Attach(QDockWidget *dock);
	/* Folds what was folded when the app closed. */
	void Restore();
	void Toggle(const QString &id);
	void OpenAll();

private:
	struct Fold {
		QPointer<QDockWidget> dock;
		/* Docks in the same place, behind tabs. */
		QStringList tabs;
		QSize size;
		QSize smallest;
		QSize largest;
		QSize contentSmallest, contentLargest;
	};
	QMainWindow *window;
	std::map<QString, Fold> folds;
	bool waiting = false;

	QDockWidget *Find(const QString &id) const;
	void Close(QDockWidget *dock, const QStringList &tabs, QSize size);
	void Open(const QString &id, const QString &front);
	void ArrangeLater();
	void Arrange();
	void Save() const;
};

class DockTitle : public QWidget {
	Q_OBJECT

public:
	explicit DockTitle(QDockWidget *dock);
	/* `strip`: upright beside other docks. `tabs`: docks folded with it. */
	void SetFolded(bool folded, bool strip, Qt::DockWidgetArea area, const QList<QDockWidget *> &tabs);
	QSize sizeHint() const override;
	QSize minimumSizeHint() const override;

	static constexpr int kThick = 36;

signals:
	void Clicked();
	void TabClicked(const QString &id);

private:
	QDockWidget *dock;
	QBoxLayout *layout;
	QLabel *text;
	GlyphButton *fold;
	GlyphButton *floating;
	GlyphButton *close;
	QList<QWidget *> names;
	bool strip = false;

	void ApplyFeatures(QDockWidget::DockWidgetFeatures features);
};

} // namespace Live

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

#include <obs.hpp>

#include <QAbstractButton>
#include <QImage>
#include <QScrollArea>
#include <QString>
#include <QToolButton>
#include <QWidget>

class QComboBox;
class QMenu;
class QPainter;

namespace Live {

class Engine;
struct Content;
enum class OverlayState;

enum class Glyph {
	Listen,
	Bible,
	Songs,
	Slides,
	Excerpts,
	Timer,
	Alerts,
	Assistant,
	Up,
	Down,
	Left,
	Right,
	Float,
	Close,
	Settings,
	Sun,
	Moon,
	Studio,
	Camera,
	Pause,
	Play,
	Stop,
	Record,
	Live,
	Plus,
	Layers,
	Star,
	Weak,
};

/* Draws in a square of 22 units. */
void DrawGlyph(QPainter *painter, Glyph glyph, const QColor &ink);

/* A tool button with one of our icons, in the colour of its text. */
class GlyphButton : public QToolButton {
	Q_OBJECT

public:
	GlyphButton(Glyph glyph, const QString &tip, QWidget *parent = nullptr);
	void SetGlyph(Glyph glyph);
	/* Tooltip, and name for screen readers. */
	void SetTip(const QString &tip);

protected:
	void changeEvent(QEvent *event) override;
	void paintEvent(QPaintEvent *event) override;

private:
	Glyph glyph;
	QRgb ink = 0;

	void Draw();
};

/* A page switch in the sidebar: drawn icon with a word below. */
class RailButton : public QAbstractButton {
	Q_OBJECT

public:
	RailButton(Glyph icon, const QString &text, QWidget *parent = nullptr);
	/* A dot for new detections or a running timer. */
	void SetNotice(bool notice);
	/* Only the icon in this height, where there is little room. 0: with
	 * the word. */
	void SetSmall(int height);
	QSize sizeHint() const override { return small ? QSize(40, small) : QSize(66, 54); }
	QSize minimumSizeHint() const override { return sizeHint(); }

protected:
	void paintEvent(QPaintEvent *event) override;
	void enterEvent(QEnterEvent *event) override;
	void leaveEvent(QEvent *event) override;

private:
	Glyph icon;
	bool notice = false;
	int small = 0;
};

/* A 16:9 picture of some content with a coloured frame. */
class MonitorView : public QWidget {
	Q_OBJECT

public:
	enum class Role { Ready, OnAir };
	explicit MonitorView(Role role, QWidget *parent = nullptr);
	void SetContent(const Content &content);
	QSize sizeHint() const override { return {180, 102}; }
	bool hasHeightForWidth() const override { return true; }
	int heightForWidth(int width) const override { return qMin(width * 9 / 16, tallest); }
	void SetTallest(int height);

signals:
	void Activated();

protected:
	void paintEvent(QPaintEvent *event) override;
	void mouseDoubleClickEvent(QMouseEvent *event) override;

private:
	Role role;
	QImage picture;
	bool filled = false;
	int tallest = 1000;
};

/* Scrolls down when it is low, but is never narrower than its page. */
class PageArea : public QScrollArea {
	Q_OBJECT

public:
	explicit PageArea(QWidget *page, QWidget *parent = nullptr);
	QSize minimumSizeHint() const override;

protected:
	bool eventFilter(QObject *object, QEvent *event) override;
};

/* Checkable entries that choose where an overlay is visible. */
void AddDestinations(QMenu *menu, Engine *engine, int overlay);
/* Everything about one overlay: its scene, on or off and where it shows.
 * `scene` is offered first and may be null. */
void OpenOverlayMenu(Engine *engine, int overlay, obs_source_t *scene, const QPoint &position);
/* A state that the theme gives colours to. */
void SetState(QWidget *widget, const char *state);
/* None, red when assigned, green when active. */
void SetOverlayState(QWidget *widget, OverlayState state);

/* Puts the names in a window's forms level with their fields. */
void AlignForms(QWidget *window);

/* Editor for a theme. Returns the name of the saved theme, or empty. */
QString EditLook(QWidget *parent, const QString &name);
void FillLooks(QComboBox *box, const QString &selected, bool withDefault);

} // namespace Live

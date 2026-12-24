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

#include "Widgets.hpp"
#include "LiveEngine.hpp"
#include "Presenter.hpp"
#include "ScriptureSource.hpp"

#include <OBSApp.hpp>
#include <obs-frontend-api.h>
#include <qt-wrappers.hpp>

#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QCoreApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFontComboBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QScreen>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QSlider>
#include <QSpinBox>
#include <QPainterPath>
#include <QPushButton>
#include <QStyle>
#include <QTabWidget>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <cmath>

#include "moc_Widgets.cpp"

namespace Live {

static QString Tr(const char *text)
{
	return QCoreApplication::translate("Live", text);
}

static const QColor kAccent(46, 139, 255);
static const QColor kRed(224, 62, 58);

void DrawGlyph(QPainter *painter, Glyph glyph, const QColor &ink)
{
	painter->setPen(QPen(ink, 1.7, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
	painter->setBrush(Qt::NoBrush);
	QPainterPath path;
	auto line = [&path](std::initializer_list<QPointF> points) {
		path.moveTo(*points.begin());
		for (const QPointF &point : points) {
			path.lineTo(point);
		}
	};
	auto solid = [&] {
		painter->setPen(Qt::NoPen);
		painter->setBrush(ink);
	};
	switch (glyph) {
	case Glyph::Listen:
		path.addRoundedRect(QRectF(7.5, 1, 7, 12), 3.5, 3.5);
		path.moveTo(3.5, 9.5);
		path.cubicTo(3.5, 19, 18.5, 19, 18.5, 9.5);
		line({{11, 16.8}, {11, 20.5}});
		break;
	case Glyph::Bible:
		path.addRoundedRect(QRectF(4, 1.5, 14, 18.5), 2, 2);
		line({{4, 16}, {18, 16}});
		line({{11, 4.5}, {11, 12.5}});
		line({{8, 7}, {14, 7}});
		break;
	case Glyph::Songs:
		path.addEllipse(QPointF(6, 17), 3, 2.6);
		path.addEllipse(QPointF(16, 15), 3, 2.6);
		line({{9, 17}, {9, 4.5}, {19, 2}, {19, 15}});
		break;
	case Glyph::Slides:
		path.addRoundedRect(QRectF(1.5, 2.5, 19, 13), 1.5, 1.5);
		line({{11, 15.5}, {11, 20}});
		line({{7, 20}, {15, 20}});
		line({{5.5, 7}, {13, 7}});
		line({{5.5, 11}, {16.5, 11}});
		break;
	case Glyph::Excerpts:
		for (double x : {2.5, 12.0}) {
			path.addRoundedRect(QRectF(x, 9.5, 7, 7), 1.5, 1.5);
			path.moveTo(x, 11);
			path.cubicTo(x, 6.5, x + 1.5, 4.5, x + 5, 4);
		}
		break;
	case Glyph::Timer:
		path.addEllipse(QPointF(11, 12), 8.2, 8.2);
		line({{11, 7.2}, {11, 12}, {14.2, 13.8}});
		line({{8.5, 1.2}, {13.5, 1.2}});
		break;
	case Glyph::Alerts:
		line({{3, 8.5}, {3, 13}, {6.5, 13}, {15.5, 17.5}, {15.5, 4}, {6.5, 8.5}, {3, 8.5}});
		line({{7, 13.4}, {8.4, 19}, {11, 19}, {9.9, 15}});
		path.moveTo(18.2, 8);
		path.cubicTo(20, 9.4, 20, 12.1, 18.2, 13.5);
		break;
	case Glyph::Assistant: {
		auto spark = [&path](QPointF c, double r) {
			path.moveTo(c.x(), c.y() - r);
			path.quadTo(c.x() + r * 0.16, c.y() - r * 0.16, c.x() + r, c.y());
			path.quadTo(c.x() + r * 0.16, c.y() + r * 0.16, c.x(), c.y() + r);
			path.quadTo(c.x() - r * 0.16, c.y() + r * 0.16, c.x() - r, c.y());
			path.quadTo(c.x() - r * 0.16, c.y() - r * 0.16, c.x(), c.y() - r);
		};
		spark({9, 12.5}, 7.5);
		spark({17.8, 4.6}, 3);
		break;
	}
	case Glyph::Up:
		line({{4.5, 14}, {11, 7.5}, {17.5, 14}});
		break;
	case Glyph::Down:
		line({{4.5, 8}, {11, 14.5}, {17.5, 8}});
		break;
	case Glyph::Left:
		line({{14, 4.5}, {7.5, 11}, {14, 17.5}});
		break;
	case Glyph::Right:
		line({{8, 4.5}, {14.5, 11}, {8, 17.5}});
		break;
	case Glyph::Float:
		line({{9, 4}, {4, 4}, {4, 18}, {18, 18}, {18, 13}});
		line({{12.5, 4}, {18, 4}, {18, 9.5}});
		line({{18, 4}, {10, 12}});
		break;
	case Glyph::Close:
		line({{5, 5}, {17, 17}});
		line({{17, 5}, {5, 17}});
		break;
	case Glyph::Settings:
		for (const auto &[y, x] : {std::pair(5.0, 14.0), std::pair(11.0, 7.5), std::pair(17.0, 13.0)}) {
			line({{2.5, y}, {x - 2.4, y}});
			line({{x + 2.4, y}, {19.5, y}});
			path.addEllipse(QPointF(x, y), 2.4, 2.4);
		}
		break;
	case Glyph::Sun:
		path.addEllipse(QPointF(11, 11), 4, 4);
		for (int i = 0; i < 8; i++) {
			const double a = i * 3.14159265 / 4;
			line({{11 + 7 * std::cos(a), 11 + 7 * std::sin(a)}, {11 + 9 * std::cos(a), 11 + 9 * std::sin(a)}});
		}
		break;
	case Glyph::Moon:
		path.moveTo(18.5, 13.2);
		path.cubicTo(12, 15.8, 6.6, 10, 9, 3.4);
		path.cubicTo(-0.8, 6.6, 1.8, 19.4, 11, 19);
		path.cubicTo(14.4, 18.9, 17.3, 16.6, 18.5, 13.2);
		break;
	case Glyph::Studio:
		path.addRoundedRect(QRectF(1.5, 5, 8, 12), 1.5, 1.5);
		path.addRoundedRect(QRectF(12.5, 5, 8, 12), 1.5, 1.5);
		break;
	case Glyph::Camera:
		path.addRoundedRect(QRectF(1.5, 5, 12.5, 12), 2, 2);
		line({{14, 9.8}, {20, 6.5}, {20, 15.5}, {14, 12.2}});
		break;
	case Glyph::Pause:
		solid();
		path.addRoundedRect(QRectF(5, 4, 4, 14), 1, 1);
		path.addRoundedRect(QRectF(13, 4, 4, 14), 1, 1);
		break;
	case Glyph::Play:
		solid();
		line({{6, 3.5}, {18, 11}, {6, 18.5}, {6, 3.5}});
		break;
	case Glyph::Stop:
		solid();
		path.addRoundedRect(QRectF(4.5, 4.5, 13, 13), 2, 2);
		break;
	case Glyph::Record:
		solid();
		path.addEllipse(QPointF(11, 11), 6.5, 6.5);
		break;
	case Glyph::Live:
		path.addEllipse(QPointF(11, 11), 2, 2);
		path.moveTo(6.8, 6.8);
		path.cubicTo(4.4, 9.2, 4.4, 12.8, 6.8, 15.2);
		path.moveTo(15.2, 6.8);
		path.cubicTo(17.6, 9.2, 17.6, 12.8, 15.2, 15.2);
		path.moveTo(3.9, 3.9);
		path.cubicTo(0.1, 7.8, 0.1, 14.2, 3.9, 18.1);
		path.moveTo(18.1, 3.9);
		path.cubicTo(21.9, 7.8, 21.9, 14.2, 18.1, 18.1);
		break;
	case Glyph::Star:
		line({{11, 3}, {13.4, 8.2}, {19, 8.9}, {14.8, 12.8}, {15.9, 18.4}, {11, 15.6}, {6.1, 18.4}, {7.2, 12.8}, {3, 8.9}, {8.6, 8.2}, {11, 3}});
		break;
	case Glyph::Weak:
		line({{11, 3.5}, {19.5, 18.5}, {2.5, 18.5}, {11, 3.5}});
		line({{11, 9}, {11, 13.2}});
		line({{11, 15.9}, {11, 16}});
		break;
	case Glyph::Plus:
		line({{11, 4}, {11, 18}});
		line({{4, 11}, {18, 11}});
		break;
	case Glyph::Layers:
		line({{11, 2.5}, {20, 7.5}, {11, 12.5}, {2, 7.5}, {11, 2.5}});
		line({{2, 12}, {11, 17}, {20, 12}});
		break;
	}
	painter->drawPath(path);
}

GlyphButton::GlyphButton(Glyph glyph_, const QString &tip, QWidget *parent) : QToolButton(parent), glyph(glyph_)
{
	setIconSize({16, 16});
	SetTip(tip);
	/* Without an icon Qt leaves no room for one. */
	ink = palette().color(QPalette::ButtonText).rgba();
	Draw();
}

void GlyphButton::SetTip(const QString &tip)
{
	setToolTip(tip);
	setAccessibleName(tip);
}

void GlyphButton::SetGlyph(Glyph next)
{
	if (next != glyph) {
		glyph = next;
		Draw();
	}
}

void GlyphButton::Draw()
{
	QColor color = QColor::fromRgba(ink);
	QIcon icon;
	for (const QIcon::Mode mode : {QIcon::Normal, QIcon::Disabled}) {
		const double ratio = devicePixelRatioF();
		QPixmap pixmap(iconSize() * ratio);
		pixmap.setDevicePixelRatio(ratio);
		pixmap.fill(Qt::transparent);
		QPainter painter(&pixmap);
		painter.setRenderHint(QPainter::Antialiasing);
		painter.scale(iconSize().width() / 22.0, iconSize().height() / 22.0);
		if (mode == QIcon::Disabled) {
			color.setAlphaF(0.45f);
		}
		DrawGlyph(&painter, glyph, color);
		painter.end();
		icon.addPixmap(pixmap, mode);
	}
	setIcon(icon);
}

void GlyphButton::changeEvent(QEvent *event)
{
	QToolButton::changeEvent(event);
	if (event->type() == QEvent::StyleChange || event->type() == QEvent::PaletteChange) {
		update();
	}
}

void GlyphButton::paintEvent(QPaintEvent *event)
{
	/* The theme's text colour is only known here. */
	const QRgb now = palette().color(QPalette::ButtonText).rgba();
	if (now != ink || icon().isNull()) {
		ink = now;
		Draw();
	}
	QToolButton::paintEvent(event);
}

RailButton::RailButton(Glyph icon_, const QString &text, QWidget *parent) : QAbstractButton(parent), icon(icon_)
{
	setText(text);
	setCheckable(true);
	setAutoExclusive(true);
	setAccessibleName(text);
	setFocusPolicy(Qt::StrongFocus);
	setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
}

void RailButton::SetNotice(bool next)
{
	if (next != notice) {
		notice = next;
		update();
	}
}

void RailButton::SetSmall(int next)
{
	if (next != small) {
		small = next;
		setToolTip(small ? accessibleName() : QString());
		updateGeometry();
		update();
	}
}

void RailButton::enterEvent(QEnterEvent *event)
{
	QAbstractButton::enterEvent(event);
	update();
}

void RailButton::leaveEvent(QEvent *event)
{
	QAbstractButton::leaveEvent(event);
	update();
}

void RailButton::paintEvent(QPaintEvent *)
{
	QPainter painter(this);
	painter.setRenderHint(QPainter::Antialiasing);
	QColor ink = palette().color(QPalette::WindowText);
	const bool on = isChecked();

	if (on || underMouse() || hasFocus()) {
		QColor fill = on ? kAccent : ink;
		fill.setAlphaF(on ? 0.18f : 0.08f);
		painter.setPen(hasFocus() ? QPen(kAccent, 1.5) : QPen(Qt::NoPen));
		painter.setBrush(fill);
		painter.drawRoundedRect(QRectF(rect()).adjusted(3, 2, -3, -2), 8, 8);
	}
	if (on) {
		/* A bar at the edge: colour is not the only sign. */
		painter.setPen(Qt::NoPen);
		painter.setBrush(kAccent);
		painter.drawRoundedRect(QRectF(0, height() * 0.28, 3, height() * 0.44), 1.5, 1.5);
	} else {
		ink.setAlphaF(0.72f);
	}

	painter.save();
	painter.translate(width() / 2.0 - 10, small ? height() / 2.0 - 10 : 7);
	painter.scale(20 / 22.0, 20 / 22.0);
	DrawGlyph(&painter, icon, ink);
	painter.restore();

	if (notice) {
		painter.setPen(Qt::NoPen);
		painter.setBrush(kRed);
		painter.drawEllipse(QPointF(width() / 2.0 + 13, 9), 4, 4);
	}
	if (small) {
		return;
	}
	QFont caption = font();
	caption.setPointSizeF(std::max(7.5, caption.pointSizeF() * 0.85));
	caption.setBold(on);
	painter.setFont(caption);
	painter.setPen(ink);
	painter.drawText(QRect(0, 30, width(), height() - 32), Qt::AlignCenter, text());
}

MonitorView::MonitorView(Role role_, QWidget *parent) : QWidget(parent), role(role_)
{
	QSizePolicy policy(QSizePolicy::Expanding, QSizePolicy::Preferred);
	policy.setHeightForWidth(true);
	setSizePolicy(policy);
	setMinimumSize(96, 54);
	setAccessibleName(role == Role::Ready ? tr("Ready") : tr("On air"));
}

void MonitorView::SetContent(const Content &content)
{
	filled = content.Valid();
	picture = content.Paint(QSize(640, 360));
	setAccessibleDescription(content.label);
	update();
}

void MonitorView::SetTallest(int height)
{
	if (height != tallest) {
		tallest = height;
		updateGeometry();
	}
}

void MonitorView::mouseDoubleClickEvent(QMouseEvent *)
{
	emit Activated();
}

void MonitorView::paintEvent(QPaintEvent *)
{
	QPainter painter(this);
	painter.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
	QSizeF size = QSizeF(16, 9).scaled(QSizeF(width() - 4, height() - 4), Qt::KeepAspectRatio);
	QRectF frame(QPointF(), size);
	frame.moveCenter(QRectF(rect()).center());

	QPainterPath shape;
	shape.addRoundedRect(frame, 6, 6);
	painter.save();
	painter.setClipPath(shape);
	painter.fillRect(frame, QColor(14, 20, 28));
	if (filled) {
		/* A checkerboard shows which parts are see-through. */
		for (int y = 0; y * 8 < frame.height(); y++) {
			for (int x = y % 2; x * 8 < frame.width(); x += 2) {
				painter.fillRect(QRectF(frame.left() + x * 8, frame.top() + y * 8, 8, 8),
						 QColor(30, 38, 48));
			}
		}
		painter.drawImage(frame, picture);
	} else {
		painter.setPen(QColor(150, 160, 172));
		painter.drawText(frame, Qt::AlignCenter, role == Role::Ready ? tr("Nothing ready") : tr("Nothing on air"));
	}
	painter.restore();
	const QColor line = !filled ? QColor(110, 120, 132, 110) : role == Role::Ready ? kAccent : kRed;
	painter.setBrush(Qt::NoBrush);
	painter.setPen(QPen(line, 2));
	painter.drawPath(shape);
}

void AddDestinations(QMenu *menu, Engine *engine, int overlay)
{
	const uint32_t current = engine->OverlayDestinations(overlay);
	auto add = [&](const QString &text, uint32_t bits) {
		QAction *action = menu->addAction(text);
		action->setCheckable(true);
		action->setChecked((current & bits) == bits);
		QObject::connect(action, &QAction::triggered, engine, [engine, overlay, bits](bool on) {
			const uint32_t now = engine->OverlayDestinations(overlay);
			engine->SetOverlayDestinations(overlay, on ? (now | bits) : (now & ~bits));
		});
	};
	add(Tr("All outputs"), kDestAll);
	menu->addSeparator();
	add(Tr("Program, stream and recording"), kDestProgram);
	for (int i = 0; i < kOutputCount; i++) {
		add(Tr("Output %1").arg(i + 1), DestOutput(i));
	}
}

void OpenOverlayMenu(Engine *engine, int overlay, obs_source_t *scene, const QPoint &position)
{
	QMenu menu;
	OBSSource kept = scene;
	OBSSource assigned = engine->AssignedScene(overlay);
	const OverlayState state = engine->StateOf(overlay);
	menu.addSection(Tr("Overlay %1").arg(overlay + 1));
	if (state != OverlayState::Empty) {
		menu.addAction(state == OverlayState::Active ? Tr("Take it off") : Tr("Show it"), engine,
			       [engine, overlay] { engine->PressOverlay(overlay, nullptr); });
	}
	if (!(engine->OverlayDestinations(overlay) & kDestProgram)) {
		menu.addAction(Tr("Show on Program"), engine, [engine, overlay] {
			engine->SetOverlayDestinations(overlay, engine->OverlayDestinations(overlay) | kDestProgram);
		});
	}
	if (kept && kept != assigned) {
		const QString name = QString(QT_UTF8(obs_source_get_name(kept))).replace('&', "&&");
		menu.addAction(Tr("Assign “%1”, without showing it").arg(name), engine,
			       [engine, overlay, kept] { engine->AssignOverlay(overlay, kept); });
	}
	QMenu *choose = menu.addMenu(Tr("Assign a scene"));
	obs_frontend_source_list scenes = {};
	obs_frontend_get_scenes(&scenes);
	for (size_t i = 0; i < scenes.sources.num; i++) {
		OBSSource entry = scenes.sources.array[i];
		QAction *action = choose->addAction(QString(QT_UTF8(obs_source_get_name(entry))).replace('&', "&&"));
		action->setCheckable(true);
		action->setChecked(entry == assigned);
		QObject::connect(action, &QAction::triggered, engine,
				 [engine, overlay, entry] { engine->AssignOverlay(overlay, entry); });
	}
	obs_frontend_source_list_free(&scenes);
	QAction *remove = menu.addAction(Tr("Remove the assignment"), engine,
					 [engine, overlay] { engine->AssignOverlay(overlay, nullptr); });
	remove->setEnabled(assigned != nullptr);
	menu.addSeparator();
	AddDestinations(menu.addMenu(Tr("Where it shows")), engine, overlay);
	menu.exec(position);
}

void SetState(QWidget *widget, const char *state)
{
	if (widget->property("liveState").toString() != state) {
		widget->setProperty("liveState", state);
		widget->style()->unpolish(widget);
		widget->style()->polish(widget);
		widget->update();
	}
}

void SetOverlayState(QWidget *widget, OverlayState state)
{
	SetState(widget, state == OverlayState::Active     ? "active"
			 : state == OverlayState::Assigned ? "assigned"
							   : "empty");
}

void FillLooks(QComboBox *box, const QString &selected, bool withDefault)
{
	box->clear();
	if (withDefault) {
		box->addItem(Tr("Same theme as scripture"), QString());
	}
	for (const ScriptureTheme &theme : ScriptureStage::Get().Themes()) {
		box->addItem(theme.name, theme.name);
	}
	box->setCurrentIndex(std::max(0, box->findData(selected)));
}

/* The sample in the theme editor. */
class DragPicture : public QLabel {
public:
	std::function<void(QPointF)> moved;
	std::function<void(double)> zoomed;

protected:
	void mousePressEvent(QMouseEvent *event) override { from = event->position(); }
	void mouseMoveEvent(QMouseEvent *event) override
	{
		if (moved && event->buttons() & Qt::LeftButton) {
			moved(event->position() - from);
			from = event->position();
		}
	}
	void wheelEvent(QWheelEvent *event) override
	{
		if (zoomed) {
			zoomed(event->angleDelta().y() / 120.0);
		}
		event->accept();
	}

private:
	QPointF from;
};

QString EditLook(QWidget *parent, const QString &wanted)
{
	ScriptureStage &stage = ScriptureStage::Get();
	ScriptureTheme theme = stage.Theme(wanted.isEmpty() ? stage.ActiveTheme() : wanted);
	const QString original = theme.name;
	const bool copy = theme.builtIn;
	if (copy) {
		theme.name = stage.FreeName(Tr("My %1").arg(theme.name));
		theme.builtIn = false;
	}

	QDialog dialog(parent);
	dialog.setWindowTitle(copy ? Tr("New theme from %1").arg(original) : Tr("Edit theme"));
	auto *row = new QHBoxLayout(&dialog);
	auto *left = new QVBoxLayout();
	auto *tabs = new QTabWidget();
	QFormLayout *form = nullptr;
	auto page = [&](const QString &title) {
		auto *widget = new QWidget();
		form = new QFormLayout(widget);
		tabs->addTab(new PageArea(widget), title);
	};
	auto *nameRow = new QFormLayout();
	left->addLayout(nameRow);
	left->addWidget(tabs, 1);
	row->addLayout(left);
	auto *right = new QVBoxLayout();
	auto *picture = new DragPicture();
	picture->setFixedSize(640, 360);
	picture->setStyleSheet("background: #505050;");
	right->addWidget(picture);
	auto *dragHint = new QLabel(Tr("Drag the picture to move it, turn the wheel to zoom."));
	dragHint->setProperty("class", "text-muted");
	right->addWidget(dragHint);
	right->addStretch();
	row->addLayout(right);

	auto update = [&] {
		QImage image = ScriptureStage::Paint(theme, QSize(1280, 720), Tr("Heading or reference"),
						     Tr("Sample text shows how a verse of ordinary length will look "
							"with these settings."),
						     QString());
		picture->setPixmap(QPixmap::fromImage(image).scaled(picture->size(), Qt::KeepAspectRatio,
								    Qt::SmoothTransformation));
	};
	/* Sliders for what is judged by eye. */
	std::vector<std::function<void()>> repaint;
	auto addSlider = [&](const QString &label, int low, int high, const QString &suffix, double *value) {
		auto *line = new QWidget();
		auto *lineLayout = new QHBoxLayout(line);
		lineLayout->setContentsMargins(0, 0, 0, 0);
		auto *slider = new QSlider(Qt::Horizontal);
		slider->setRange(low, high);
		slider->setMinimumWidth(170);
		slider->setAccessibleName(label);
		auto *box = new QSpinBox();
		box->setRange(low, high);
		box->setSuffix(suffix);
		box->setAccessibleName(label);
		box->setFixedWidth(84);
		const double factor = suffix == "%" ? 100 : 1;
		auto paint = [slider, box, value, factor] {
			const QSignalBlocker quietSlider(slider), quietBox(box);
			slider->setValue(int(std::lround(*value * factor)));
			box->setValue(slider->value());
		};
		paint();
		repaint.push_back(paint);
		auto take = [&update, value, factor, paint](int next) {
			*value = next / factor;
			paint();
			update();
		};
		QObject::connect(slider, &QSlider::valueChanged, &dialog, take);
		QObject::connect(box, &QSpinBox::valueChanged, &dialog, take);
		lineLayout->addWidget(slider, 1);
		lineLayout->addWidget(box);
		form->addRow(label, line);
		return line;
	};
	auto addTitle = [&](const QString &text) {
		auto *title = new QLabel(text);
		title->setProperty("class", "text-title");
		form->addRow(title);
	};
	auto addNumber = [&](const QString &label, double low, double high, double step, const QString &suffix,
			     double *value, double factor) {
		auto *box = new QDoubleSpinBox();
		box->setRange(low, high);
		box->setSingleStep(step);
		box->setDecimals(step < 1 ? 1 : 0);
		box->setSuffix(suffix);
		box->setValue(*value * factor);
		QObject::connect(box, &QDoubleSpinBox::valueChanged, &dialog, [&update, value, factor](double next) {
			*value = next / factor;
			update();
		});
		form->addRow(label, box);
	};
	auto addChoice = [&](const QString &label, const QStringList &names, int *value) {
		auto *box = new QComboBox();
		box->addItems(names);
		box->setCurrentIndex(*value);
		QObject::connect(box, &QComboBox::activated, &dialog, [&update, value](int index) {
			*value = index;
			update();
		});
		form->addRow(label, box);
		return box;
	};
	auto *name = new QLineEdit(theme.name);
	nameRow->addRow(Tr("Name"), name);
	page(Tr("Text"));
	auto *font = new QFontComboBox();
	font->setCurrentFont(QFont(theme.font));
	QObject::connect(font, &QFontComboBox::currentFontChanged, &dialog, [&](const QFont &value) {
		theme.font = value.family();
		update();
	});
	form->addRow(Tr("Font"), font);
	addNumber(Tr("Largest text"), 2, 20, 0.5, Tr("% of height"), &theme.size, 100);
	auto *weight = new QComboBox();
	for (const auto &[value, label] : {std::pair{300, Tr("Light")}, {400, Tr("Regular")}, {600, Tr("Semibold")},
					   {700, Tr("Bold")}, {900, Tr("Heaviest")}}) {
		weight->addItem(label, value);
		if (value <= theme.weight) {
			weight->setCurrentIndex(weight->count() - 1);
		}
	}
	QObject::connect(weight, &QComboBox::activated, &dialog, [&] {
		theme.weight = weight->currentData().toInt();
		update();
	});
	form->addRow(Tr("Weight"), weight);
	addNumber(Tr("Line height"), 80, 250, 5, "%", &theme.lineHeight, 100);
	addNumber(Tr("Letter spacing"), -10, 50, 1, "%", &theme.letterSpacing, 1);
	addNumber(Tr("Outline"), 0, 20, 1, "%", &theme.outline, 100);

	auto addColor = [&](const QString &label, QColor *color) {
		auto *button = new QPushButton();
		auto paint = [button, color] {
			const int visible = int(std::lround(color->alphaF() * 100));
			button->setText(" " + color->name().toUpper() +
					(visible < 100 ? Tr(", %1% visible").arg(visible) : QString()));
			QPixmap chip(32, 32);
			chip.fill(Qt::transparent);
			QPainter painter(&chip);
			painter.setRenderHint(QPainter::Antialiasing);
			painter.setPen(QPen(QColor(128, 128, 128), 2));
			painter.setBrush(QColor(color->red(), color->green(), color->blue()));
			painter.drawEllipse(QRectF(2, 2, 28, 28));
			painter.end();
			button->setIcon(QIcon(chip));
		};
		paint();
		repaint.push_back(paint);
		QObject::connect(button, &QPushButton::clicked, &dialog, [&dialog, &update, color, paint, label] {
			QColor next = QColorDialog::getColor(*color, &dialog, label, QColorDialog::ShowAlphaChannel);
			if (next.isValid()) {
				*color = next;
				paint();
				update();
			}
		});
		form->addRow(label, button);
	};
	addColor(Tr("Text"), &theme.text);
	addColor(Tr("Heading, reference"), &theme.accent);
	addColor(Tr("Outline colour"), &theme.outlineColor);
	page(Tr("Background"));
	addTitle(Tr("Colour"));
	addColor(Tr("First colour"), &theme.top);
	addColor(Tr("Second colour"), &theme.bottom);
	addSlider(Tr("Direction"), 0, 360, "°", &theme.colorAngle);
	addSlider(Tr("Strength"), 0, 100, "%", &theme.colorStrength);
	addTitle(Tr("Picture"));
	std::vector<QWidget *> pictureOnly;
	auto refresh = [&] {
		for (const auto &paint : repaint) {
			paint();
		}
		for (QWidget *widget : pictureOnly) {
			widget->setEnabled(!theme.image.isEmpty());
		}
		dragHint->setVisible(!theme.image.isEmpty());
		update();
	};

	auto *image = new QPushButton(theme.image.isEmpty() ? Tr("Choose…") : QFileInfo(theme.image).fileName());
	QObject::connect(image, &QPushButton::clicked, &dialog, [&] {
		const QString chosen = QFileDialog::getOpenFileName(&dialog, Tr("Background picture"), QString(),
								    Tr("Pictures (*.png *.jpg *.jpeg *.webp *.bmp)"));
		if (chosen.isEmpty()) {
			return;
		}
		theme.image = chosen;
		image->setText(QFileInfo(chosen).fileName());
		/* Solid colours would hide it completely. */
		if (theme.colorStrength > 0.9 && theme.top.alpha() == 255 && theme.bottom.alpha() == 255) {
			theme.colorStrength = 0.45;
		}
		refresh();
	});
	auto *noImage = new QPushButton(Tr("Remove"));
	noImage->setAccessibleName(Tr("Remove the background picture"));
	pictureOnly.push_back(noImage);
	auto *files = new QWidget();
	auto *filesLayout = new QHBoxLayout(files);
	filesLayout->setContentsMargins(0, 0, 0, 0);
	filesLayout->addWidget(image, 1);
	filesLayout->addWidget(noImage);
	form->addRow(Tr("File"), files);
	QObject::connect(noImage, &QPushButton::clicked, &dialog, [&] {
		theme.image.clear();
		image->setText(Tr("Choose…"));
		refresh();
	});
	QWidget *fits = addChoice(Tr("Fits"), {Tr("Fill, cut the edges"), Tr("Show all of it"), Tr("Stretch")}, &theme.imageFit);
	pictureOnly.push_back(fits);
	for (QWidget *slider : {addSlider(Tr("Zoom"), 100, 400, "%", &theme.imageZoom),
				addSlider(Tr("Left to right"), 0, 100, "%", &theme.imageX),
				addSlider(Tr("Up and down"), 0, 100, "%", &theme.imageY),
				addSlider(Tr("Visible"), 0, 100, "%", &theme.imageOpacity),
				addSlider(Tr("Darken"), 0, 100, "%", &theme.imageDark),
				addSlider(Tr("Blur"), 0, 100, "%", &theme.imageBlur)}) {
		pictureOnly.push_back(slider);
	}
	auto *hint = new QLabel(Tr("The colours lie over the picture. Lower their strength to show more of it."));
	hint->setWordWrap(true);
	hint->setProperty("class", "text-muted");
	form->addRow(hint);
	auto *plain = new QPushButton(Tr("Reset background"));
	QObject::connect(plain, &QPushButton::clicked, &dialog, [&] {
		const ScriptureTheme usual;
		theme.colorAngle = usual.colorAngle;
		theme.colorStrength = theme.image.isEmpty() ? 1 : 0.45;
		theme.imageZoom = usual.imageZoom;
		theme.imageX = usual.imageX;
		theme.imageY = usual.imageY;
		theme.imageOpacity = usual.imageOpacity;
		theme.imageDark = usual.imageDark;
		theme.imageBlur = usual.imageBlur;
		refresh();
	});
	form->addRow(plain);

	page(Tr("Area"));
	std::vector<QWidget *> boxOnly, cornersOnly;
	auto areaChanged = [&] {
		for (QWidget *widget : boxOnly) {
			widget->setEnabled(theme.area == 2);
		}
		for (QWidget *widget : cornersOnly) {
			widget->setEnabled(theme.area != 0);
		}
	};
	QComboBox *area = addChoice(Tr("Background covers"), {Tr("The whole screen"), Tr("Lower third"), Tr("A box")},
				    &theme.area);
	QObject::connect(area, &QComboBox::activated, &dialog, areaChanged);
	boxOnly = {addSlider(Tr("Width"), 10, 100, "%", &theme.boxWidth),
		   addSlider(Tr("Height"), 10, 100, "%", &theme.boxHeight),
		   addSlider(Tr("Left to right"), 0, 100, "%", &theme.boxX),
		   addSlider(Tr("Up and down"), 0, 100, "%", &theme.boxY)};
	cornersOnly = {addSlider(Tr("Round corners"), 0, 20, "%", &theme.corners)};
	areaChanged();
	picture->moved = [&](QPointF by) {
		/* One width of the sample goes from one edge to the other. */
		if (!theme.image.isEmpty()) {
			theme.imageX = std::clamp(theme.imageX - by.x() / picture->width(), 0.0, 1.0);
			theme.imageY = std::clamp(theme.imageY - by.y() / picture->height(), 0.0, 1.0);
			refresh();
		}
	};
	picture->zoomed = [&](double steps) {
		if (!theme.image.isEmpty()) {
			theme.imageZoom = std::clamp(theme.imageZoom * std::pow(1.1, steps), 1.0, 4.0);
			refresh();
		}
	};
	page(Tr("Layout"));
	addChoice(Tr("Text side"), {Tr("Left"), Tr("Centre"), Tr("Right")}, &theme.align);
	addChoice(Tr("Text height"), {Tr("Top"), Tr("Middle"), Tr("Bottom")}, &theme.vertical);
	addNumber(Tr("Margin"), 0, 30, 1, "%", &theme.margin, 100);
	addNumber(Tr("Heading size"), 30, 250, 5, Tr("% of text"), &theme.captionScale, 100);
	auto addCheck = [&](const QString &label, bool *value) {
		auto *box = new QCheckBox(label);
		box->setChecked(*value);
		QObject::connect(box, &QCheckBox::toggled, &dialog, [&update, value](bool on) {
			*value = on;
			update();
		});
		form->addRow(box);
	};
	addCheck(Tr("Text shadow"), &theme.shadow);
	addCheck(Tr("Heading or reference above the text"), &theme.referenceFirst);
	addCheck(Tr("All capitals"), &theme.capitals);

	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
	left->addWidget(buttons);
	if (!copy) {
		auto *remove = buttons->addButton(Tr("Delete theme"), QDialogButtonBox::DestructiveRole);
		QObject::connect(remove, &QPushButton::clicked, &dialog, [&] {
			if (QMessageBox::question(&dialog, Tr("Delete theme"), Tr("Delete \"%1\"?").arg(original)) ==
			    QMessageBox::Yes) {
				stage.DeleteTheme(original);
				dialog.reject();
			}
		});
	}
	QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, [&] {
		theme.name = name->text().trimmed();
		for (const ScriptureTheme &other : stage.Themes()) {
			if (theme.name.isEmpty() || (other.name == theme.name && (copy || other.name != original))) {
				QMessageBox::warning(&dialog, Tr("Theme name"), Tr("Choose a name that is not in use."));
				return;
			}
		}
		dialog.accept();
	});
	QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
	refresh();
	AlignForms(&dialog);
	const int room = (parent ? parent->screen() : dialog.screen())->availableGeometry().height() - 60;
	dialog.resize(std::max(1120, dialog.sizeHint().width()), std::min(800, room));
	if (dialog.exec() != QDialog::Accepted) {
		return {};
	}
	stage.SaveTheme(theme);
	if (!copy && theme.name != original) {
		if (stage.ActiveTheme() == original) {
			stage.SetActiveTheme(theme.name);
		}
		stage.DeleteTheme(original);
	}
	return theme.name;
}

void AlignForms(QWidget *window)
{
	for (QFormLayout *form : window->findChildren<QFormLayout *>()) {
		for (int row = 0; row < form->rowCount(); row++) {
			QLayoutItem *name = form->itemAt(row, QFormLayout::LabelRole);
			QLayoutItem *field = form->itemAt(row, QFormLayout::FieldRole);
			if (!name || !field || !name->widget() || !field->widget()) {
				continue;
			}
			field->widget()->ensurePolished();
			/* Beside a tall field the name belongs at its top. */
			const int height = field->widget()->sizeHint().height();
			if (height <= 48) {
				name->widget()->setMinimumHeight(height);
			}
		}
	}
}

PageArea::PageArea(QWidget *page, QWidget *parent) : QScrollArea(parent)
{
	setFrameShape(QFrame::NoFrame);
	setWidgetResizable(true);
	setWidget(page);
}

QSize PageArea::minimumSizeHint() const
{
	const int page = widget() ? widget()->minimumSizeHint().width() : 0;
	return {page + verticalScrollBar()->sizeHint().width(), 120};
}

bool PageArea::eventFilter(QObject *object, QEvent *event)
{
	if (event->type() == QEvent::LayoutRequest) {
		updateGeometry();
	}
	return QScrollArea::eventFilter(object, event);
}

} // namespace Live

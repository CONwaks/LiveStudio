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

#include "AlertsPage.hpp"
#include "LiveEngine.hpp"
#include "Presenter.hpp"
#include "Widgets.hpp"

#include <util/platform.h>

#include <QButtonGroup>
#include <QColorDialog>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFontComboBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSlider>
#include <QSpinBox>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

#include "moc_AlertsPage.cpp"

namespace Live {

static QString LevelName(int level)
{
	return level == 0 ? AlertsPage::tr("Information") : level == 1 ? AlertsPage::tr("Attention") : AlertsPage::tr("Urgent");
}

AlertPreview::AlertPreview(QWidget *parent) : QWidget(parent)
{
	setFixedHeight(48);
	setAccessibleName(tr("How the alert will look"));
	connect(&AlertStage::Get(), &AlertStage::Changed, this, &AlertPreview::Redraw);
}

void AlertPreview::SetAlert(const Alert &next)
{
	alert = next;
	alert.text = alert.text.split('\n', Qt::SkipEmptyParts).join("     •     ");
	Redraw();
}

void AlertPreview::Redraw()
{
	picture = nullptr;
	since = os_gettime_ns();
	update();
}

void AlertPreview::showEvent(QShowEvent *)
{
	timer = startTimer(33);
}

void AlertPreview::hideEvent(QHideEvent *)
{
	killTimer(timer);
	timer = 0;
}

void AlertPreview::timerEvent(QTimerEvent *)
{
	if (picture && picture->speed > 0) {
		update();
	}
}

void AlertPreview::resizeEvent(QResizeEvent *)
{
	picture = nullptr;
}

void AlertPreview::paintEvent(QPaintEvent *)
{
	QPainter painter(this);
	painter.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
	const double ratio = devicePixelRatioF();
	const QSize size = this->size() * ratio;
	if (!picture && !alert.text.trimmed().isEmpty()) {
		/* Only the bar: as if the picture were no higher than it. */
		const double share = AlertStage::Get().Look().size;
		const QSize whole(size.width(), int(size.height() / share));
		picture = AlertStage::Get().Paint(alert, whole);
	}
	QPainterPath shape;
	shape.addRoundedRect(rect(), 8, 8);
	painter.setClipPath(shape);
	painter.fillRect(rect(), QColor(16, 20, 28));
	if (!picture) {
		painter.setPen(QColor(150, 160, 172));
		painter.drawText(rect(), Qt::AlignCenter, tr("The alert is shown here"));
		return;
	}
	/* Begins in sight instead of with an empty bar. */
	const double lead = (picture->size.width() - picture->left) * 0.85;
	const double round = picture->size.width() - picture->left + picture->wordsWidth;
	const double offset =
		picture->speed > 0 ? std::fmod(lead + double(os_gettime_ns() - since) / 1e9 * picture->speed, round) : 0.0;
	painter.scale(1 / ratio, 1 / ratio);
	const double x0 = picture->speed > 0 ? picture->size.width() - offset
					     : picture->left + std::max(0.0, (picture->size.width() - picture->left -
									      picture->wordsWidth) / 2);
	const QRectF bar(0, picture->wordsTop, size.width(), size.height());
	painter.drawImage(QRectF(QPointF(), QSizeF(size)), picture->back, bar);
	double x = x0;
	for (const QImage &piece : picture->words) {
		painter.drawImage(QPointF(x, 0), piece);
		x += piece.width();
	}
	painter.drawImage(QRectF(QPointF(), QSizeF(size)), picture->front, bar);
}

/* ------------------------------------------------------------------------- */

AlertsPage::AlertsPage(Engine *engine_, Presenter *presenter_, QWidget *parent)
	: QWidget(parent),
	  engine(engine_),
	  presenter(presenter_)
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(8);

	text = new QPlainTextEdit();
	text->setPlaceholderText(tr("Type an announcement. Several lines follow one another."));
	text->setAccessibleName(tr("Text of the alert"));
	text->setTabChangesFocus(true);
	text->setFixedHeight(76);
	layout->addWidget(text);

	auto *kind = new QHBoxLayout();
	levels = new QButtonGroup(this);
	for (int i = 0; i < 3; i++) {
		auto *button = new QToolButton();
		button->setObjectName("liveSegment");
		button->setText(LevelName(i));
		button->setCheckable(true);
		button->setChecked(i == 0);
		button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
		levels->addButton(button, i);
		kind->addWidget(button, 1);
	}
	label = new QLineEdit();
	label->setPlaceholderText(tr("Label, e.g. Notice"));
	label->setAccessibleName(tr("Label at the start of the alert"));
	label->setMaxLength(30);
	kind->addWidget(label, 2);
	layout->addLayout(kind);
	preview = new AlertPreview();
	layout->addWidget(preview);

	auto *actions = new QHBoxLayout();
	show = new QPushButton(tr("Show alert"));
	show->setObjectName("livePrimary");
	stop = new QPushButton(tr("Take off"));
	stop->setObjectName("liveClear");
	actions->addWidget(show, 2);
	actions->addWidget(stop, 1);
	layout->addLayout(actions);

	auto *where = new QHBoxLayout();
	auto *route = new QComboBox();
	route->setAccessibleName(tr("Overlay for alerts"));
	for (int i = 0; i < kOverlayCount; i++) {
		route->addItem(tr("Over program, overlay %1").arg(i + 1), i);
	}
	route->setCurrentIndex(presenter->AlertRoute());
	auto *screens = new QPushButton(tr("Screens"));
	screens->setToolTip(tr("Choose which outputs show the alert"));
	auto *menu = new QMenu(screens);
	connect(menu, &QMenu::aboutToShow, this, [this, menu] {
		menu->clear();
		AddDestinations(menu, engine, presenter->AlertRoute());
	});
	screens->setMenu(menu);
	auto *look = new QPushButton(tr("Speed and look…"));
	where->addWidget(route, 1);
	where->addWidget(screens);
	where->addWidget(look);
	layout->addLayout(where);

	auto *savedLabel = new QLabel(tr("Saved alerts"));
	savedLabel->setObjectName("liveSectionLabel");
	layout->addWidget(savedLabel);
	list = new QListWidget();
	list->setAccessibleName(savedLabel->text());
	list->setToolTip(tr("Click to use one, double-click to show it at once"));
	list->setWordWrap(true);
	list->setMinimumHeight(110);
	layout->addWidget(list, 1);
	auto *keep = new QHBoxLayout();
	auto *save = new QPushButton(tr("Save this alert"));
	auto *remove = new QPushButton(tr("Delete"));
	keep->addWidget(save);
	keep->addWidget(remove);
	keep->addStretch();
	layout->addLayout(keep);

	auto typed = [this, save] {
		preview->SetAlert(Typed());
		const bool some = !Typed().text.isEmpty();
		show->setEnabled(some);
		save->setEnabled(some);
	};
	connect(text, &QPlainTextEdit::textChanged, this, typed);
	connect(label, &QLineEdit::textChanged, this, typed);
	connect(levels, &QButtonGroup::idClicked, this, typed);
	connect(show, &QPushButton::clicked, this, [this] { presenter->ShowAlert(Typed()); });
	connect(stop, &QPushButton::clicked, presenter, &Presenter::ClearAlert);
	connect(route, &QComboBox::activated, this, [this](int index) { presenter->SetAlertRoute(index); });
	connect(look, &QPushButton::clicked, this, &AlertsPage::EditAlertLook);
	auto use = [this] {
		const int row = list->currentRow();
		const auto &saved = AlertStage::Get().Saved();
		if (row < 0 || row >= int(saved.size())) {
			return false;
		}
		const Alert alert = saved[row];
		levels->button(alert.level)->setChecked(true);
		label->setText(alert.label);
		text->setPlainText(alert.text);
		return true;
	};
	connect(list, &QListWidget::itemClicked, this, use);
	connect(list, &QListWidget::itemActivated, this, [this, use] {
		if (use()) {
			presenter->ShowAlert(Typed());
		}
	});
	connect(list, &QListWidget::currentRowChanged, remove, [remove](int row) { remove->setEnabled(row >= 0); });
	remove->setEnabled(false);
	connect(save, &QPushButton::clicked, this, [this] {
		auto saved = AlertStage::Get().Saved();
		const Alert alert = Typed();
		saved.erase(std::remove_if(saved.begin(), saved.end(),
					   [&](const Alert &other) { return other.text == alert.text; }),
			    saved.end());
		saved.insert(saved.begin(), alert);
		AlertStage::Get().SetSaved(saved);
	});
	connect(remove, &QPushButton::clicked, this, [this] {
		auto saved = AlertStage::Get().Saved();
		const int row = list->currentRow();
		if (row >= 0 && row < int(saved.size())) {
			saved.erase(saved.begin() + row);
			AlertStage::Get().SetSaved(saved);
		}
	});
	connect(&AlertStage::Get(), &AlertStage::SavedChanged, this, &AlertsPage::Fill);
	connect(&AlertStage::Get(), &AlertStage::Changed, this, &AlertsPage::Refresh);
	Fill();
	typed();
	Refresh();
}

Alert AlertsPage::Typed() const
{
	return {text->toPlainText().trimmed(), label->text().trimmed(), std::max(0, levels->checkedId())};
}

void AlertsPage::Suggest(const QString &words)
{
	text->setPlainText(words);
	text->setFocus();
}

void AlertsPage::Fill()
{
	list->clear();
	for (const Alert &alert : AlertStage::Get().Saved()) {
		const QString name = alert.label.isEmpty() ? LevelName(alert.level) : alert.label;
		auto *item = new QListWidgetItem(name + "  ·  " + alert.text.simplified());
		QPixmap chip(24, 24);
		chip.fill(Qt::transparent);
		QPainter painter(&chip);
		painter.setRenderHint(QPainter::Antialiasing);
		painter.setPen(Qt::NoPen);
		painter.setBrush(AlertStage::Get().Look().colors[alert.level]);
		painter.drawRoundedRect(4, 4, 16, 16, 5, 5);
		painter.end();
		item->setIcon(chip);
		list->addItem(item);
	}
}

void AlertsPage::Refresh()
{
	const bool running = AlertStage::Get().Running();
	stop->setEnabled(running);
	show->setText(running ? tr("Replace the alert") : tr("Show alert"));
}

void AlertsPage::EditAlertLook()
{
	const AlertLook before = AlertStage::Get().Look();
	AlertLook next = before;
	QDialog dialog(this);
	dialog.setWindowTitle(tr("Speed and look of alerts"));
	dialog.setMinimumWidth(460);
	auto *form = new QFormLayout(&dialog);
	auto *sample = new AlertPreview();
	Alert alert = Typed();
	if (alert.text.isEmpty()) {
		alert.text = tr("Welcome. Please put your phone on silent.");
	}
	sample->SetAlert(alert);
	form->addRow(sample);
	auto *motion = new QComboBox();
	motion->addItems({tr("Scroll from right to left"), tr("Stand still")});
	motion->setCurrentIndex(next.scroll ? 0 : 1);
	auto *speed = new QSlider(Qt::Horizontal);
	speed->setRange(3, 30);
	speed->setValue(next.speed);
	auto *passes = new QSpinBox();
	passes->setRange(0, 99);
	passes->setSpecialValueText(tr("Until taken off"));
	passes->setValue(next.passes);
	auto *seconds = new QSpinBox();
	seconds->setRange(0, 600);
	seconds->setSuffix(tr(" seconds"));
	seconds->setSpecialValueText(tr("Until taken off"));
	seconds->setValue(next.seconds);
	auto *place = new QComboBox();
	place->addItems({tr("At the bottom"), tr("At the top")});
	place->setCurrentIndex(next.top ? 1 : 0);
	auto *gap = new QSpinBox();
	gap->setRange(0, 30);
	gap->setSuffix(tr(" % from the edge"));
	gap->setValue(int(std::lround(next.margin * 100)));
	auto *size = new QSlider(Qt::Horizontal);
	size->setRange(5, 20);
	size->setValue(int(std::lround(next.size * 100)));
	auto *font = new QFontComboBox();
	font->setCurrentFont(QFont(next.font));
	form->addRow(tr("Movement"), motion);
	form->addRow(tr("Speed"), speed);
	form->addRow(tr("Times it passes"), passes);
	form->addRow(tr("Stays for"), seconds);
	form->addRow(tr("Place"), place);
	form->addRow(tr("Distance"), gap);
	form->addRow(tr("Size"), size);
	form->addRow(tr("Font"), font);
	auto apply = [&] {
		next.scroll = motion->currentIndex() == 0;
		next.speed = speed->value();
		next.passes = passes->value();
		next.seconds = seconds->value();
		next.top = place->currentIndex() == 1;
		next.margin = gap->value() / 100.0;
		next.size = size->value() / 100.0;
		next.font = font->currentFont().family();
		speed->setEnabled(next.scroll);
		passes->setEnabled(next.scroll);
		seconds->setEnabled(!next.scroll);
		AlertStage::Get().SetLook(next);
	};
	auto *colors = new QHBoxLayout();
	for (int i = 0; i < 3; i++) {
		auto *button = new QPushButton(LevelName(i));
		auto paint = [button](const QColor &color) {
			button->setStyleSheet(QString("background-color: %1; color: white;").arg(color.name()));
		};
		paint(next.colors[i]);
		connect(button, &QPushButton::clicked, &dialog, [&, i, paint] {
			const QColor picked = QColorDialog::getColor(next.colors[i], &dialog, LevelName(i));
			if (picked.isValid()) {
				next.colors[i] = picked;
				paint(picked);
				apply();
			}
		});
		colors->addWidget(button);
	}
	form->addRow(tr("Colours"), colors);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
	form->addRow(buttons);
	connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
	connect(motion, &QComboBox::activated, &dialog, apply);
	connect(place, &QComboBox::activated, &dialog, apply);
	for (QSlider *slider : {speed, size}) {
		connect(slider, &QSlider::valueChanged, &dialog, apply);
	}
	for (QSpinBox *box : {passes, seconds, gap}) {
		connect(box, &QSpinBox::valueChanged, &dialog, apply);
	}
	connect(font, &QFontComboBox::currentFontChanged, &dialog, apply);
	apply();
	AlignForms(&dialog);
	if (dialog.exec() != QDialog::Accepted) {
		AlertStage::Get().SetLook(before);
	}
	Fill();
}

} // namespace Live

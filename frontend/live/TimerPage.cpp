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

#include "TimerPage.hpp"
#include "LiveEngine.hpp"
#include "Presenter.hpp"
#include "TimerStage.hpp"
#include "Widgets.hpp"

#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFontComboBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QTimeEdit>
#include <QToolButton>
#include <QVBoxLayout>

#include "moc_TimerPage.cpp"

namespace Live {

TimerPage::TimerPage(Engine *engine_, Presenter *presenter_, QWidget *parent)
	: QWidget(parent),
	  engine(engine_),
	  presenter(presenter_)
{
	ServiceTimer &timer = TimerStage::Get().Timer();
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);

	auto *card = new QFrame();
	card->setObjectName("liveTimerCard");
	auto *cardLayout = new QVBoxLayout(card);
	name = new QLabel();
	name->setAlignment(Qt::AlignCenter);
	name->setTextFormat(Qt::PlainText);
	digits = new QLabel();
	digits->setObjectName("liveTimerDigits");
	digits->setAlignment(Qt::AlignCenter);
	digits->setAccessibleName(tr("Time left"));
	cardLayout->addWidget(name);
	cardLayout->addWidget(digits);

	auto *grid = new QGridLayout();
	start = new QPushButton();
	start->setObjectName("livePrimary");
	auto *less = new QPushButton(tr("−1 min"));
	auto *more = new QPushButton(tr("+1 min"));
	previous = new QPushButton(tr("Previous part"));
	next = new QPushButton(tr("Next part"));
	reset = new QPushButton(tr("Reset"));
	grid->addWidget(less, 0, 0);
	grid->addWidget(start, 0, 1);
	grid->addWidget(more, 0, 2);
	grid->addWidget(previous, 1, 0);
	grid->addWidget(reset, 1, 1);
	grid->addWidget(next, 1, 2);
	cardLayout->addLayout(grid);
	layout->addWidget(card);

	auto *showRow = new QHBoxLayout();
	show = new QPushButton();
	show->setCheckable(true);
	route = new QComboBox();
	route->setAccessibleName(tr("Overlay for the timer"));
	for (int i = 0; i < kOverlayCount; i++) {
		route->addItem(tr("Overlay %1").arg(i + 1), i);
	}
	route->setCurrentIndex(presenter->TimerRoute());
	auto *screens = new QPushButton(tr("Screens"));
	screens->setToolTip(tr("Choose which outputs show the timer. For a screen with only the timer, "
			       "set an output to Timer under Overlays and Screens."));
	auto *menu = new QMenu(screens);
	connect(menu, &QMenu::aboutToShow, this, [this, menu] {
		menu->clear();
		AddDestinations(menu, engine, presenter->TimerRoute());
	});
	screens->setMenu(menu);
	showRow->addWidget(show, 1);
	showRow->addWidget(route);
	showRow->addWidget(screens);
	layout->addLayout(showRow);

	table = new QTableWidget(0, 3);
	table->setAccessibleName(tr("Running order"));
	table->setHorizontalHeaderLabels({tr("Part"), tr("Length"), tr("At zero")});
	table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
	table->verticalHeader()->setDefaultSectionSize(32);
	table->verticalHeader()->hide();
	table->setObjectName("liveTable");
	table->setShowGrid(false);
	table->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
	table->horizontalHeader()->setHighlightSections(false);
	table->setSelectionBehavior(QAbstractItemView::SelectRows);
	table->setSelectionMode(QAbstractItemView::SingleSelection);
	table->setEditTriggers(QAbstractItemView::NoEditTriggers);
	table->setToolTip(tr("Double-click a part to start it"));
	table->setMinimumHeight(130);
	layout->addWidget(table, 1);

	auto *actions = new QGridLayout();
	auto *startThis = new QPushButton(tr("Start this"));
	auto *add = new QPushButton(tr("Add…"));
	auto *edit = new QPushButton(tr("Edit…"));
	auto *remove = new QPushButton(tr("Remove"));
	auto *up = new QPushButton(tr("Up"));
	auto *down = new QPushButton(tr("Down"));
	auto *paste = new QPushButton(tr("Paste order…"));
	auto *look = new QPushButton(tr("Look…"));
	int position = 0;
	for (QPushButton *button : {startThis, add, edit, remove, up, down, paste, look}) {
		actions->addWidget(button, position / 4, position % 4);
		position++;
	}
	layout->addLayout(actions);

	auto *noteRow = new QHBoxLayout();
	message = new QLineEdit();
	message->setPlaceholderText(tr("Note for the speaker, e.g. Please round up"));
	message->setAccessibleName(tr("Note under the timer"));
	auto *send = new QPushButton(tr("Show note"));
	auto *drop = new QPushButton(tr("Clear note"));
	noteRow->addWidget(message, 1);
	noteRow->addWidget(send);
	noteRow->addWidget(drop);
	layout->addLayout(noteRow);

	connect(start, &QPushButton::clicked, this, [&timer] {
		if (timer.Running()) {
			timer.Pause();
		} else {
			timer.Resume();
		}
	});
	connect(less, &QPushButton::clicked, &timer, [&timer] { timer.AddSeconds(-60); });
	connect(more, &QPushButton::clicked, &timer, [&timer] { timer.AddSeconds(60); });
	connect(previous, &QPushButton::clicked, &timer, &ServiceTimer::Previous);
	connect(next, &QPushButton::clicked, &timer, &ServiceTimer::Next);
	connect(reset, &QPushButton::clicked, &timer, &ServiceTimer::Reset);
	connect(show, &QPushButton::clicked, this, [this](bool on) {
		presenter->ShowTimer(on);
		Refresh();
	});
	connect(route, &QComboBox::activated, this, [this](int index) { presenter->SetTimerRoute(index); });
	connect(table, &QTableWidget::cellDoubleClicked, &timer, [&timer](int row) { timer.Start(row); });
	connect(startThis, &QPushButton::clicked, this, [this, &timer] { timer.Start(table->currentRow()); });
	connect(add, &QPushButton::clicked, this, [this] { EditPart(-1); });
	connect(edit, &QPushButton::clicked, this, [this] {
		if (table->currentRow() >= 0) {
			EditPart(table->currentRow());
		}
	});
	auto change = [this, &timer](auto action) {
		std::vector<TimerPart> parts = timer.Parts();
		int row = table->currentRow();
		if (row >= 0 && row < int(parts.size()) && action(parts, row)) {
			TimerStage::Get().SetParts(parts);
			LoadTable();
			table->selectRow(row);
		}
	};
	connect(remove, &QPushButton::clicked, this, [change] {
		change([](std::vector<TimerPart> &parts, int &row) {
			parts.erase(parts.begin() + row);
			return true;
		});
	});
	auto move = [change](int by) {
		change([by](std::vector<TimerPart> &parts, int &row) {
			const int to = row + by;
			if (to < 0 || to >= int(parts.size())) {
				return false;
			}
			std::swap(parts[row], parts[to]);
			row = to;
			return true;
		});
	};
	connect(up, &QPushButton::clicked, this, [move] { move(-1); });
	connect(down, &QPushButton::clicked, this, [move] { move(1); });
	connect(paste, &QPushButton::clicked, this, &TimerPage::PasteList);
	connect(look, &QPushButton::clicked, this, &TimerPage::EditTimerLook);
	connect(send, &QPushButton::clicked, this, [this] { TimerStage::Get().SetMessage(message->text()); });
	connect(message, &QLineEdit::returnPressed, send, &QPushButton::click);
	connect(drop, &QPushButton::clicked, this, [this] {
		message->clear();
		TimerStage::Get().SetMessage(QString());
	});
	connect(&timer, &ServiceTimer::Changed, this, &TimerPage::Refresh);
	connect(presenter, &Presenter::Changed, this, &TimerPage::Refresh);
	LoadTable();
	Refresh();
}

void TimerPage::LoadTable()
{
	const std::vector<TimerPart> &parts = TimerStage::Get().Timer().Parts();
	table->setRowCount(int(parts.size()));
	for (int i = 0; i < int(parts.size()); i++) {
		const TimerPart &part = parts[i];
		const QString length = !part.until.isEmpty() ? tr("until %1").arg(part.until)
				       : part.countUp        ? tr("count up")
							     : ServiceTimer::Format(part.seconds);
		const QString end = part.countUp                                ? QString("–")
				    : part.end == TimerPart::End::CountOver     ? tr("Count over")
				    : part.end == TimerPart::End::TimeUp        ? tr("Time up")
										: tr("Next part");
		int column = 0;
		for (const QString &text : {part.name, length, end}) {
			table->setItem(i, column++, new QTableWidgetItem(text));
		}
	}
	shownState = -1;
	Refresh();
}

void TimerPage::Refresh()
{
	ServiceTimer &timer = TimerStage::Get().Timer();
	const TimerLook &look = TimerStage::Get().Look();
	digits->setText(timer.Text());
	name->setText(timer.Parts().empty() ? tr("Add a part to begin") : timer.Name());
	start->setText(timer.Running() ? tr("Pause") : timer.Started() ? tr("Resume") : tr("Start"));
	start->setEnabled(!timer.Parts().empty());
	previous->setEnabled(timer.Current() > 0);
	next->setEnabled(timer.Current() + 1 < int(timer.Parts().size()));
	reset->setEnabled(timer.Started());
	show->setChecked(presenter->TimerShown());
	show->setText(presenter->TimerShown() ? tr("Timer is on screen") : tr("Put timer on screen"));

	/* Styling only when it changes, not ten times a second. */
	const int state = int(timer.State()) * 1000 + timer.Current() * 2 + timer.Started();
	if (state == shownState) {
		return;
	}
	shownState = state;
	const bool plain = timer.State() == ServiceTimer::Phase::Idle || timer.State() == ServiceTimer::Phase::Normal;
	const QColor color = timer.State() == ServiceTimer::Phase::Over ? look.over : look.warning;
	/* Dark text on colour is readable in both the light and dark mode. */
	digits->setStyleSheet(plain ? QString()
				    : QString("background: %1; color: #12263A; border-radius: 6px;").arg(color.name()));
	for (int row = 0; row < table->rowCount(); row++) {
		QFont font = table->font();
		font.setBold(timer.Started() && row == timer.Current());
		for (int column = 0; column < table->columnCount(); column++) {
			if (QTableWidgetItem *item = table->item(row, column)) {
				item->setFont(font);
			}
		}
	}
}

void TimerPage::EditPart(int row)
{
	std::vector<TimerPart> parts = TimerStage::Get().Timer().Parts();
	TimerPart part = row >= 0 && row < int(parts.size()) ? parts[row] : TimerPart();
	QDialog dialog(this);
	dialog.setWindowTitle(row >= 0 ? tr("Edit part") : tr("Add part"));
	auto *form = new QFormLayout(&dialog);
	auto *title = new QLineEdit(part.name);
	title->setPlaceholderText(tr("Sermon"));
	auto *kind = new QComboBox();
	kind->addItems({tr("Count down"), tr("Count down to a time of day"), tr("Count up")});
	kind->setCurrentIndex(part.countUp ? 2 : !part.until.isEmpty() ? 1 : 0);
	auto *minutes = new QSpinBox();
	minutes->setRange(0, 1439);
	minutes->setSuffix(tr(" min"));
	minutes->setValue(part.seconds / 60);
	auto *seconds = new QSpinBox();
	seconds->setRange(0, 59);
	seconds->setSuffix(tr(" s"));
	seconds->setValue(part.seconds % 60);
	auto *lengthRow = new QWidget();
	auto *lengthLayout = new QHBoxLayout(lengthRow);
	lengthLayout->setContentsMargins(0, 0, 0, 0);
	lengthLayout->addWidget(minutes);
	lengthLayout->addWidget(seconds);
	auto *until = new QTimeEdit(part.until.isEmpty() ? QTime::currentTime().addSecs(1800)
							 : QTime::fromString(part.until, "HH:mm"));
	until->setDisplayFormat("HH:mm");
	auto *warning = new QSpinBox();
	warning->setRange(0, 3600);
	warning->setSuffix(tr(" s before the end"));
	warning->setValue(part.warning);
	auto *end = new QComboBox();
	end->addItems({tr("Keep counting over"), tr("Show \"Time up\""), tr("Start the next part")});
	end->setCurrentIndex(int(part.end));
	form->addRow(tr("Name"), title);
	form->addRow(tr("Type"), kind);
	form->addRow(tr("Length"), lengthRow);
	form->addRow(tr("Until"), until);
	form->addRow(tr("Change colour"), warning);
	form->addRow(tr("At zero"), end);
	auto update = [&] {
		form->setRowVisible(lengthRow, kind->currentIndex() == 0);
		form->setRowVisible(until, kind->currentIndex() == 1);
		form->setRowVisible(warning, kind->currentIndex() != 2);
		form->setRowVisible(end, kind->currentIndex() != 2);
	};
	connect(kind, &QComboBox::currentIndexChanged, &dialog, update);
	update();
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
	form->addRow(buttons);
	connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
	AlignForms(&dialog);
	if (dialog.exec() != QDialog::Accepted) {
		return;
	}
	part.name = title->text().trimmed().isEmpty() ? tr("Part %1").arg((row >= 0 ? row : int(parts.size())) + 1)
						      : title->text().trimmed();
	part.countUp = kind->currentIndex() == 2;
	part.until = kind->currentIndex() == 1 ? until->time().toString("HH:mm") : QString();
	part.seconds = part.countUp ? 0 : minutes->value() * 60 + seconds->value();
	part.warning = warning->value();
	part.end = TimerPart::End(end->currentIndex());
	if (row >= 0 && row < int(parts.size())) {
		parts[row] = part;
	} else {
		parts.push_back(part);
		row = int(parts.size()) - 1;
	}
	TimerStage::Get().SetParts(parts);
	LoadTable();
	table->selectRow(row);
}

void TimerPage::PasteList()
{
	QDialog dialog(this);
	dialog.setWindowTitle(tr("Order of service"));
	dialog.resize(420, 360);
	auto *layout = new QVBoxLayout(&dialog);
	layout->addWidget(new QLabel(tr("One part per line, with its length:")));
	auto *text = new QPlainTextEdit();
	text->setPlaceholderText("Opening prayer 5 min\nWorship 25 min\nSermon 1h 10m");
	layout->addWidget(text, 1);
	auto *keep = new QCheckBox(tr("Add to the current list instead of replacing it"));
	layout->addWidget(keep);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
	layout->addWidget(buttons);
	connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
	AlignForms(&dialog);
	if (dialog.exec() != QDialog::Accepted) {
		return;
	}
	const std::vector<TimerPart> found = ServiceTimer::ParseList(text->toPlainText());
	if (found.empty()) {
		QMessageBox::information(this, tr("Order of service"), tr("No parts were found in this text."));
		return;
	}
	std::vector<TimerPart> parts;
	if (keep->isChecked()) {
		parts = TimerStage::Get().Timer().Parts();
	}
	parts.insert(parts.end(), found.begin(), found.end());
	TimerStage::Get().SetParts(parts);
	LoadTable();
}

void TimerPage::EditTimerLook()
{
	/* Changes show at once and are taken back on Cancel. */
	const TimerLook before = TimerStage::Get().Look();
	TimerLook look = before;
	QDialog dialog(this);
	dialog.setWindowTitle(tr("Timer look"));
	auto *form = new QFormLayout(&dialog);
	auto apply = [&] {
		TimerStage::Get().SetLook(look);
	};
	auto *font = new QFontComboBox();
	font->setCurrentFont(QFont(look.font));
	connect(font, &QFontComboBox::currentFontChanged, &dialog, [&](const QFont &value) {
		look.font = value.family();
		apply();
	});
	form->addRow(tr("Font"), font);
	auto *size = new QDoubleSpinBox();
	size->setRange(10, 60);
	size->setSuffix(tr("% of height"));
	size->setValue(look.size * 100);
	connect(size, &QDoubleSpinBox::valueChanged, &dialog, [&](double value) {
		look.size = value / 100;
		apply();
	});
	form->addRow(tr("Digits"), size);
	auto color = [&](const QString &label, QColor *value) {
		auto *button = new QPushButton();
		auto paint = [button, value] {
			button->setText(value->name());
			button->setStyleSheet(QString("border-left: 24px solid %1;").arg(value->name()));
		};
		paint();
		connect(button, &QPushButton::clicked, &dialog, [&dialog, &apply, value, paint, label] {
			const QColor next = QColorDialog::getColor(*value, &dialog, label);
			if (next.isValid()) {
				*value = next;
				paint();
				apply();
			}
		});
		form->addRow(label, button);
	};
	color(tr("Time left"), &look.normal);
	color(tr("Warning"), &look.warning);
	color(tr("Over time"), &look.over);
	color(tr("Background"), &look.background);
	auto check = [&](const QString &label, bool *value) {
		auto *box = new QCheckBox(label);
		box->setChecked(*value);
		connect(box, &QCheckBox::toggled, &dialog, [&apply, value](bool on) {
			*value = on;
			apply();
		});
		form->addRow(box);
	};
	check(tr("Transparent background, for keying over video"), &look.transparent);
	check(tr("Show the name of the part"), &look.showName);
	check(tr("Show the progress bar"), &look.showBar);
	check(tr("Move to a corner while a verse, song or slide is shown"), &look.glide);
	auto *corner = new QComboBox();
	corner->addItems({tr("Top left"), tr("Top right"), tr("Bottom left"), tr("Bottom right")});
	corner->setCurrentIndex(look.corner);
	connect(corner, &QComboBox::activated, &dialog, [&](int index) {
		look.corner = index;
		apply();
	});
	form->addRow(tr("Corner"), corner);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
	form->addRow(buttons);
	connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
	AlignForms(&dialog);
	if (dialog.exec() != QDialog::Accepted) {
		TimerStage::Get().SetLook(before);
	}
	shownState = -1;
	Refresh();
}

} // namespace Live
